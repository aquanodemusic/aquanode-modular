// (7.6.3) see LongAudio.h
#include "LongAudio.h"
#include "SampleBits.h"
#include "../Core/ModuleCore.h"
#include <condition_variable>
#include <map>
#include <mutex>
#include <system_error>
#include <thread>

#if ! (JUCE_WINDOWS || JUCE_WASM)
 #include <cerrno>
 #include <fcntl.h>
 #include <signal.h>
 #include <sys/mman.h>
 #include <unistd.h>
#endif

namespace aquanode::longaudio
{
//=== the folder ===============================================================
static juce::File cacheRoot()
{
   #if JUCE_LINUX || JUCE_BSD
    // (/tmp is memory on many systems)
    const juce::String xdg (juce::CharPointer_UTF8 (std::getenv ("XDG_CACHE_HOME") != nullptr ? std::getenv ("XDG_CACHE_HOME") : ""));
    const auto base = juce::File::isAbsolutePath (xdg) ? juce::File (xdg) : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile (".cache");
    if (base.createDirectory().wasOk() && base.hasWriteAccess())
        return base.getChildFile ("aquanode-long-audio");
   #endif
    return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("aquanode-long-audio");
}

#if JUCE_WASM
juce::File cacheFolder() { auto f = cacheRoot(); f.createDirectory(); return f; }
void tidyLeftovers() {}
#else
namespace
{
   #if JUCE_WINDOWS
    int processId() { static const int id = juce::Random::getSystemRandom().nextInt (0x7ffffff0) + 1; return id; }
    // (a file another process holds open cannot be deleted)
    bool isRunning (const juce::File& folder, int) { const auto lock = folder.getChildFile ("in-use"); return lock.existsAsFile() && ! lock.deleteFile(); }
   #else
    int processId() { return (int) ::getpid(); }
    bool isRunning (const juce::File&, int id) { return id > 0 && (::kill ((pid_t) id, 0) == 0 || errno == EPERM); }
   #endif

    struct Run
    {
        juce::File folder { cacheRoot().getChildFile ("run-" + juce::String (processId())) };
        std::unique_ptr<juce::FileOutputStream> lock;
        Run()
        {
            folder.createDirectory();
            lock = std::make_unique<juce::FileOutputStream> (folder.getChildFile ("in-use"));
            if (lock->openedOk()) { lock->writeByte ('1'); lock->flush(); }
        }
        ~Run() { lock = nullptr; folder.getChildFile ("in-use").deleteFile(); folder.deleteFile(); }   // (the folder only if it is empty)
    };
}
juce::File cacheFolder()
{
    static Run run;
    return run.folder;
}
void tidyLeftovers()
{
    static std::once_flag once;
    std::call_once (once, []
    {
        const auto mine = cacheFolder();
        juce::Thread::launch ([mine]
        {
            const auto tidy = [&mine] (const juce::File& root)
            {
                for (const auto& f : root.findChildFiles (juce::File::findDirectories, false, "run-*"))
                    if (f != mine && ! isRunning (f, f.getFileName().substring (4).getIntValue())) f.deleteRecursively();
                // (7.6.1 and 7.6.2 left theirs here)
                const auto old = juce::Time::getCurrentTime() - juce::RelativeTime::days (1.0);
                for (const auto& f : root.findChildFiles (juce::File::findFiles, false, "long-*.raw"))
                    if (f.getLastModificationTime() < old) f.deleteFile();
            };
            tidy (cacheRoot());
            const auto before = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("aquanode-long-audio");
            if (before != cacheRoot()) tidy (before);
        });
    });
}
#endif

//=== the sounds that are in files ==============================================
#if ! JUCE_WASM
namespace
{
    // one sound's file for the patch, on its way or there
    struct PackJob
    {
        std::mutex m;
        std::condition_variable changed;
        std::shared_ptr<const Packed> result;
        bool running { false }, failed { false };
        std::atomic<bool> cancel { false };
        std::atomic<double> progress { 0.0 };
        void waitUntilDone() { std::unique_lock<std::mutex> l (m); changed.wait (l, [this] { return ! running; }); }
    };

    struct MappedAudio
    {
        juce::File file;
        std::unique_ptr<juce::MemoryMappedFile> map;
        std::unique_ptr<Audio> buffer;
        std::shared_ptr<PackJob> job { std::make_shared<PackJob>() };
        std::shared_ptr<const Peaks> peaks;
        ~MappedAudio();
    };

    struct Registry
    {
        std::mutex m;
        std::map<const float*, MappedAudio*> all;        // by where their first channel begins

        // What the audio threads say is played soon. Each place in the ring carries the number of the wish that is in it,
        // put there last: a wish is read only once it is there as a whole, and never one that a newer one has replaced
        struct Wish
        {
            std::atomic<std::uint64_t> number { 0 };     // counted from 1. 0: nothing yet, or just being written
            std::atomic<const float*> at { nullptr };
            std::atomic<int> frames { 0 };
            void put (std::uint64_t n, const float* where, int howMany) noexcept
            {
                number.store (0, std::memory_order_relaxed);
                std::atomic_thread_fence (std::memory_order_release);
                at.store (where, std::memory_order_relaxed);
                frames.store (howMany, std::memory_order_relaxed);
                number.store (n, std::memory_order_release);
            }
            enum class Is { There, NotYet, Gone };
            Is take (std::uint64_t n, const float*& where, int& howMany) const noexcept
            {
                const auto has = number.load (std::memory_order_acquire);
                if (has != n) return has > n ? Is::Gone : Is::NotYet;
                where = at.load (std::memory_order_relaxed);
                howMany = frames.load (std::memory_order_relaxed);
                std::atomic_thread_fence (std::memory_order_acquire);
                return number.load (std::memory_order_relaxed) == n ? Is::There : Is::Gone;
            }
        };
        static constexpr std::uint64_t kWishes = 512;
        std::array<Wish, kWishes> wishes;
        std::atomic<std::uint64_t> written { 0 };        // how many there were

        // The thread that brings it in: runs while there is a sound in a file. Each one has an end of its own: the next
        // sound may come, and its thread start, while the one before is still on its way out
        struct Fetcher
        {
            std::thread thread;
            std::atomic<bool> stop { false };
        };
        std::unique_ptr<Fetcher> fetcher;                // (with m held)
        std::condition_variable wake;
        void fetchAhead (const Fetcher& mine, std::uint64_t read);

        MappedAudio* find (const Audio& a)               // (with m held)
        {
            if (a.getNumChannels() < 1 || a.getNumSamples() < 1) return nullptr;
            const auto it = all.find (a.getReadPointer (0));
            return it != all.end() && it->second->buffer->getNumSamples() == a.getNumSamples() ? it->second : nullptr;
        }
        void add (MappedAudio* x)
        {
            const std::lock_guard<std::mutex> l (m);
            all[x->buffer->getReadPointer (0)] = x;
            if (fetcher != nullptr) return;
            auto next = std::make_unique<Fetcher>();
            try { next->thread = std::thread ([this, mine = next.get(), from = written.load()] { fetchAhead (*mine, from); }); }
            catch (const std::system_error&) { return; }     // (no thread to be had: the sound plays without it)
            fetcher = std::move (next);
        }
        void remove (MappedAudio* x)
        {
            std::unique_ptr<Fetcher> ended;
            {
                const std::lock_guard<std::mutex> l (m);
                all.erase (x->buffer->getReadPointer (0));
                if (all.empty() && fetcher != nullptr) { fetcher->stop = true; ended = std::move (fetcher); }
            }
            if (ended == nullptr) return;
            wake.notify_all();
            ended->thread.join();
        }
    };
    // (never taken down: a sound may outlive every other static)
    Registry& registry() { static Registry* r = new Registry(); return *r; }

    // (read: the first wish it looks at. Only its own: two of them never share a place to go on from)
    void Registry::fetchAhead (const Fetcher& mine, std::uint64_t read)
    {
        volatile float sink = 0.0f;
        constexpr int kPage = 4096 / (int) sizeof (float);
        int quiet = 0;
        for (;;)
        {
            {
                std::unique_lock<std::mutex> l (m);
                if (wake.wait_for (l, std::chrono::milliseconds (quiet > 40 ? 40 : 8), [&mine] { return mine.stop.load(); })) return;
            }
            const auto now = written.load (std::memory_order_acquire);
            quiet = now == read ? quiet + 1 : 0;
            if (now - read > kWishes) read = now - kWishes;
            while (read != now && ! mine.stop)
            {
                const float* at = nullptr;
                int frames = 0;
                const auto is = wishes[read % kWishes].take (read + 1, at, frames);
                if (is == Wish::Is::NotYet) break;       // (its number is taken, the rest is on its way: in a moment)
                ++read;
                if (is == Wish::Is::Gone) continue;
                const std::lock_guard<std::mutex> l (m);         // (held: the sound cannot go meanwhile)
                auto it = all.upper_bound (at);
                if (at == nullptr || it == all.begin()) continue;
                const auto& a = *(--it)->second->buffer;
                const auto from = (juce::int64) (at - a.getReadPointer (0));
                if (from < 0 || from >= a.getNumSamples()) continue;
                const int n = (int) std::min<juce::int64> (frames, a.getNumSamples() - from);
                for (int c = 0; c < a.getNumChannels(); ++c)
                    for (int i = 0; i < n + kPage; i += kPage)
                        sink = sink + a.getReadPointer (c)[from + std::min (i, n - 1)];
            }
        }
    }

    MappedAudio::~MappedAudio()
    {
        job->cancel = true;
        job->waitUntilDone();
        if (buffer != nullptr) registry().remove (this);
        buffer.reset();
        map.reset();
        file.deleteFile();
    }

    // room for so many bytes, really there (a hole in the file would fail later, while playing)
    bool reserve (const juce::File& file, juce::int64 bytes)
    {
       #if JUCE_LINUX || JUCE_ANDROID
        if (const int fd = ::open (file.getFullPathName().toRawUTF8(), O_CREAT | O_RDWR, 0600); fd >= 0)
        {
            const bool ok = ::posix_fallocate (fd, 0, (off_t) bytes) == 0;
            ::close (fd);
            if (ok) return true;
        }
       #endif
        file.deleteFile();
        juce::FileOutputStream out (file, 1 << 16);
        bool ok = out.openedOk();
        std::vector<char> zeros ((size_t) 1 << 20, 0);
        for (juce::int64 left = bytes; ok && left > 0;)
        {
            const auto n = (size_t) std::min<juce::int64> (left, (juce::int64) zeros.size());
            ok = out.write (zeros.data(), n);
            left -= (juce::int64) n;
        }
        out.flush();
        return ok && out.getStatus().wasOk();
    }

    std::shared_ptr<Audio> makeInFile (int channels, juce::int64 frames)
    {
        const auto folder = cacheFolder();
        const juce::int64 bytes = frames * (juce::int64) channels * (juce::int64) sizeof (float);
        if (folder.getBytesFreeOnVolume() < bytes + (juce::int64) 256 * 1024 * 1024) return nullptr;
        auto m = std::make_shared<MappedAudio>();
        m->file = folder.getChildFile ("long-" + juce::Uuid().toString() + ".raw");
        if (! reserve (m->file, bytes)) return nullptr;
        m->map = std::make_unique<juce::MemoryMappedFile> (m->file, juce::MemoryMappedFile::readWrite, false);
        if (m->map->getData() == nullptr || (juce::int64) m->map->getSize() < bytes) return nullptr;
       #if ! JUCE_WINDOWS
        // (JUCE asks for reading from front to back, which lets go of what was just played: a loop, a slice and a grain go back)
        ::madvise (m->map->getData(), (size_t) m->map->getSize(), MADV_NORMAL);
        m->file.deleteFile();       // (its name only: the room is free again with the map, whatever ends the app)
       #endif
        std::vector<float*> ch;
        for (int c = 0; c < channels; ++c) ch.push_back (static_cast<float*> (m->map->getData()) + (size_t) c * (size_t) frames);
        m->buffer = std::make_unique<Audio> (ch.data(), channels, (int) frames);
        registry().add (m.get());
        return { m, m->buffer.get() };   // (the file goes with the last one who holds the buffer)
    }
}
#endif

std::shared_ptr<Audio> make (int channels, juce::int64 frames)
{
    if (channels < 1 || frames < 1 || frames > kMostFrames) return nullptr;
   #if ! JUCE_WASM
    if (frames > kInMemoryFrames)
    {
        if (auto a = makeInFile (channels, frames)) return a;
       #if JUCE_ANDROID
        return nullptr;
       #else
        if (frames > 3 * kInMemoryFrames) return nullptr;     // (no room on the disk: half an hour at most goes into the memory)
       #endif
    }
   #endif
    try
    {
        auto b = std::make_shared<Audio> (channels, (int) frames);
        b->clear();
        return b;
    }
    catch (const std::bad_alloc&) { return nullptr; }
}

std::shared_ptr<Audio> copyOf (const Audio& a)
{
    auto b = make (juce::jmax (1, a.getNumChannels()), juce::jmax (1, a.getNumSamples()));
    if (b != nullptr)
        for (int c = 0; c < a.getNumChannels(); ++c)
            if (a.getNumSamples() > 0) b->copyFrom (c, 0, a, c, 0, a.getNumSamples());
    return b;
}

std::shared_ptr<Audio> partOf (const Audio& a, juce::int64 from, juce::int64 frames, const std::function<bool (double)>& keepGoing)
{
    from = juce::jlimit ((juce::int64) 0, (juce::int64) juce::jmax (0, a.getNumSamples() - 1), from);
    frames = juce::jlimit ((juce::int64) 1, (juce::int64) juce::jmax (1, a.getNumSamples()) - from, frames);
    auto b = make (juce::jmax (1, a.getNumChannels()), frames);
    if (b == nullptr || a.getNumSamples() < 1) return b;
    constexpr int kStretch = 1 << 20;
    for (juce::int64 at = 0; at < frames; at += kStretch)
    {
        const int n = (int) std::min<juce::int64> (kStretch, frames - at);
        for (int c = 0; c < a.getNumChannels(); ++c) b->copyFrom (c, (int) at, a, c, (int) (from + at), n);
        if (keepGoing != nullptr && ! keepGoing ((double) (at + n) / (double) frames)) return nullptr;
    }
    return b;
}

juce::ChangeBroadcaster& loaded() { static auto* b = new juce::ChangeBroadcaster(); return *b; }

//=== the file for a patch ======================================================
// FLAC (or, for a rate it does not take, WAV) as whole numbers, a stretch at a time
static std::shared_ptr<const Packed> encodeToFile (const Audio& a, double rate, const std::atomic<bool>& cancel, std::atomic<double>* progress)
{
    const int bits = storedBits (a), channels = juce::jlimit (1, 2, a.getNumChannels());
    const auto into = [&] (juce::AudioFormat& format, const char* ending) -> std::shared_ptr<const Packed>
    {
        auto p = std::make_shared<Packed>();
        p->file = cacheFolder().getChildFile ("packed-" + juce::Uuid().toString() + "." + ending);
        p->format = ending;
        p->bits = bits;
        std::unique_ptr<juce::OutputStream> out = std::make_unique<juce::FileOutputStream> (p->file, 1 << 16);
        if (static_cast<juce::FileOutputStream*> (out.get())->failedToOpen()) return nullptr;
        auto writer = format.createWriterFor (out, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (channels).withBitsPerSample (bits));
        if (writer == nullptr) return nullptr;
        constexpr int kStretch = 1 << 18;
        for (int at = 0; at < a.getNumSamples(); at += kStretch)
        {
            if (cancel) return nullptr;
            const int n = juce::jmin (kStretch, a.getNumSamples() - at);
            float* ch[2] { const_cast<float*> (a.getReadPointer (0, at)), const_cast<float*> (a.getReadPointer (channels - 1, at)) };
            if (! writeStored (*writer, Audio (ch, channels, n), bits)) return nullptr;
            if (progress != nullptr) *progress = (double) at / a.getNumSamples();
        }
        writer.reset();
        return p->file.getSize() > 0 ? p : nullptr;
    };
    juce::FlacAudioFormat flac;
    if (auto p = into (flac, "flac")) return p;
    if (cancel) return nullptr;
    juce::WavAudioFormat wav;
    return into (wav, "wav");
}

#if JUCE_WASM
bool isLong (const Audio&) { return false; }
void packLater (const Audio&, double) {}
void attachPacked (const Audio&, std::shared_ptr<const Packed>) {}
std::shared_ptr<const Packed> packed (const Audio& a, double rate) { static const std::atomic<bool> no { false }; return encodeToFile (a, rate, no, nullptr); }
Packing packing() { return {}; }
void attachPeaks (const Audio&, std::shared_ptr<const Peaks>) {}
void soon (const Audio&, juce::int64, int) noexcept {}
static std::shared_ptr<const Peaks> knownPeaks (const Audio&) { return nullptr; }
#else
namespace
{
    std::shared_ptr<PackJob> jobOf (const Audio& a)
    {
        auto& r = registry();
        const std::lock_guard<std::mutex> l (r.m);
        auto* x = r.find (a);
        return x != nullptr ? x->job : nullptr;
    }
    std::atomic<int> packsLeft { 0 };
    std::mutex jobsLock;
    std::vector<std::weak_ptr<PackJob>>& jobs() { static auto* v = new std::vector<std::weak_ptr<PackJob>>(); return *v; }
    std::timed_mutex oneAtATime;       // (two at once only slow each other, and the sound that plays)
}

bool isLong (const Audio& a) { return jobOf (a) != nullptr; }

void packLater (const Audio& a, double rate)
{
    auto job = jobOf (a);
    if (job == nullptr) return;
    {
        const std::lock_guard<std::mutex> l (job->m);
        const bool stale = job->result != nullptr && job->result->bits == 16 && samples24();     // (Save Samples at 24 Bits was switched on since)
        if (job->running || (job->result != nullptr && ! stale)) return;
        job->result = nullptr;
        job->running = true; job->failed = false; job->progress = 0.0;
    }
    ++packsLeft;
    { const std::lock_guard<std::mutex> l (jobsLock); auto& v = jobs(); v.erase (std::remove_if (v.begin(), v.end(), [] (const auto& w) { return w.expired(); }), v.end()); v.push_back (job); }
    // (the sound itself waits for the job before it goes, so the pointers stay good)
    std::vector<float*> ch;
    for (int c = 0; c < a.getNumChannels(); ++c) ch.push_back (const_cast<float*> (a.getReadPointer (c)));
    std::thread ([job, ch, n = a.getNumSamples(), rate]
    {
       #if JUCE_LINUX || JUCE_ANDROID
        [[maybe_unused]] const int nicer = ::nice (10);
       #endif
        std::shared_ptr<const Packed> p;
        {
            std::unique_lock<std::timed_mutex> turn (oneAtATime, std::defer_lock);
            while (! job->cancel && ! turn.try_lock_for (std::chrono::milliseconds (5))) {}
            if (! job->cancel) p = encodeToFile (Audio (ch.data(), (int) ch.size(), n), rate, job->cancel, &job->progress);
        }
        --packsLeft;
        const std::lock_guard<std::mutex> l (job->m);
        job->result = p;
        job->failed = p == nullptr;
        job->progress = 1.0;
        job->running = false;
        job->changed.notify_all();
    }).detach();
}

void attachPacked (const Audio& a, std::shared_ptr<const Packed> p)
{
    if (auto job = jobOf (a))
    {
        const std::lock_guard<std::mutex> l (job->m);
        if (! job->running) job->result = std::move (p);
    }
}

std::shared_ptr<const Packed> packed (const Audio& a, double rate)
{
    static const std::atomic<bool> no { false };
    auto job = jobOf (a);
    if (job == nullptr) return encodeToFile (a, rate, no, nullptr);
    packLater (a, rate);
    job->waitUntilDone();
    const std::lock_guard<std::mutex> l (job->m);
    return job->result;
}

Packing packing()
{
    Packing p;
    p.left = packsLeft.load();
    if (p.left == 0) return p;
    const std::lock_guard<std::mutex> l (jobsLock);
    double sum = 0.0;
    int n = 0;
    for (const auto& w : jobs())
        if (auto j = w.lock()) { const std::lock_guard<std::mutex> jl (j->m); if (j->running) { sum += j->progress.load(); ++n; } }
    p.done = n > 0 ? sum / n : 1.0;
    return p;
}

void attachPeaks (const Audio& a, std::shared_ptr<const Peaks> p)
{
    auto& r = registry();
    const std::lock_guard<std::mutex> l (r.m);
    if (auto* x = r.find (a)) x->peaks = std::move (p);
}
static std::shared_ptr<const Peaks> knownPeaks (const Audio& a)
{
    auto& r = registry();
    const std::lock_guard<std::mutex> l (r.m);
    auto* x = r.find (a);
    return x != nullptr ? x->peaks : nullptr;
}

void soon (const Audio& a, juce::int64 from, int frames) noexcept
{
    if (a.getNumSamples() <= kInMemoryFrames || a.getNumChannels() < 1 || frames < 1) return;
    auto& r = registry();
    from = juce::jlimit ((juce::int64) 0, (juce::int64) a.getNumSamples() - 1, from);
    const auto i = r.written.fetch_add (1, std::memory_order_acq_rel);
    r.wishes[i % Registry::kWishes].put (i + 1, a.getReadPointer (0) + from, juce::jmin (frames, 1 << 18));
}
#endif

std::shared_ptr<const Packed> packedAlready (const Audio& a)
{
   #if ! JUCE_WASM
    if (auto job = jobOf (a))
    {
        const std::lock_guard<std::mutex> l (job->m);
        return job->result;
    }
   #endif
    juce::ignoreUnused (a);
    return nullptr;
}

juce::int64 packedSize (const Audio& a)
{
   #if ! JUCE_WASM
    if (auto job = jobOf (a))
    {
        const std::lock_guard<std::mutex> l (job->m);
        if (job->result != nullptr) return job->result->size();
    }
   #endif
    return (juce::int64) a.getNumSamples() * juce::jlimit (1, 2, a.getNumChannels()) * 5 / 4;      // (16 bits, packed to five eighths)
}

//=== peaks =====================================================================
namespace
{
    struct PeakMaker
    {
        std::shared_ptr<Peaks> peaks { std::make_shared<Peaks>() };
        juce::int64 at { 0 };
        explicit PeakMaker (juce::int64 frames) { peaks->assign ((size_t) (frames / kPeakFrames + 1), { 0.0f, 0.0f }); }
        void take (const float* d, int n)
        {
            for (int i = 0; i < n;)
            {
                const int room = juce::jmin (n - i, kPeakFrames - (int) (at % kPeakFrames));
                auto& p = (*peaks)[(size_t) (at / kPeakFrames)];
                const auto r = juce::FloatVectorOperations::findMinAndMax (d + i, room);
                p.first = juce::jmin (p.first, r.getStart());
                p.second = juce::jmax (p.second, r.getEnd());
                i += room;
                at += room;
            }
        }
    };
}

std::shared_ptr<const Peaks> peaksOf (const Audio& a)
{
    if (auto known = knownPeaks (a)) return known;
    PeakMaker m (a.getNumSamples());
    if (a.getNumChannels() > 0 && a.getNumSamples() > 0) m.take (a.getReadPointer (0), a.getNumSamples());
    attachPeaks (a, m.peaks);
    return m.peaks;
}

//=== reading ===================================================================
static Sound readWith (std::unique_ptr<juce::InputStream> stream, const How& how, std::shared_ptr<const Packed> keepAs)
{
    Sound s;
    s.problem = "unreadable or unsupported audio";
    if (stream == nullptr) return s;
    auto* raw = stream.get();
    std::unique_ptr<juce::AudioFormatReader> reader (formats()->createReaderFor (std::move (stream)));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->numChannels == 0
        || ! (reader->sampleRate > 0 && reader->sampleRate <= 768000))
        return s;
    s.rate = reader->sampleRate;
    s.format = reader->getFormatName();
    if (const int bits = (int) reader->bitsPerSample; bits == 16 || bits == 24 || bits == 32) s.bits = bits;
    const bool mp3 = s.format.containsIgnoreCase ("mp3");
    const bool plain = s.format.containsIgnoreCase ("wav") || s.format.containsIgnoreCase ("aiff");
    juce::int64 length = reader->lengthInSamples;
    if (mp3)
        if (const auto counted = countMp3 (*raw); counted > 0) length = counted;
    s.whole = length;
    juce::int64 from = juce::jlimit ((juce::int64) 0, length - 1, how.from), to = how.to > 0 ? juce::jmin (how.to, length) : length;
    if (how.mostSeconds > 0.0) to = std::min (to, from + (juce::int64) (how.mostSeconds * s.rate));
    bool whole = from == 0 && to == length;
    length = to - from;
    if (length < 1) return s;
    if (length > kMostFrames) { s.problem = "longer than twelve hours"; return s; }

    const int channels = juce::jlimit (1, 2, (int) reader->numChannels);
    auto buffer = make (channels, length);
    if (buffer == nullptr)
    {
        const double gigabytes = (double) length * channels * 4.0 / 1073741824.0;
        s.problem = length > kInMemoryFrames ? "there is not enough free storage (it takes " + juce::String (gigabytes, 1) + " GB while it is loaded)" : juce::String ("more than the memory holds");
        return s;
    }
    const bool inFile = length > kInMemoryFrames;
    PeakMaker peaks (inFile ? length : 0);
    constexpr int kBlock = 1 << 15;
    juce::AudioBuffer<float> block (2, kBlock);
    juce::int64 done = 0;
    while (done < length)
    {
        const int n = (int) std::min<juce::int64> (kBlock, length - done);
        block.clear();
        const bool ok = reader->read (&block, 0, n, from + done, true, reader->numChannels > 1);
        if (! ok && ! mp3)
        {
            if (done == 0) return s;
            length = done;                          // (cut off in the middle: what there is of it)
            break;
        }
        for (int c = 0; c < channels; ++c)
            buffer->copyFrom (c, (int) done, block, c, 0, n);
        if (inFile) peaks.take (block.getReadPointer (0), n);
        done += n;
        if (! ok) { length = done; break; }        // (the file ends here, whatever it said)
        if (how.keepGoing != nullptr && ! how.keepGoing ((double) done / (double) length)) { s.problem = "called off"; return s; }
    }
    if (length < (juce::int64) buffer->getNumSamples())
    {
        auto shorter = make (channels, length);
        if (shorter == nullptr) return s;
        for (int c = 0; c < channels; ++c) shorter->copyFrom (c, 0, *buffer, c, 0, (int) length);
        buffer = shorter;
        if (from == 0 && how.to <= 0 && how.mostSeconds <= 0.0) { whole = true; s.whole = length; }
    }
    if (isLong (*buffer))
    {
        attachPeaks (*buffer, peaks.peaks);
        if (how.pack)
        {
            // a compressed file stays what it is; of a part, or a WAV, a FLAC is made in the background
            if (keepAs != nullptr && whole) attachPacked (*buffer, keepAs);
            else if (whole && ! plain && raw->setPosition (0))
            {
                auto p = std::make_shared<Packed>();
                p->format = mp3 ? "mp3" : s.format.containsIgnoreCase ("flac") ? "flac" : s.format.containsIgnoreCase ("ogg") ? "ogg" : "audio";
                p->file = cacheFolder().getChildFile ("packed-" + juce::Uuid().toString() + "." + p->format);
                juce::FileOutputStream out (p->file, 1 << 16);
                if (out.openedOk() && out.writeFromInputStream (*raw, -1) > 0) { out.flush(); if (out.getStatus().wasOk()) attachPacked (*buffer, p); }
            }
            packLater (*buffer, s.rate);      // (nothing to do where there is one)
        }
    }
    else if (how.original != nullptr)
    {
        how.original->reset();
        if (whole && ! plain && raw->getTotalLength() > 0 && raw->setPosition (0)) raw->readIntoMemoryBlock (*how.original);
    }
    s.audio = buffer;
    s.problem = {};
    return s;
}

Sound readSound (std::unique_ptr<juce::InputStream> stream, const How& how) { return readWith (std::move (stream), how, nullptr); }
Sound readPacked (std::shared_ptr<const Packed> p, const How& how)
{
    if (p == nullptr) return {};
    return readWith (p->file.createInputStream(), how, p);
}

namespace
{
    struct OneLoad { juce::String name; std::atomic<double> done { 0.0 }; };
    std::mutex loadsLock;
    std::vector<std::shared_ptr<OneLoad>>& loads() { static auto* v = new std::vector<std::shared_ptr<OneLoad>>(); return *v; }
}
Loading loading()
{
    const std::lock_guard<std::mutex> l (loadsLock);
    Loading x;
    x.count = (int) loads().size();
    if (x.count > 0) { x.name = loads().front()->name; x.done = loads().front()->done.load(); }
    return x;
}

void loadInBackground (const juce::String& name, std::function<Sound (const std::function<bool (double)>&)> work, std::weak_ptr<void> alive,
                       std::function<void (Sound)> done)
{
   #if JUCE_WASM
    juce::ignoreUnused (name, alive);
    done (work ({}));
   #else
    auto mine = std::make_shared<OneLoad>();
    mine->name = name;
    { const std::lock_guard<std::mutex> l (loadsLock); loads().push_back (mine); }
    juce::Thread::launch ([work = std::move (work), alive, done = std::move (done), mine]
    {
        auto sound = std::make_shared<Sound>();
        try
        {
            *sound = work ([&] (double x) { mine->done = juce::jlimit (0.0, 1.0, x); return ! alive.expired(); });
        }
        catch (const std::bad_alloc&) { sound->audio = nullptr; sound->problem = "more than the memory holds"; }
        { const std::lock_guard<std::mutex> l (loadsLock); auto& v = loads(); v.erase (std::remove (v.begin(), v.end(), mine), v.end()); }
        juce::MessageManager::callAsync ([alive, done, sound]
        {
            if (! alive.expired()) done (std::move (*sound));
            loaded().sendChangeMessage();
        });
    });
   #endif
}

bool letGoOfImport (const juce::File& f)
{
   #if JUCE_ANDROID
    const auto imports = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("Aquanode Modular").getChildFile ("Imported");
    if (f.isAChildOf (imports) && f.getSize() > (juce::int64) 64 * 1024 * 1024) return f.deleteFile();
   #endif
    juce::ignoreUnused (f);
    return false;
}

std::shared_ptr<void> importInUse (const juce::File& f)
{
    return std::shared_ptr<void> (nullptr, [f] (void*) { letGoOfImport (f); });
}

juce::String lengthText (double seconds)
{
    const auto s = (juce::int64) std::llround (juce::jmax (0.0, seconds));
    const auto two = [] (juce::int64 x) { return juce::String (x).paddedLeft ('0', 2); };
    return s >= 3600 ? juce::String (s / 3600) + ":" + two (s / 60 % 60) + ":" + two (s % 60) : juce::String (s / 60) + ":" + two (s % 60);
}
}

void aquanode::somethingLoaded()
{
    if (juce::MessageManager::existsAndIsCurrentThread()) longaudio::loaded().sendChangeMessage();
}
