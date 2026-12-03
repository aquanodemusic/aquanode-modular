#pragma once
// Aquanode Modular - Aqua Vibrio

#include "../../../../Engine/Tuning.h"
#include <JuceHeader.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <unordered_map>
#include <vector>

namespace aquanode
{

enum class ParamType { Rotary, RotarySteppedList, Combo, Button, HBar };
enum class SocketKind { Audio, Modulation, Midi };
enum class SocketDirection { Input, Output };
enum class ModuleSection { InputOutput = 0, Oscillator, Filter, Effect, Utility };

inline const char* sectionName (ModuleSection s)
{
    switch (s)
    {
        case ModuleSection::InputOutput: return "Input / Output";
        case ModuleSection::Oscillator:  return "Sound Generation";
        case ModuleSection::Filter:      return "Filter";
        case ModuleSection::Effect:      return "Effect";
        case ModuleSection::Utility:     return "Utility";
    }
    return "";
}

inline juce::Colour sectionColour (ModuleSection s)
{
    switch (s)
    {
        case ModuleSection::InputOutput: return juce::Colour (0xffd9c34a);
        case ModuleSection::Oscillator:  return juce::Colour (0xff4a86d9);
        case ModuleSection::Filter:      return juce::Colour (0xff53b06a);
        case ModuleSection::Effect:      return juce::Colour (0xff53b06a);
        case ModuleSection::Utility:     return juce::Colour (0xffd970b0);
    }
    return juce::Colours::grey;
}

inline const std::array<ModuleSection, 5>& allSections()
{
    static const std::array<ModuleSection, 5> s {
        ModuleSection::InputOutput, ModuleSection::Oscillator,
        ModuleSection::Filter, ModuleSection::Effect, ModuleSection::Utility };
    return s;
}

struct ParamSpec
{
    juce::String id;
    juce::String label;
    ParamType type { ParamType::Rotary };
    float minValue { 0.0f }, maxValue { 1.0f }, defaultValue { 0.0f };
    bool logarithmic { false };
    float interval { 0.0f };
    juce::StringArray choices;
    int widthUnits { 1 };
    int row { 0 };
    juce::String unitSuffix;
    juce::String visibleWhenParamId;
    float visibleWhenEquals { 0.0f };
    bool hidden { false };

    ParamSpec& visibleWhen (const juce::String& paramId, float equals)
    {
        visibleWhenParamId = paramId;
        visibleWhenEquals = equals;
        return *this;
    }

    ParamSpec& hide() { hidden = true; return *this; }

    bool modulatable { true };

    ParamSpec& noMod() { modulatable = false; return *this; }

    bool hiddenCableTarget { false };
    ParamSpec& cableTargetInCustomUI() { hiddenCableTarget = true; return *this; }
};

inline ParamSpec makeRotary (juce::String id, juce::String label,
                             float mn, float mx, float def, int row = 0,
                             juce::String suffix = {}, bool log = false, float interval = 0.0f)
{
    ParamSpec p;
    p.id = std::move (id);   p.label = std::move (label);
    p.type = ParamType::Rotary;
    p.minValue = mn; p.maxValue = mx; p.defaultValue = def;
    p.logarithmic = log; p.interval = interval;
    p.row = row; p.unitSuffix = std::move (suffix);
    return p;
}

inline ParamSpec makeCombo (juce::String id, juce::String label,
                            juce::StringArray choices, int defaultIndex,
                            int row = 0, int widthUnits = 2)
{
    ParamSpec p;
    p.id = std::move (id);   p.label = std::move (label);
    p.type = ParamType::Combo;
    p.choices = std::move (choices);
    p.minValue = 0.0f; p.maxValue = (float) (p.choices.size() - 1);
    p.defaultValue = (float) defaultIndex;
    p.widthUnits = widthUnits; p.row = row;
    return p;
}

inline ParamSpec makeSteppedList (juce::String id, juce::String label,
                                  juce::StringArray choices, int defaultIndex, int row = 0)
{
    ParamSpec p;
    p.id = std::move (id);   p.label = std::move (label);
    p.type = ParamType::RotarySteppedList;
    p.choices = std::move (choices);
    p.minValue = 0.0f; p.maxValue = (float) (p.choices.size() - 1);
    p.defaultValue = (float) defaultIndex;
    p.interval = 1.0f; p.row = row;
    return p;
}

inline ParamSpec makeHBar (juce::String id, juce::String label,
                           float mn, float mx, float def, int row = 0,
                           juce::String suffix = {}, int widthUnits = 5)
{
    ParamSpec p;
    p.id = std::move (id);   p.label = std::move (label);
    p.type = ParamType::HBar;
    p.minValue = mn; p.maxValue = mx; p.defaultValue = def;
    p.row = row; p.widthUnits = widthUnits;
    p.unitSuffix = std::move (suffix);
    return p;
}

inline ParamSpec makeButton (juce::String id, juce::String label, int row = 0, int widthUnits = 1)
{
    ParamSpec p;
    p.id = std::move (id);   p.label = std::move (label);
    p.type = ParamType::Button;
    p.widthUnits = widthUnits; p.row = row;
    return p;
}

struct CustomParamCableTargets
{
    virtual ~CustomParamCableTargets() = default;

    virtual juce::String paramTargetAt (juce::Point<int> localPos) const = 0;

    virtual juce::Point<int> paramTargetCentre (const juce::String& paramId) const = 0;
};

struct SocketSpec
{
    juce::String id;
    juce::String label;
    SocketKind kind { SocketKind::Audio };
    SocketDirection direction { SocketDirection::Input };
};

inline SocketSpec audioIn  (juce::String id, juce::String label) { return { std::move (id), std::move (label), SocketKind::Audio,      SocketDirection::Input  }; }
inline SocketSpec audioOut (juce::String id, juce::String label) { return { std::move (id), std::move (label), SocketKind::Audio,      SocketDirection::Output }; }
inline SocketSpec modIn    (juce::String id, juce::String label) { return { std::move (id), std::move (label), SocketKind::Modulation, SocketDirection::Input  }; }
inline SocketSpec midiIn   (juce::String id, juce::String label) { return { std::move (id), std::move (label), SocketKind::Midi,       SocketDirection::Input  }; }
inline SocketSpec midiOut  (juce::String id, juce::String label) { return { std::move (id), std::move (label), SocketKind::Midi,       SocketDirection::Output }; }
inline SocketSpec modOut   (juce::String id, juce::String label) { return { std::move (id), std::move (label), SocketKind::Modulation, SocketDirection::Output }; }

struct ModuleDescriptor
{
    juce::String typeId;
    juce::String displayName;

    juce::String description;
    ModuleSection section { ModuleSection::Utility };
    int sidebarOrder { 0 };
    std::vector<SocketSpec> sockets;
    std::vector<ParamSpec> params;

    std::vector<const SocketSpec*> inputs() const
    {
        std::vector<const SocketSpec*> v;
        for (auto& s : sockets) if (s.direction == SocketDirection::Input) v.push_back (&s);
        return v;
    }

    std::vector<const SocketSpec*> outputs() const
    {
        std::vector<const SocketSpec*> v;
        for (auto& s : sockets) if (s.direction == SocketDirection::Output) v.push_back (&s);
        return v;
    }

    int numInputs()  const { return (int) inputs().size(); }
    int numOutputs() const { return (int) outputs().size(); }

    int inputIndexOf (const juce::String& socketId) const
    {
        auto v = inputs();
        for (int i = 0; i < (int) v.size(); ++i) if (v[(size_t) i]->id == socketId) return i;
        return -1;
    }

    int outputIndexOf (const juce::String& socketId) const
    {
        auto v = outputs();
        for (int i = 0; i < (int) v.size(); ++i) if (v[(size_t) i]->id == socketId) return i;
        return -1;
    }

    const ParamSpec* findParam (const juce::String& id) const
    {
        for (auto& p : params) if (p.id == id) return &p;
        return nullptr;
    }
};

template <typename In, typename Out>
struct Memo
{
    In  in  { std::numeric_limits<In>::quiet_NaN() };
    Out out {};

    template <typename Fn>
    Out get (In x, Fn&& fn)
    {
        if (! (x == in))
        {
            in = x;
            out = fn (x);
        }
        return out;
    }

    void clear() { in = std::numeric_limits<In>::quiet_NaN(); }
};

inline double midiNoteToHz (int note) { return ::aquanode::tuning::noteToHz ((double) note); }
inline double midiNoteToHz (double note) { return ::aquanode::tuning::noteToHz (note); }

inline juce::String midiNoteName (int note)
{
    static const char* names[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    note = juce::jlimit (0, 127, note);
    return juce::String (names[note % 12]) + juce::String (note / 12 - 1);
}

inline const juce::StringArray& midiNoteNameChoices()
{
    static const juce::StringArray choices = []
    {
        juce::StringArray a;
        for (int n = 0; n < 128; ++n)
            a.add (midiNoteName (n));
        return a;
    }();
    return choices;
}

static constexpr int kMaxVoices = 24;

class ModuleVoiceGate
{
public:
    static constexpr double kRampSeconds = 0.003;

    ModuleVoiceGate() { resetAll(); }

    void resetAll()
    {
        for (int v = 0; v < kMaxVoices; ++v)
            resetVoice (v);
    }

    void resetVoice (int v) { level[v] = 0.0f; on[v] = false; vel[v] = 1.0f; }

    void noteOn (int v)  { on[v] = true; }
    void noteOff (int v) { on[v] = false; }
    void setVelocity (int v, float velocity01) { vel[v] = velocity01; }

    float next (int v, bool envConnected, float envIn, double sampleRate)
    {
        if (envConnected)
            return envIn * vel[v];

        const float step = (float) (1.0 / (kRampSeconds * sampleRate));
        const float target = on[v] ? 1.0f : 0.0f;
        if (level[v] < target)      level[v] = juce::jmin (target, level[v] + step);
        else if (level[v] > target) level[v] = juce::jmax (target, level[v] - step);
        return level[v] * vel[v];
    }

    bool isOn (int v) const { return on[v]; }

private:
    float level[kMaxVoices] {};
    bool on[kMaxVoices] {};
    float vel[kMaxVoices] {};
};

class ModuleGlide
{
public:
    ModuleGlide() { resetAll(); }

    void resetAll()
    {
        for (int v = 0; v < kMaxVoices; ++v)
            current[v] = target[v] = 60.0f;
        liveSemi = 60.0f;
        hasLive = false;
    }

    void resetVoice (int v) { current[v] = target[v]; }

    void noteOn (int v, float semitones, bool mono)
    {
        target[v] = semitones;
        current[v] = (mono && hasLive) ? liveSemi : semitones;
    }

    float next (int v, float glideMs, bool mono, bool sounding, double sampleRate)
    {
        if (! sounding)
            return current[v];

        if (! mono || glideMs < 0.5f)
            current[v] = target[v];
        else
        {
            const float coeff = 1.0f - std::exp ((float) (-1.0 / (glideMs * 0.001 * sampleRate)));
            current[v] += coeff * (target[v] - current[v]);
        }

        if (mono)
        {
            liveSemi = current[v];
            hasLive = true;
        }
        return current[v];
    }

private:
    float current[kMaxVoices] {}, target[kMaxVoices] {};
    float liveSemi { 60.0f };
    bool hasLive { false };
};

class ModuleVoicePool
{
public:
    void noteOn (int v, int limit)
    {
        order[v] = ++counter;
        sounding[v] = true;
        recompute (limit);
    }

    void noteOff (int v, int limit)
    {
        sounding[v] = false;
        recompute (limit);
    }

    void resetVoice (int v)
    {
        sounding[v] = false;
        muted[v] = false;
        gain[v] = 1.0f;
        recompute (lastLimit);
    }

    void resetAll()
    {
        for (int v = 0; v < kMaxVoices; ++v)
            resetVoice (v);
        counter = 0;
    }

    ModuleVoicePool() { resetAll(); }

    bool isMuted (int v) const { return muted[v]; }

    float nextGain (int v, double sampleRate)
    {
        const float target = muted[v] ? 0.0f : 1.0f;
        const float step = (float) (1.0 / (kFadeSeconds * sampleRate));
        if (gain[v] < target)      gain[v] = juce::jmin (target, gain[v] + step);
        else if (gain[v] > target) gain[v] = juce::jmax (target, gain[v] - step);
        return gain[v];
    }

    bool isSilent (int v) const { return muted[v] && gain[v] <= 0.0f; }

private:
    void recompute (int limit)
    {
        limit = juce::jlimit (1, kMaxVoices, limit);
        lastLimit = limit;

        int active = 0;
        for (int v = 0; v < kMaxVoices; ++v)
            if (sounding[v])
                ++active;

        for (int v = 0; v < kMaxVoices; ++v)
            muted[v] = false;

        while (active > limit)
        {
            int oldest = -1;
            juce::uint64 oldestOrder = ~ (juce::uint64) 0;
            for (int v = 0; v < kMaxVoices; ++v)
                if (sounding[v] && ! muted[v] && order[v] < oldestOrder)
                {
                    oldestOrder = order[v];
                    oldest = v;
                }
            if (oldest < 0)
                break;
            muted[oldest] = true;
            --active;
        }
    }

    static constexpr double kFadeSeconds = 0.004;

    juce::uint64 order[kMaxVoices] {};
    juce::uint64 counter { 0 };
    int lastLimit { kMaxVoices };
    bool sounding[kMaxVoices] {};
    bool muted[kMaxVoices] {};
    float gain[kMaxVoices] { };
};

inline const juce::StringArray& seqDivisionChoices()
{
    static const juce::StringArray choices
        { "1/1", "1/2", "1/4", "1/4T", "1/4.", "1/8", "1/8T", "1/8.",
          "1/16", "1/16T", "1/16.", "1/32" };
    return choices;
}

inline double seqDivisionBeats (int choice)
{
    static const double beats[12] = { 4.0, 2.0, 1.0, 2.0 / 3.0, 1.5, 0.5, 1.0 / 3.0, 0.75,
                                      0.25, 1.0 / 6.0, 0.375, 0.125 };
    return beats[juce::jlimit (0, 11, choice)];
}

using StereoFrame = std::array<float, 2>;

enum class VoiceMode
{
    Global,
    PerVoice,
    Flexible
};

class SynthModule
{
public:
    SynthModule() = default;
    virtual ~SynthModule() = default;

    void initialiseFromDescriptor (const ModuleDescriptor& d)
    {
        descriptor = &d;
        numOutputsCached = juce::jmax (1, d.numOutputs());
        const auto n = d.params.size();
        paramValues.reset (n > 0 ? new std::atomic<float>[n] : nullptr);
        for (size_t i = 0; i < n; ++i)
        {
            paramValues[i].store (d.params[i].defaultValue, std::memory_order_relaxed);
            paramIndexById[d.params[i].id.toStdString()] = (int) i;
        }
        voicesParamIndex = paramIndexById.count ("voices") ? paramIndexById["voices"] : -1;
        glideParamIndex  = paramIndexById.count ("glide")  ? paramIndexById["glide"]  : -1;
        paramMod.assign (n, 0.0f);
        paramMin.resize (n);
        paramMax.resize (n);
        for (size_t i = 0; i < n; ++i)
        {
            paramMin[i] = d.params[i].minValue;
            paramMax[i] = d.params[i].maxValue;
        }
        for (auto& f : inputConnectedFlags) f.store (false, std::memory_order_relaxed);
    }

    const ModuleDescriptor& getDescriptor() const { return *descriptor; }

    virtual void prepare (double newSampleRate) { sampleRate = newSampleRate; }
    virtual void reset() {}
    virtual void blockStart() {}
    virtual void setTempo (double bpm) { tempoBpm = bpm; }

    void setHostModValues (const float* values) { hostModValues = values; }

    virtual juce::String titleSuffix() const { return {}; }

    virtual bool midiSourceReplacesInput() const { return false; }

    virtual bool isMidiNoteDriver() const { return false; }

    virtual void midiDriverAdvance (double sr, int& onNote, int& offNote)
    {
        juce::ignoreUnused (sr);
        onNote = -1;
        offNote = -1;
    }

    virtual void midiDriverHeldNoteOn (int note)  { juce::ignoreUnused (note); }
    virtual void midiDriverHeldNoteOff (int note) { juce::ignoreUnused (note); }
    virtual void midiDriverAllHeldOff() {}

    virtual VoiceMode voiceMode() const { return VoiceMode::Global; }

    virtual void processSample (const StereoFrame* inputs, StereoFrame* outputs)
    {
        juce::ignoreUnused (inputs);
        zeroOutputs (outputs);
    }

    virtual void processVoiceSample (int voice, const StereoFrame* inputs, StereoFrame* outputs)
    {
        juce::ignoreUnused (voice, inputs);
        zeroOutputs (outputs);
    }

    virtual void voiceNoteOn (int voice, int note, bool retrigger) { juce::ignoreUnused (voice, note, retrigger); }
    virtual void voiceVelocity (int voice, float velocity01) { juce::ignoreUnused (voice, velocity01); }
    virtual void voiceNoteOff (int voice) { juce::ignoreUnused (voice); }
    virtual void voiceReset (int voice) { juce::ignoreUnused (voice); }

    virtual double voiceTailSeconds() const { return 0.0; }

    virtual void handleMidiEvent (const juce::MidiMessage&) {}

    float param (int index) const
    {
        const float base = paramValues[(size_t) index].load (std::memory_order_relaxed);
        const float mod = paramMod[(size_t) index];
        return mod == 0.0f ? base
                           : juce::jlimit (paramMin[(size_t) index], paramMax[(size_t) index], base + mod);
    }

    int voiceLimit() const
    {
        return voicesParamIndex >= 0 ? (int) param (voicesParamIndex) : kMaxVoices;
    }

    bool isMonoVoice() const { return voiceLimit() == 1; }

    float glideMillis() const { return glideParamIndex >= 0 ? param (glideParamIndex) : 0.0f; }

    void setParamMod (int index, float value) { paramMod[(size_t) index] = value; }
    void addParamMod (int index, float value) { paramMod[(size_t) index] += value; }
    void clearParamMods() { std::fill (paramMod.begin(), paramMod.end(), 0.0f); }

    int paramIndex (const juce::String& id) const
    {
        auto it = paramIndexById.find (id.toStdString());
        return it == paramIndexById.end() ? -1 : it->second;
    }

    virtual void setParameter (const juce::String& id, float value)
    {
        const int i = paramIndex (id);
        if (i >= 0)
            paramValues[(size_t) i].store (value, std::memory_order_relaxed);
    }

    float getParameter (const juce::String& id) const
    {
        const int i = paramIndex (id);
        return i >= 0 ? paramValues[(size_t) i].load (std::memory_order_relaxed) : 0.0f;
    }

    void setParameterAt (int index, float value)
    {
        if (index >= 0 && index < (int) paramMin.size())
            paramValues[(size_t) index].store (juce::jlimit (paramMin[(size_t) index], paramMax[(size_t) index], value),
                                               std::memory_order_relaxed);
    }

    float getParameterBase (int index) const
    {
        return paramValues[(size_t) index].load (std::memory_order_relaxed);
    }

    void setInputConnected (int inputIndex, bool connected)
    {
        if (inputIndex >= 0 && inputIndex < (int) inputConnectedFlags.size())
            inputConnectedFlags[(size_t) inputIndex].store (connected, std::memory_order_relaxed);
    }

    bool isInputConnected (int inputIndex) const
    {
        if (inputIndex >= 0 && inputIndex < (int) inputConnectedFlags.size())
            return inputConnectedFlags[(size_t) inputIndex].load (std::memory_order_relaxed);
        return false;
    }

    virtual bool wantsHostInput() const { return false; }
    virtual void setHostInput (float, float) {}
    virtual bool providesHostOutput() const { return false; }
    virtual void getHostOutput (float& l, float& r) { l = 0.0f; r = 0.0f; }

    virtual bool usesLoadedSample() const { return false; }

    void setLoadedSample (std::shared_ptr<const juce::AudioBuffer<float>> buffer, double sourceRate)
    {
        {
            const juce::SpinLock::ScopedLockType sl (sampleLock);
            loadedSample = std::move (buffer);
            loadedSampleRate = sourceRate;
        }
        sampleChangeCounter.fetch_add (1, std::memory_order_release);
    }

    std::shared_ptr<const juce::AudioBuffer<float>> getLoadedSample (double* sourceRate = nullptr) const
    {
        const juce::SpinLock::ScopedLockType sl (sampleLock);
        if (sourceRate != nullptr)
            *sourceRate = loadedSampleRate;
        return loadedSample;
    }

    int getSampleChangeCounter() const { return sampleChangeCounter.load (std::memory_order_acquire); }

    void loadSampleFromFile (const juce::File& file);

    void loadSampleFromStream (std::unique_ptr<juce::InputStream> stream);

   #if JUCE_ANDROID

    void loadSampleFromURL (const juce::URL& url);
   #endif

    virtual void uiButtonClicked (const juce::String& paramId)
    {
        juce::ignoreUnused (paramId);
    }

    virtual std::unique_ptr<juce::Component> createExtraContentComponent() { return nullptr; }
    virtual int extraContentHeight() const { return 0; }

    virtual juce::String saveCustomState() const { return {}; }
    virtual void loadCustomState (const juce::String& state) { juce::ignoreUnused (state); }

protected:

    void openSampleChooser();

    void zeroOutputs (StereoFrame* outputs) const
    {
        for (int i = 0; i < numOutputsCached; ++i)
            outputs[i] = { 0.0f, 0.0f };
    }

    double sampleRate { 44100.0 };
    double tempoBpm { 120.0 };
    const float* hostModValues { nullptr };

private:
    const ModuleDescriptor* descriptor { nullptr };
    int numOutputsCached { 1 };
    std::unique_ptr<std::atomic<float>[]> paramValues;
    std::vector<float> paramMod, paramMin, paramMax;
    int voicesParamIndex { -1 };
    int glideParamIndex { -1 };
    std::unordered_map<std::string, int> paramIndexById;
    std::array<std::atomic<bool>, 8> inputConnectedFlags;

    mutable juce::SpinLock sampleLock;
    std::shared_ptr<const juce::AudioBuffer<float>> loadedSample;
    double loadedSampleRate { 44100.0 };
    std::atomic<int> sampleChangeCounter { 0 };

    std::unique_ptr<juce::FileChooser> activeChooser;

    JUCE_DECLARE_WEAK_REFERENCEABLE (SynthModule)
    JUCE_DECLARE_NON_COPYABLE (SynthModule)
};

struct RegisteredModule
{
    ModuleDescriptor descriptor;
    std::function<std::unique_ptr<SynthModule>()> create;
};

class ModuleFactory
{
public:
    static ModuleFactory& instance();

    bool registerModule (ModuleDescriptor descriptor, std::function<std::unique_ptr<SynthModule>()> create)
    {
        registered.push_back ({ std::move (descriptor), std::move (create) });
        return true;
    }

    const std::vector<RegisteredModule>& all() const { return registered; }

    const RegisteredModule* find (const juce::String& typeId) const
    {
        for (auto& r : registered)
            if (r.descriptor.typeId == typeId)
                return &r;
        return nullptr;
    }

    std::unique_ptr<SynthModule> createInstance (const juce::String& typeId) const
    {
        if (auto* r = find (typeId))
        {
            auto m = r->create();
            m->initialiseFromDescriptor (r->descriptor);
            return m;
        }

        juce::Logger::writeToLog ("ModuleFactory::createInstance: no module registered for typeId \"" + typeId + "\"");
        jassertfalse;
        return nullptr;
    }

private:
    ModuleFactory() = default;
    std::vector<RegisteredModule> registered;
};

}

#if defined(_MSC_VER)
  #if defined(_WIN64)

    #define AQUANODE_KEEP_SYMBOL(sym) AQUANODE_KEEP_SYMBOL_NAMED (sym)
    #define AQUANODE_KEEP_SYMBOL_NAMED(sym) __pragma (comment (linker, "/include:" #sym))
  #else
    #define AQUANODE_KEEP_SYMBOL(sym) AQUANODE_KEEP_SYMBOL_NAMED (sym)
    #define AQUANODE_KEEP_SYMBOL_NAMED(sym) __pragma (comment (linker, "/include:_" #sym))
  #endif
  #define AQUANODE_USED_ATTR
#else
  #define AQUANODE_KEEP_SYMBOL(sym)
  #define AQUANODE_USED_ATTR __attribute__ ((used))
#endif

#define AQUANODE_REGISTER_MODULE(ClassName, descriptorFn) \
    extern "C" AQUANODE_USED_ATTR bool ClassName##_aqRegistered = \
        aquanode::ModuleFactory::instance().registerModule ( \
            descriptorFn(), [] { return std::make_unique<ClassName>(); }); \
    AQUANODE_KEEP_SYMBOL (ClassName##_aqRegistered)
