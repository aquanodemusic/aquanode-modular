// (7.6.3) see SoundRefs.h
#include "SoundRefs.h"
#include "LongAudio.h"
#include "../../Plugins/Host/BorrowedAudio.h"
#include <cstring>

namespace aquanode::sounds
{
Out*& out() { static thread_local Out* o = nullptr; return o; }
In*& in()   { static thread_local In* i = nullptr; return i; }

juce::String nameOf (const juce::AudioBuffer<float>& a, double rate)
{
    const int n = a.getNumSamples(), channels = a.getNumChannels();
    juce::String s;
    s << channels << ":" << n << ":" << juce::String (rate, 3) << ":";
    // (a long one is in a file: looked at all over it would be read from the disk. It is never changed once it is
    // there, and whoever compares holds the other one, so its place tells it apart)
    if (longaudio::isLong (a)) return s + "@" + juce::String::toHexString ((juce::pointer_sized_int) a.getReadPointer (0));
    const int step = juce::jmax (1, n / 65536);
    juce::uint64 h = 1469598103934665603ull;
    for (int c = 0; c < channels; ++c)
    {
        const float* d = a.getReadPointer (c);
        for (int i = 0; i < n; i += step)
        {
            juce::uint32 bits;
            std::memcpy (&bits, d + i, sizeof bits);
            h = (h ^ bits) * 1099511628211ull;
        }
    }
    return s + juce::String::toHexString ((juce::int64) h);
}

juce::String Kept::put (const Live& s)
{
    if (s.audio == nullptr || s.audio->getNumSamples() < 1) return {};
    const auto name = nameOf (*s.audio, s.rate);
    if (all.count (name) > 0) return name;
    if (earlier != nullptr)
        if (const auto it = earlier->all.find (name); it != earlier->all.end())
        {
            auto x = it->second;
            if (s.extra != nullptr) x.extra = s.extra;
            all[name] = std::move (x);
            return name;
        }
    auto x = s;
    // (a plugin's own buffer, lent for the moment)
    if (std::get_deleter<BorrowedAudio> (s.audio) != nullptr) x.audio = longaudio::copyOf (*s.audio);
    if (x.audio == nullptr) return {};
    all[name] = std::move (x);
    return name;
}

bool Kept::get (const juce::String& name, Live& sound)
{
    const auto it = all.find (name);
    if (it == all.end()) return false;
    sound = it->second;
    return true;
}
}
