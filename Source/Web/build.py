#!/usr/bin/env python3
# ============================================================================
# Aquanode Modular (Web): builds the browser version, one self-contained page,
# from the app's own source with Emscripten. See README.md.
#
#   python3 Web/build.py                     (from the repository: writes docs/index.html)
#   python3 build.py --repo PATH --out FILE  (from anywhere else)
#
# 1. JUCE 9.0.6 is cloned into Web/.build/ (once) and patched for WebAssembly
# 2. the project is written from the .jucer: AppConfig.h, JuceHeader.h, BinaryData, a Makefile
# 3. make compiles what changed (headers are tracked) and links aqua.js + aqua.wasm
# 4. the page: page.html with the engine inside it (gzip + base64), named for the app's version
# ============================================================================
import argparse, base64, glob, gzip, os, re, shutil, subprocess, sys, xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
PATCH_VERSION = '2'   # (a JUCE this script patched in another version is cloned again)

def write(path, text):
    # only when it changed, so make rebuilds only what an update touched
    try:
        if open(path).read() == text: return
    except OSError: pass
    open(path, 'w').write(text)

# ---------------------------------------------------------------------------- 1. JUCE
def get_juce(juce, own):
    marker = os.path.join(juce, '.aquanode-web-patch')
    stale = os.path.isdir(os.path.join(juce, 'modules')) and (not os.path.exists(marker) or open(marker).read().strip() != PATCH_VERSION)
    if stale and own:
        print('JUCE was patched by another version of build.py: cloning it again')
        shutil.rmtree(juce)
    if not os.path.isdir(os.path.join(juce, 'modules')):
        subprocess.check_call(['git', 'clone', '--depth', '1', '--branch', '9.0.6', 'https://github.com/juce-framework/JUCE.git', juce])
    patch_juce(juce)
    open(marker, 'w').write(PATCH_VERSION + '\n')

def patch_juce(juce):
    # - platform branches with no JUCE_WASM case (thread priorities, properties file, plugin host type)
    # - JUCE_LITTLE_ENDIAN / JUCE_32BIT for wasm32 (zips, WAV, FLAC and binary state were byte-swapped)
    # - the backend (juce_wasm.cpp): files, the message queue, fonts, windows, menus, file choosers
    # - cooperative threads and host-ticked timers (a page opened from a file cannot use real threads)
    # Running it twice changes nothing.
    J = os.path.join(juce, 'modules') + '/'
    for name in ['juce_wasm.cpp', 'juce_wasm_fonts.h', 'Roboto-OFL.txt']:
        src, dst = os.path.join(HERE, name), J + 'juce_core/native/' + name
        if not os.path.exists(dst) or open(src, 'rb').read() != open(dst, 'rb').read():   # (unchanged: no rebuild)
            shutil.copy(src, dst)
    def sub(path, old, new, count=1):
        p = J + path; s = open(p).read()
        if new in s: return
        assert old in s, (path, old[:60])
        open(p, 'w').write(s.replace(old, new, count))
    sub('juce_core/native/juce_ThreadPriorities_native.h', '       #if JUCE_LINUX || JUCE_BSD\n        { Thread::Priority::highest,    0 },',
        '       #if JUCE_LINUX || JUCE_BSD || JUCE_WASM\n        { Thread::Priority::highest,    0 },')
    sub('juce_data_structures/app_properties/juce_PropertiesFile.cpp', '   #elif JUCE_LINUX || JUCE_BSD || JUCE_ANDROID', '   #elif JUCE_LINUX || JUCE_BSD || JUCE_ANDROID || JUCE_WASM')

    sub('juce_core/native/juce_SystemStats_wasm.cpp', 'namespace juce', '#include <emscripten.h>\n\nnamespace juce')

    sub('juce_gui_basics/juce_gui_basics.cpp', '#elif JUCE_ANDROID\n', '#elif JUCE_WASM\n #define AQWEB_JUCE_PART 4\n #include "../juce_core/native/juce_wasm.cpp"\n #undef AQWEB_JUCE_PART\n\n#elif JUCE_ANDROID\n')
    sub('juce_audio_processors/utilities/juce_PluginHostType.cpp', '   #elif JUCE_IOS\n   #elif JUCE_ANDROID\n   #else\n    #error', '   #elif JUCE_IOS\n   #elif JUCE_ANDROID\n   #elif JUCE_WASM\n   #else\n    #error')

    sub('juce_events/juce_events.cpp', '#elif JUCE_ANDROID\n #include "native/juce_Messaging_android.cpp"', '#elif JUCE_WASM\n #define AQWEB_JUCE_PART 2\n #include "../juce_core/native/juce_wasm.cpp"\n #undef AQWEB_JUCE_PART\n\n#elif JUCE_ANDROID\n #include "native/juce_Messaging_android.cpp"')

    sub('juce_core/juce_core.cpp', '#elif JUCE_WASM\n #include "native/juce_SystemStats_wasm.cpp"\n', '#elif JUCE_WASM\n #include "native/juce_SystemStats_wasm.cpp"\n #define AQWEB_JUCE_PART 1\n #include "native/juce_wasm.cpp"\n #undef AQWEB_JUCE_PART\n')

    sub('juce_core/system/juce_TargetPlatform.h', '#if JUCE_LINUX || JUCE_ANDROID || JUCE_BSD\n', '#if JUCE_WASM\n  // (Aquanode Web) WebAssembly is little-endian with 32-bit pointers\n  #define JUCE_LITTLE_ENDIAN 1\n  #define JUCE_32BIT 1\n#endif\n\n#if JUCE_LINUX || JUCE_ANDROID || JUCE_BSD\n')

    # (Aquanode Web) no timer thread in WebAssembly: the host calls Timer::callPendingTimersSynchronously()
    # between audio blocks, which here first counts the elapsed time down, as the thread would
    sub('juce_events/timers/juce_Timer.cpp', '''    void callTimersSynchronously()
    {
        callTimers();
    }
''', '''    void callTimersSynchronously()
    {
       #if JUCE_WASM
        const auto now = Time::getMillisecondCounter();
        const auto elapsed = (int) (now >= wasmLastTick ? (now - wasmLastTick) : 0);
        wasmLastTick = now;
        bool empty;
        {
            const LockType::ScopedLockType sl (lock);
            empty = timers.empty();
        }
        if (empty || getTimeUntilFirstTimer (elapsed) > 0)
            return;
       #endif
        callTimers();
    }
   #if JUCE_WASM
    uint32 wasmLastTick = Time::getMillisecondCounter();
   #endif
''')

    # (Aquanode Web) no worker threads in WebAssembly: a job added to a ThreadPool runs right away
    sub('juce_core/threads/juce_ThreadPool.cpp', '''        for (auto* t : threads)
            t->notify();
    }
}''', '''        for (auto* t : threads)
            t->notify();

       #if JUCE_WASM
        if (! threads.isEmpty())
        {
            const auto end = Time::getMillisecondCounter() + 5000;
            for (int n = 0; n < 100000 && Time::getMillisecondCounter() < end; ++n)
                if (! runNextJob (*threads.getFirst()))
                    break;
        }
       #endif
    }
}''')

    # (Aquanode Web) cooperative threads for WebAssembly (no real threads in a page opened from a file):
    # a started Thread takes turns, run from the host between audio blocks. Inside a turn, wait() ends
    # the turn (it unwinds out of run()); the next turn starts run() from the top again once the thread
    # is notified or its wait timed out. Worker loops ("while (! threadShouldExit()) { work(); wait(); }")
    # behave as with a real thread. The Timer thread stays off: the host ticks the timers itself.
    sub('juce_core/threads/juce_Thread.cpp', '''void Thread::threadEntryPoint()
{''', '''#if JUCE_WASM
namespace wasmcoop
{
    struct Yield {};
    struct Entry { Thread* thread; double wakeAt; bool notified; };
    static std::vector<Entry>& entries() { static std::vector<Entry> e; return e; }
    static Thread* current = nullptr;
    static double nowMs() { return Time::getMillisecondCounterHiRes(); }
    static Entry* find (const Thread* t)
    {
        for (auto& e : entries()) if (e.thread == t) return &e;
        return nullptr;
    }
    static void remove (const Thread* t)
    {
        auto& v = entries();
        v.erase (std::remove_if (v.begin(), v.end(), [t] (const Entry& e) { return e.thread == t; }), v.end());
    }
    static std::function<void (Thread*)> finish;   // set from inside Thread (its private members)
    bool insideTurn() { return current != nullptr; }
    [[noreturn]] void yieldFor (double ms)
    {
        if (auto* e = find (current))
            e->wakeAt = nowMs() + (ms < 0.0 ? 1.0e12 : juce::jmax (1.0, ms));
        throw Yield {};
    }
    void runTurn (Thread* t);
}
#endif

void Thread::threadEntryPoint()
{''')
    sub('juce_core/threads/juce_Thread.cpp', '''bool Thread::isThreadRunning() const
{''', '''#if JUCE_WASM
bool Thread::createNativeThread (Priority)
{
    if (threadName.endsWith (": Timer"))
        return false;   // the host ticks the timers itself
    if (wasmcoop::finish == nullptr)
        wasmcoop::finish = [] (Thread* t)
        {
            const bool del = t->deleteOnThreadEnd;
            t->closeThreadHandle();
            if (del) delete t;
        };
    threadHandle = (void*) this;
    threadId = (ThreadID) this;
    wasmcoop::remove (this);
    wasmcoop::entries().push_back ({ this, 0.0, true });
    return true;
}
void Thread::killThread() { wasmcoop::remove (this); }

void wasmcoop::runTurn (Thread* t)
{
    auto* e = find (t);
    if (e == nullptr) return;
    e->notified = false;
    e->wakeAt = 1.0e12;
    bool finished = false;
    auto* prev = current;
    current = t;
    auto holder = getCurrentThreadHolder();
    holder->value = t;
    try { t->run(); finished = true; }
    catch (const Yield&) {}
    catch (...) { finished = true; }
    holder->value = prev;
    current = prev;
    if (finished && find (t) != nullptr)
    {
        remove (t);
        finish (t);
    }
}

// the host calls this between audio blocks: every thread whose turn it is
int juce_wasmRunThreadTurns()
{
    static bool busy = false;
    if (busy || wasmcoop::insideTurn()) return 0;
    busy = true;
    int n = 0;
    const auto now = wasmcoop::nowMs();
    std::vector<Thread*> due;
    for (auto& e : wasmcoop::entries())
        if (e.notified || now >= e.wakeAt) due.push_back (e.thread);
    for (auto* t : due) { wasmcoop::runTurn (t); ++n; }
    busy = false;
    return n;
}
#endif

bool Thread::isThreadRunning() const
{''')
    sub('juce_core/threads/juce_Thread.cpp', '''bool Thread::wait (double timeOutMilliseconds) const
{
    return defaultEvent.wait (timeOutMilliseconds);
}

bool Thread::wait (Seconds timeOut) const
{
    return defaultEvent.wait (timeOut);
}

void Thread::wait() const
{
    defaultEvent.wait();
}

void Thread::notify() const
{
    defaultEvent.signal();
}''', '''bool Thread::wait (double timeOutMilliseconds) const
{
   #if JUCE_WASM
    if (wasmcoop::current == this)
    {
        if (auto* e = wasmcoop::find (this); e != nullptr && e->notified) { e->notified = false; return true; }
        wasmcoop::yieldFor (timeOutMilliseconds);
    }
    return false;
   #else
    return defaultEvent.wait (timeOutMilliseconds);
   #endif
}

bool Thread::wait (Seconds timeOut) const
{
   #if JUCE_WASM
    return wait ((double) timeOut.count() * 1000.0);
   #else
    return defaultEvent.wait (timeOut);
   #endif
}

void Thread::wait() const
{
   #if JUCE_WASM
    wait (-1.0);
   #else
    defaultEvent.wait();
   #endif
}

void Thread::notify() const
{
   #if JUCE_WASM
    if (auto* e = wasmcoop::find (this)) e->notified = true;
   #endif
    defaultEvent.signal();
}''')
    # stopping a cooperative thread: tell it, give it one last turn to see that, then it is gone
    sub('juce_core/threads/juce_Thread.cpp', '''bool Thread::waitForThreadToExit (Seconds timeOut) const
{''', '''bool Thread::waitForThreadToExit (Seconds timeOut) const
{
   #if JUCE_WASM
    if (wasmcoop::find (this) != nullptr)
    {
        if (wasmcoop::current != this)
            wasmcoop::runTurn (const_cast<Thread*> (this));
        if (wasmcoop::find (this) != nullptr)
        {
            wasmcoop::remove (this);
            const_cast<Thread*> (this)->closeThreadHandle();
        }
        return true;
    }
    if (! isThreadRunning()) return true;
   #endif''')
    sub('juce_core/threads/juce_Thread.cpp', '''void Thread::waitForThreadToExit() const
{''', '''void Thread::waitForThreadToExit() const
{
   #if JUCE_WASM
    waitForThreadToExit (Seconds { 1.0 });
    return;
   #endif''')
    # sleeping inside a turn ends the turn for that long
    sub('juce_core/native/juce_SharedCode_posix.h', '''void JUCE_CALLTYPE Thread::sleep (int millisecs)
{''', '''void JUCE_CALLTYPE Thread::sleep (int millisecs)
{
   #if JUCE_WASM
    if (wasmcoop::insideTurn()) wasmcoop::yieldFor ((double) millisecs);
    return;
   #endif''')
    import re as _re
    _p = J + 'juce_core/native/juce_SharedCode_posix.h'; _s = open(_p).read()
    _m = _re.search(r'void JUCE_CALLTYPE Thread::sleep \(Milliseconds [a-zA-Z]*\)\n\{', _s)
    if _m and not _s[_m.end():].lstrip().startswith('#if JUCE_WASM'):
        _s = _s[:_m.end()] + '''
   #if JUCE_WASM
    if (wasmcoop::insideTurn()) wasmcoop::yieldFor (1.0);
    return;
   #endif''' + _s[_m.end():]
    if 'namespace wasmcoop { bool insideTurn();' not in _s:
        _i = _s.index('void JUCE_CALLTYPE Thread::sleep (')
        _s = _s[:_i] + '''#if JUCE_WASM
namespace wasmcoop { bool insideTurn(); [[noreturn]] void yieldFor (double ms); }
#endif

''' + _s[_i:]
    open(_p, 'w').write(_s)
    # an event waited for inside a turn: the turn ends and comes back soon (events are polled)
    sub('juce_core/threads/juce_WaitableEvent.cpp', '''bool WaitableEvent::wait (Seconds timeOut) const
{''', '''bool WaitableEvent::wait (Seconds timeOut) const
{
   #if JUCE_WASM
    {
        std::unique_lock<std::mutex> lk (mutex);
        if (triggered) { if (! useManualReset) triggered = false; return true; }
    }
    if (wasmcoop::insideTurn()) wasmcoop::yieldFor (juce::jmin (50.0, (double) timeOut.count() * 1000.0));
    return false;
   #endif''')
    sub('juce_core/threads/juce_WaitableEvent.cpp', '''void WaitableEvent::wait() const
{''', '''void WaitableEvent::wait() const
{
   #if JUCE_WASM
    {
        std::unique_lock<std::mutex> lk (mutex);
        if (triggered) { if (! useManualReset) triggered = false; return; }
    }
    if (wasmcoop::insideTurn()) wasmcoop::yieldFor (50.0);
    return;
   #endif''')


    # pop-up menus: the page shows them (juce_wasm.cpp, juce_wasmShowMenu)
    sub('juce_gui_basics/menus/juce_PopupMenu.cpp', '''int PopupMenu::showWithOptionalCallback (const Options& options,
                                         ModalComponentManager::Callback* userCallback,
                                         [[maybe_unused]] bool canBeModal)
{''', '''#if JUCE_WASM
void juce_wasmShowMenu (const PopupMenu&, ModalComponentManager::Callback*);   // (juce_wasm.cpp: the page shows it)
#endif
int PopupMenu::showWithOptionalCallback (const Options& options,
                                         ModalComponentManager::Callback* userCallback,
                                         [[maybe_unused]] bool canBeModal)
{
   #if JUCE_WASM
    juce_wasmShowMenu (*this, userCallback);
    return 0;
   #endif''')

    # text: the engine carries Roboto (juce_wasm.cpp), so panels and plugin windows can draw their words
    sub('juce_graphics/juce_graphics.cpp', '#elif JUCE_ANDROID\n #include "fonts/juce_TypefaceFileCache.h"\n #include "native/juce_GraphicsContext_android.cpp"',
        '#elif JUCE_WASM\n #define AQWEB_JUCE_PART 3\n #include "../juce_core/native/juce_wasm.cpp"\n #undef AQWEB_JUCE_PART\n\n#elif JUCE_ANDROID\n #include "fonts/juce_TypefaceFileCache.h"\n #include "native/juce_GraphicsContext_android.cpp"')
    print('JUCE patched for WebAssembly:', juce)

# ---------------------------------------------------------------------------- 2. the project
def find_jucer(repo):
    # (7.5.3) the synth project: Aquanode_Modular_Linux_Synth.jucer (the release), or the older names
    for name in ('Aquanode_Modular_Linux_Synth.jucer', 'Aquanode_Modular_Linux.jucer', 'Aquanode_Modular.jucer'):
        if os.path.exists(os.path.join(repo, name)):
            return os.path.join(repo, name)
    sys.exit('no Aquanode Modular .jucer in ' + repo)

def make_project(repo, juce, build):
    jucer = find_jucer(repo)
    root = ET.parse(jucer).getroot()
    files = root.findall('.//FILE')
    sources = [f.get('file') for f in files if f.get('compile') == '1']
    resources = [f.get('file') for f in files if f.get('resource') == '1']
    opts = {}
    for e in root.iter('JUCEOPTIONS'):
        opts.update(e.attrib)
    version = root.get('version', '1.0.0')
    vnum = '0x%02x%02x%02x' % tuple(int(x) for x in (version.split('.') + ['0', '0'])[:3])
    name = root.get('pluginName', root.get('name', 'Plugin'))
    chars = root.get('pluginCharacteristicsValue', '')
    def code4(s): return '0x' + ''.join('%02x' % ord(c) for c in (s + '    ')[:4])

    lib = os.path.join(build, 'JuceLibraryCode'); os.makedirs(lib, exist_ok=True)
    # modules the code really uses (OpenGL, video, JavaScript, OSC, animation, box2d are not)
    used = ['juce_audio_basics', 'juce_audio_devices', 'juce_audio_formats', 'juce_audio_processors', 'juce_audio_processors_headless',
            'juce_audio_utils', 'juce_core', 'juce_data_structures', 'juce_dsp', 'juce_events', 'juce_graphics', 'juce_gui_basics',
            'juce_gui_extra', 'juce_midi_ci']
    unused = ['juce_animation', 'juce_box2d', 'juce_javascript', 'juce_opengl', 'juce_osc', 'juce_video']
    cfg = ['#pragma once', '// Aquanode Modular - WebAssembly build configuration (generated by build.py from %s)' % os.path.basename(jucer),
           '#define JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED 1']
    for k, v in opts.items():
        cfg.append('#define %s %s' % (k, v))
    cfg += ['#define JUCE_USE_CURL 0', '#define JUCE_WEB_BROWSER 0', '#define JUCE_PLUGINHOST_VST3 0', '#define JUCE_PLUGINHOST_VST 0',
            '#define JUCE_PLUGINHOST_AU 0', '#define JUCE_PLUGINHOST_LADSPA 0', '#define JUCE_PLUGINHOST_LV2 0', '#define JUCE_PLUGINHOST_ARA 0',
            '#define JUCE_USE_CAMERA 0', '#define JUCE_STANDALONE_APPLICATION 0', '#define JUCE_DISPLAY_SPLASH_SCREEN 0',
            '#define JUCE_USE_FLAC 1', '#define JUCE_USE_OGGVORBIS 1', '#define JUCE_USE_LAME_AUDIO_FORMAT 0',
            '#define JUCE_USE_WINDOWS_MEDIA_FORMAT 0', '#define JUCE_ASIO 0', '#define JUCE_WASAPI 0', '#define JUCE_DIRECTSOUND 0',
            '#define JUCE_ALSA 0', '#define JUCE_JACK 0', '#define JUCE_OPENGL3 0']
    cfg += ['#define JUCE_MODULE_AVAILABLE_%s 1' % m for m in used] + ['#define JUCE_MODULE_AVAILABLE_%s 0' % m for m in unused]
    for k in ['VST', 'VST3', 'AU', 'AUv3', 'AAX', 'Standalone', 'Unity', 'LV2']:
        cfg.append('#define JucePlugin_Build_%s 0' % k)
    cfg += ['#define JucePlugin_Enable_IAA 0', '#define JucePlugin_Enable_ARA 0',
            '#define JucePlugin_Name "%s"' % name, '#define JucePlugin_Desc "%s"' % name,
            '#define JucePlugin_Manufacturer "%s"' % root.get('companyName', ''), '#define JucePlugin_ManufacturerWebsite ""',
            '#define JucePlugin_ManufacturerEmail "%s"' % root.get('companyEmail', ''),
            '#define JucePlugin_ManufacturerCode %s' % code4(root.get('pluginManufacturerCode', 'Manu')),
            '#define JucePlugin_PluginCode %s' % code4(root.get('pluginCode', 'Plug')),
            '#define JucePlugin_IsSynth %d' % ('pluginIsSynth' in chars), '#define JucePlugin_WantsMidiInput %d' % ('pluginWantsMidiIn' in chars),
            '#define JucePlugin_ProducesMidiOutput %d' % ('pluginProducesMidiOut' in chars), '#define JucePlugin_IsMidiEffect %d' % ('pluginIsMidiEffectPlugin' in chars),
            '#define JucePlugin_EditorRequiresKeyboardFocus 0', '#define JucePlugin_Version %s' % version,
            '#define JucePlugin_VersionCode %s' % vnum, '#define JucePlugin_VersionString "%s"' % version,
            '#define JucePlugin_VSTUniqueID JucePlugin_PluginCode', '#define JucePlugin_VSTCategory kPlugCategSynth',
            '#define JucePlugin_Vst3Category "Instrument|Synth"', "#define JucePlugin_AUMainType 'aumu'",
            '#define JucePlugin_AUSubType JucePlugin_PluginCode', '#define JucePlugin_AUExportPrefix AquanodeModularAU',
            '#define JucePlugin_AUExportPrefixQuoted "AquanodeModularAU"', '#define JucePlugin_AUManufacturerCode JucePlugin_ManufacturerCode',
            '#define JucePlugin_CFBundleIdentifier com.aquanodemusic.AquanodeModular', '#define JucePlugin_AAXIdentifier com.aquanodemusic.AquanodeModular',
            '#define JucePlugin_AAXManufacturerCode JucePlugin_ManufacturerCode', '#define JucePlugin_AAXProductId JucePlugin_PluginCode',
            '#define JucePlugin_AAXCategory 0', '#define JucePlugin_AAXDisableBypass 0', '#define JucePlugin_AAXDisableMultiMono 0',
            '#define JucePlugin_IAAType 0x61757269', '#define JucePlugin_IAASubType JucePlugin_PluginCode', '#define JucePlugin_IAAName "%s"' % name,
            '#define JucePlugin_VSTNumMidiInputs 16', '#define JucePlugin_VSTNumMidiOutputs 16', '#define JucePlugin_ARAContentTypes 0',
            '#define JucePlugin_ARATransformationFlags 0', '#define JucePlugin_ARAFactoryID ""', '#define JucePlugin_ARADocumentArchiveID ""',
            '#define JucePlugin_ARACompatibleArchiveIDs ""', '#define JucePlugin_MaxNumInputChannels 2', '#define JucePlugin_MaxNumOutputChannels 2',
            '#define JucePlugin_IsWeb 1']
    write(os.path.join(lib, 'AppConfig.h'), '\n'.join(cfg) + '\n')

    hdr = ['#pragma once', '#include "AppConfig.h"'] + ['#include <%s/%s.h>' % (m, m) for m in sorted(used)] + ['#include "BinaryData.h"',
           '#if ! JUCE_DONT_DECLARE_PROJECTINFO', 'namespace ProjectInfo', '{',
           '    const char* const  projectName    = "%s";' % root.get('name', name),
           '    const char* const  companyName    = "%s";' % root.get('companyName', ''),
           '    const char* const  versionString  = "%s";' % version, '    const int          versionNumber  = %s;' % vnum, '}', '#endif']
    write(os.path.join(lib, 'JuceHeader.h'), '\n'.join(hdr) + '\n')

    # BinaryData: names as the Projucer makes them
    h = ['#pragma once', 'namespace BinaryData', '{']; c = ['#include "BinaryData.h"', 'namespace BinaryData', '{']; names = []
    for r in resources:
        data = open(os.path.join(repo, r), 'rb').read(); fn = os.path.basename(r)
        n = re.sub(r'[^A-Za-z0-9_]', '_', fn); n = ('_' + n) if n[0].isdigit() else n; names.append((n, fn))
        h += ['    extern const char*   %s;' % n, '    const int            %sSize = %d;' % (n, len(data))]
        c += ['static const unsigned char temp_%s[] = {%s0,0};' % (n, ''.join('%d,' % x for x in data)), 'const char* %s = (const char*) temp_%s;' % (n, n)]
    h += ['    const int namedResourceListSize = %d;' % len(names), '    extern const char* namedResourceList[];', '    extern const char* originalFilenames[];',
          '    const char* getNamedResource (const char* resourceNameUTF8, int& dataSizeInBytes);',
          '    const char* getNamedResourceOriginalFilename (const char* resourceNameUTF8);', '}']
    c += ['const char* namedResourceList[] = { %s };' % ', '.join('"%s"' % n for n, _ in names) if names else 'const char* namedResourceList[] = { nullptr };',
          'const char* originalFilenames[] = { %s };' % ', '.join('"%s"' % f for _, f in names) if names else 'const char* originalFilenames[] = { nullptr };',
          'static int cmp (const char* a, const char* b) { while (*a && *a == *b) { ++a; ++b; } return *a - *b; }',
          'const char* getNamedResource (const char* r, int& size) {']
    c += ['    if (cmp (r, "%s") == 0) { size = %sSize; return %s; }' % (n, n, n) for n, _ in names]
    c += ['    size = 0; return nullptr; }', 'const char* getNamedResourceOriginalFilename (const char* r) {',
          '    for (int i = 0; i < namedResourceListSize; ++i) if (cmp (namedResourceList[i], r) == 0) return originalFilenames[i];', '    return nullptr; }', '}']
    write(os.path.join(lib, 'BinaryData.h'), '\n'.join(h) + '\n'); write(os.path.join(lib, 'BinaryData.cpp'), '\n'.join(c) + '\n')

    # Makefile
    common = '-IJuceLibraryCode -I%s/modules -I%s/Source -DNDEBUG=1 -DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 -include JuceLibraryCode/AppConfig.h -fwasm-exceptions -w' % (juce, repo)
    # -MMD -MP: each object's headers and included .cpp files go in a .d file, so make rebuilds what an edit touches
    mk = ['# generated by build.py', 'OPT ?= -O2', 'CXXFLAGS = -std=c++20 $(OPT) -MMD -MP ' + common,
          'CFLAGS = $(OPT) -MMD -MP -sSUPPORT_LONGJMP=wasm ' + common, 'OBJS =', '']
    rules = []
    def add(src, obj, cc):
        mk.append('OBJS += ' + obj)
        rules.append('%s: %s\n\t@mkdir -p $(dir $@)\n\t@%s -c $< -o $@ && echo "  ok $(notdir $<)"\n' % (obj, src, cc))
    # WebHooks.cpp: its sections compile some of the app's files with the page's hooks after them, in their place
    overrides = {}
    for n, inc in re.findall(r'#elif AQWEB_HOOK == (\d+)[^\n]*\n#include "([^"]+\.cpp)"', open(os.path.join(HERE, 'WebHooks.cpp')).read()):
        overrides['Source/' + inc] = int(n)
    for s in sources:
        # Vita (Vital) needs its SSE2 path, which Emscripten maps onto WebAssembly SIMD
        extra = ' -msimd128 -msse2' if '/Plugins/Vita/' in '/' + s else ''
        obj = 'obj/src/' + s.replace('/', '__').rsplit('.', 1)[0] + '.o'
        if s in overrides: add(os.path.join(HERE, 'WebHooks.cpp'), obj, 'em++ $(CXXFLAGS) -DAQWEB_HOOK=%d' % overrides.pop(s) + extra)
        else: add(os.path.join(repo, s), obj, 'em++ $(CXXFLAGS)' + extra)
    for s in overrides: print('note: %s is not in the project (its hook in WebHooks.cpp is not built)' % s)
    for m in used:
        d = os.path.join(juce, 'modules', m)
        for f in sorted(os.listdir(d)):
            if f.endswith('.cpp'): add(os.path.join(d, f), 'obj/juce/' + f[:-4] + '.o', 'em++ $(CXXFLAGS)')
            elif f.endswith('.c'): add(os.path.join(d, f), 'obj/juce/' + f[:-2] + '.o', 'emcc $(CFLAGS)')
    add('JuceLibraryCode/BinaryData.cpp', 'obj/BinaryData.o', 'em++ $(CXXFLAGS)')
    add(os.path.join(HERE, 'WebBridge.cpp'), 'obj/WebBridge.o', 'em++ $(CXXFLAGS)')
    exports = ','.join('_aq_' + f for f in ['init', 'out', 'in', 'midi', 'process', 'pump', 'registry', 'descriptor', 'patch', 'param', 'live',
                                            'command', 'import', 'export', 'blob', 'state', 'set_state', 'malloc', 'free', 'input', 'events', 'watching', 'frames', 'panel_mouse', 'panel_key', 'keycodes'])
    mk += ['', 'all: aqua.js', '', '-include $(OBJS:.o=.d)', '', 'aqua.js: $(OBJS)',
           '\tem++ $(OPT) -msimd128 -fwasm-exceptions -sSUPPORT_LONGJMP=wasm $(OBJS) -o aqua.js -sMODULARIZE=1 -sEXPORT_NAME=AquaWasm '
           '-sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728 -sMAXIMUM_MEMORY=2147483648 -sSTACK_SIZE=2097152 '
           '-sERROR_ON_UNDEFINED_SYMBOLS=0 -sWARN_ON_UNDEFINED_SYMBOLS=0 -sINCOMING_MODULE_JS_API=wasmBinary,print,printErr '
           '-sEXPORTED_FUNCTIONS=%s -sEXPORTED_RUNTIME_METHODS=UTF8ToString,stringToUTF8,lengthBytesUTF8,HEAPF32,HEAPU8' % exports, ''] + rules
    write(os.path.join(build, 'Makefile'), '\n'.join(mk) + '\n')
    print('%d sources, %d resources' % (len(sources), len(resources)))

# ---------------------------------------------------------------------------- 4. the page
def build_page(build, out, version):
    shell = open(os.path.join(HERE, 'page.html')).read()
    glue = open(os.path.join(build, 'aqua.js')).read()
    wasm = open(os.path.join(build, 'aqua.wasm'), 'rb').read()
    gz = gzip.compress(wasm, 9)
    assert '</script' not in glue
    page = (shell.replace('Aquanode Modular __VERSION__', 'Aquanode Modular ' + version if version else 'Aquanode Modular')
                 .replace('<script type="text/plain" id="aqua-glue">/*__GLUE__*/</script>', '<script type="text/plain" id="aqua-glue">' + glue + '</script>', 1)
                 .replace('<script type="application/octet-stream" id="aqua-wasm">/*__WASM__*/</script>',
                          '<script type="application/octet-stream" id="aqua-wasm">' + base64.b64encode(gz).decode() + '</script>', 1))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    open(out, 'w').write(page)
    # GitHub Pages: publish the folder as it is (no Jekyll run over the page)
    if os.path.basename(os.path.dirname(out)) == 'docs':
        open(os.path.join(os.path.dirname(out), '.nojekyll'), 'a').close()
    print('engine %.1f MB (%.1f MB compressed), page %.1f MB -> %s' % (len(wasm) / 1e6, len(gz) / 1e6, len(page) / 1e6, out))

# ----------------------------------------------------------------------------
def main():
    up = os.path.dirname(HERE)
    if not glob.glob(os.path.join(up, '*.jucer')):   # (7.5.3) Source/Web: the repository is two folders up
        up = os.path.dirname(up)
    a = argparse.ArgumentParser(description='Builds the browser version of Aquanode Modular (see README.md).')
    a.add_argument('--repo', default=up if glob.glob(os.path.join(up, '*.jucer')) else None,
                   help='the repository (its .jucer and Source/); default: the one this script is in')
    a.add_argument('--out', help='the page to write; default: <repo>/docs/index.html')
    a.add_argument('--juce', help='a JUCE 9.0.6 to use (patched in place); default: one cloned into Web/.build/')
    a.add_argument('--opt', default='-O2', help='optimisation (default -O2)')
    a.add_argument('--jobs', type=int, default=os.cpu_count() or 4, help='compile jobs at once (default: the CPU count)')
    o = a.parse_args()
    if not o.repo: a.error('no .jucer in the folder above this one: give --repo')
    repo = os.path.abspath(o.repo)
    out = os.path.abspath(o.out or os.path.join(repo, 'docs', 'index.html'))
    juce = os.path.abspath(o.juce or os.path.join(HERE, '.build', 'JUCE-9.0.6'))
    build = os.path.join(HERE, '.build', 'engine')
    if not shutil.which('em++'): sys.exit("Emscripten not found: run 'source /path/to/emsdk/emsdk_env.sh' first")
    os.makedirs(build, exist_ok=True)
    get_juce(juce, own=not o.juce)
    make_project(repo, juce, build)
    subprocess.check_call(['make', '-C', build, '-j%d' % o.jobs, 'OPT=' + o.opt])
    m = re.search(r'<JUCERPROJECT[^>]*?\sversion="([^"]+)"', open(find_jucer(repo)).read(), re.S)
    build_page(build, out, m.group(1) if m else '')

if __name__ == '__main__':
    main()
