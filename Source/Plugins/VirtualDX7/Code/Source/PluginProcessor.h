#pragma once
// Aquanode Modular - VirtualDX7
#include <JuceHeader.h>

#include <atomic>
#include <thread>
#include <deque>
#include <mutex>
#include <memory>
#include <vector>
#include <array>
#include <string>

#include "FxChain.h"
#include "RomStore.h"
#include "NativeFM.h"
#include "MtsEsp.h"
#include <cstdint>
#include <cstring>
#include <cmath>

class DX7Synth;
struct App_ToSynth;
struct App_ToGui;

namespace vdx7 {

static constexpr int kVcedSize      = 155;
static constexpr int kVmemSize      = 128;
static constexpr int kNumOps        = 6;
static constexpr int kOpVcedStride  = 21;

enum OpParam {
    OP_R1=0, OP_R2, OP_R3, OP_R4,
    OP_L1, OP_L2, OP_L3, OP_L4,
    OP_BP,
    OP_LD,
    OP_RD,
    OP_LC,
    OP_RC,
    OP_RS,
    OP_AMS,
    OP_KVS,
    OP_OL,
    OP_MODE,
    OP_FC,
    OP_FF,
    OP_DET
};

enum GlobalParam {
    G_PR1=126, G_PR2, G_PR3, G_PR4,
    G_PL1, G_PL2, G_PL3, G_PL4,
    G_ALG=134,
    G_FB=135,
    G_OKS=136,
    G_LFS=137,
    G_LFD=138,
    G_LPMD=139,
    G_LAMD=140,
    G_LFKS=141,
    G_LFW=142,
    G_LPMS=143,
    G_TRANSPOSE=144,
    G_NAME=145
};

struct ParamInfo {
    const char* name;
    int vcedOffset;
    int minVal;
    int maxVal;
};

class Voice {
public:
    Voice() { initDefault(); }

    uint8_t*       vced()       { return data_.data(); }
    const uint8_t* vced() const { return data_.data(); }

    uint8_t get (int vcedOffset) const { return data_[(size_t) vcedOffset]; }
    void    set (int vcedOffset, int value);

    uint8_t getOp (int op, int opParam) const { return data_[(size_t)(op*kOpVcedStride + opParam)]; }
    void    setOp (int op, int opParam, int v){ set (op*kOpVcedStride + opParam, v); }

    std::string name() const;
    void setName (const std::string& n);

    int algorithm() const { return data_[G_ALG]; }

    void pack   (uint8_t* dst) const;
    void unpack (const uint8_t* src);

    void initDefault();

    std::vector<uint8_t> toSingleVoiceSysex (uint8_t channel = 0) const;

    static const std::vector<ParamInfo>& paramTable();
    static int clampToRange (int vcedOffset, int value);

private:
    std::array<uint8_t, kVcedSize> data_{};
};

class Bank {
public:
    Bank() { data_.fill (0); }
    explicit Bank (const uint8_t* packed4096) { load (packed4096); }

    void load (const uint8_t* packed4096) { std::memcpy (data_.data(), packed4096, 4096); }
    const uint8_t* packed() const { return data_.data(); }
    uint8_t*       packed()       { return data_.data(); }

    Voice voice (int idx) const {
        Voice v; v.unpack (data_.data() + (size_t) idx*kVmemSize); return v;
    }
    void setVoice (int idx, const Voice& v) {
        v.pack (data_.data() + (size_t) idx*kVmemSize);
    }
    std::string voiceName (int idx) const;

    std::vector<uint8_t> toBankSysex (uint8_t channel = 0) const;

private:
    std::array<uint8_t, 4096> data_{};
};

Bank        factoryBank (const RomStore& roms, int bank);
const char* factoryBankName (const RomStore& roms, int bank);
bool        usingStarterBank (const RomStore& roms);
static constexpr int kNumFactoryBanks = 8;

static constexpr int kStarterBankIndex = kNumFactoryBanks;

static constexpr int kNumAquanodeBanks = 12;
static constexpr int kFirstAquanodeBank = kStarterBankIndex + 1;
static constexpr int kLastBankIndex = kFirstAquanodeBank + kNumAquanodeBanks - 1;

const Bank& starterBank();

bool findBankInSysex (const uint8_t* data, size_t len, Bank& out);

struct FunctionSettings
{
    int  masterTune = 0;
    bool mono       = false;
    int  portaMode  = 0;
    int  portaTime  = 0;
    bool gliss      = false;
    int  pbRange    = 2;
    int  pbStep     = 0;

    struct Controller { int range = 99; int assign = 0; };
    Controller modWheel { 99, 1 }, foot, breath, aftertouch;

    bool memoryProtect = false;
};

namespace fnid
{
    inline constexpr const char* masterVolume = "fnMasterVolume";
    inline constexpr const char* masterTune   = "fnMasterTune";
    inline constexpr const char* polyMono     = "fnPolyMono";
    inline constexpr const char* portaMode    = "fnPortaMode";
    inline constexpr const char* portaTime    = "fnPortaTime";
    inline constexpr const char* pbRange      = "fnPbRange";
    inline constexpr const char* pbStep       = "fnPbStep";
    inline constexpr const char* portaGliss   = "fnPortaGliss";
    inline constexpr const char* midiChannel  = "fnMidiChannel";
    inline constexpr const char* memProtect   = "fnMemProtect";
    inline constexpr const char* dcBlock      = "fnDcBlock";

    inline constexpr const char* controllers[4]      = { "fnMw", "fnFc", "fnBc", "fnAt" };
    inline constexpr const char* controllerNames[4]  = { "Mod Wheel", "Foot Controller",
                                                         "Breath Controller", "Aftertouch" };
    inline juce::String range  (int c) { return juce::String (controllers[c]) + "Range"; }
    inline juce::String pitch  (int c) { return juce::String (controllers[c]) + "Pitch"; }
    inline juce::String amp    (int c) { return juce::String (controllers[c]) + "Amp"; }
    inline juce::String egBias (int c) { return juce::String (controllers[c]) + "EgBias"; }
}

static constexpr float kMasterTuneCentsPerStep = 1200.0f / 4096.0f;

static constexpr float kMasterVolumeMinDb = -12.0f;
static constexpr float kMasterVolumeMaxDb =  12.0f;
inline float masterVolumeGain (float db)
{
    return std::pow (10.0f, juce::jlimit (kMasterVolumeMinDb, kMasterVolumeMaxDb, db) * 0.05f);
}

class DX7Engine {
public:
    enum class Backend { Native, Emulator };

    explicit DX7Engine (RomStore& roms);
    ~DX7Engine();

    void prepare (double sampleRate);

    bool isReady() const
    {
        return backend() == Backend::Native
                 || ready_.load (std::memory_order_acquire);
    }

    Backend backend() const
    {
        return emulatorWanted_.load (std::memory_order_acquire) ? Backend::Emulator
                                                                : Backend::Native;
    }

    bool isBooting() const
    {
        return backend() == Backend::Emulator
                 && ! ready_.load (std::memory_order_acquire);
    }

    void romsChanged();

    void setNativeVoice (const uint8_t vced[155]);

    vdx7native::Tuning& tuning() { return native_.tuning(); }
    const vdx7native::Tuning& tuning() const { return native_.tuning(); }
    bool microtuningAvailable() const { return backend() == Backend::Native; }

    bool mtsEspActive() const { return mts_.hasMaster(); }
    bool mtsEspCompiledIn() const { return vdx7::MtsEspClient::isCompiledIn(); }
    std::string mtsScaleName() const { return mts_.scaleName(); }

    void pushMidi   (const uint8_t* bytes, int len);
    void renderMono (float* out, int n);

    void loadVoice         (const uint8_t packed128[128]);
    void loadBankAndSelect (const uint8_t packed4096[4096], int prog);
    void pressButton       (int ctrlId);
    void setInternalProtect(bool on);
    void sendParamChange   (int vcedOffset, int value);

    void setFunctions   (const FunctionSettings& f);
    void setDcBlockHz   (float hz) { native_.setDcBlockHz (hz); }

    void setMpe (bool on) { mpe_ = on; native_.setMpe (on); }
    bool mpe() const { return mpe_; }

    void getLcd (char line1[17], char line2[17]) const;
    int  led1() const { return led1_.load (std::memory_order_relaxed); }
    int  led2() const { return led2_.load (std::memory_order_relaxed); }
    double sampleRate() const { return sampleRate_; }

private:
    enum class Cmd : uint8_t { LoadVoice, LoadBank, Button, Protect, ParamChange };
    struct Command {
        Cmd type;
        int  ival  = 0;
        int  ival2 = 0;
        bool bval  = false;
        std::unique_ptr<uint8_t[]> blob;
    };
    void pushCommand  (std::unique_ptr<Command> c);
    void drainCommands();
    void applyCommand (Command& c);

    struct SchedBtn { int chunksLeft; int ctrlId; bool down; };
    std::deque<SchedBtn> sched_;
    void scheduleSelect (int prog);
    void schedulePress  (int ctrlId);
    void pumpSchedule();

    void sendFunctionsToEmulator (bool all);
    FunctionSettings fnWanted_;
    FunctionSettings fnSent_;

    void bootThreadFn (double fs);
    void primeEmulator();
    void updateDisplaySnapshot();
    void updateNativeDisplay();

    RomStore&                roms_;

    vdx7::MtsEspClient       mts_;
    vdx7native::NativeEngine native_;
    bool mpe_ { false };
    std::atomic<bool> emulatorWanted_ { false };
    uint8_t nativeVced_[155] {};

    App_ToSynth* toSynth_ = nullptr;
    App_ToGui*   toGui_   = nullptr;
    DX7Synth*    synth_   = nullptr;

    std::atomic<bool> ready_{false};
    bool   emuLive_ = false;
    double emuRate_ = 0.0;
    std::atomic<bool> bootStarted_{false};
    std::thread bootThread_;
    double sampleRate_ = 48000.0;

    static constexpr int kChunk = 128;
    float chunkBuf_[kChunk];
    int   chunkPos_ = kChunk;

    static constexpr int kCmdCap = 64;
    std::unique_ptr<Command> ring_[kCmdCap];
    std::atomic<int> head_{0}, tail_{0};
    std::mutex ringMutex_;

    mutable std::mutex lcdMutex_;
    char lcd1_[17]{}; char lcd2_[17]{};
    std::atomic<int> led1_{-1}, led2_{-1};
};

}

class VDX7AudioProcessor : public juce::AudioProcessor,
                           public juce::ChangeBroadcaster,
                           public aquanode::MpeReceiver
{public:
    void enableMpe (bool on) override { engine_.setMpe (on); }
    VDX7AudioProcessor();
    ~VDX7AudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "VirtualDX7"; }
    bool acceptsMidi()  const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }

    double getTailLengthSeconds() const override { return 8.0; }

    int  getNumPrograms() override { return 1; }
    int  getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::String paramId (int vcedOffset) { return "p" + juce::String (vcedOffset); }
    juce::RangedAudioParameter* paramForOffset (int vcedOffset) const;

    vdx7::Voice getVoiceCopy() const {
        vdx7::Voice v = currentVoice_;
        for (const auto& ap : autoParams_)
            v.set (ap.offset, (int) std::lround (ap.raw->load (std::memory_order_relaxed)));
        return v;
    }
    void setParam       (int vcedOffset, int value);
    void setVoice       (const vdx7::Voice& v, bool sendNow = true);
    void selectFactory  (int bank, int prog);

    bool importSysexBank (const void* data, size_t len,
                          const juce::String& displayName = {});
    std::vector<uint8_t> exportVoiceSysex() const;
    std::vector<uint8_t> exportBankSysex()  const;

    bool       hasUserBank() const { return hasUserBank_; }
    bool       userActive()  const { return userActive_; }
    vdx7::Bank userBank()    const { return userBank_; }
    juce::String userBankName() const { return userBankName_; }
    void       selectUserProgram (int prog);
    int        currentBank() const { return bank_; }
    int        currentProg() const { return prog_; }

    juce::MidiKeyboardState keyboardState;

    juce::MidiKeyboardState soundingNotes;

    bool engineReady() const { return engine_.isReady(); }

    bool loadFirmwareRom (const void* data, size_t size,
                          const juce::String& source, juce::String& errorOut);
    bool loadFactoryVoices (const void* data, size_t size,
                            const juce::String& source, juce::String& errorOut);
    void forgetRoms();
    void unloadFirmware();
    void unloadFactoryVoices();

    bool usingEmulator() const
        { return engine_.backend() == vdx7::DX7Engine::Backend::Emulator; }
    bool engineBooting() const { return engine_.isBooting(); }
    juce::String engineDescription() const;
    void getLcd (char l1[17], char l2[17]) const { engine_.getLcd (l1, l2); }
    int  led1() const { return engine_.led1(); }
    int  led2() const { return engine_.led2(); }

    const vdx7::RomStore& roms() const { return roms_; }

private:
    void sendCurrentVoice();
    void buildAutoParams();
    void pushVoiceToApvts (const vdx7::Voice& v);
    void loadVoiceIntoModel (const vdx7::Voice& v, bool broadcast = true);
    void restoreFxState (const juce::ValueTree& vt);
    void restoreFnState (const juce::ValueTree& vt);
    static void addFunctionParameters (juce::AudioProcessorValueTreeState::ParameterLayout&);
    void bindFunctionParameters();
    vdx7::FunctionSettings readFunctionParameters() const;
    void filterMidiChannel (juce::MidiBuffer& midi);
    void afterRomChange();

    juce::String romPath_, voicesPath_;

    vdx7::RomStore roms_;
    vdx7::DX7Engine engine_;
    vdx7::Voice     currentVoice_;
    vdx7::Bank      userBank_;
    bool            hasUserBank_ = false;
    bool            userActive_  = false;
    juce::String    userBankName_;
    int bank_ = 0, prog_ = 0;

    struct AutoParam { int offset; juce::RangedAudioParameter* param; std::atomic<float>* raw; };
    std::vector<AutoParam> autoParams_;
    std::vector<uint8_t>   lastSent_;
    std::atomic<bool>      baselineReload_ { true };

    std::array<uint8_t, vdx7::kVcedSize> loadedBytes_ {};

    std::vector<float> mono_;
    std::vector<float> scratchR_;

    vdx7fx::FxChain fx_;

    struct FnRaw
    {
        std::atomic<float>* masterVolume = nullptr;
        std::atomic<float>* masterTune = nullptr;
        std::atomic<float>* polyMono   = nullptr;
        std::atomic<float>* portaMode  = nullptr;
        std::atomic<float>* portaTime  = nullptr;
        std::atomic<float>* pbRange    = nullptr;
        std::atomic<float>* pbStep     = nullptr;
        std::atomic<float>* gliss      = nullptr;
        std::atomic<float>* midiCh     = nullptr;
        std::atomic<float>* protect    = nullptr;
        std::atomic<float>* dcBlock    = nullptr;
        std::atomic<float>* range[4]  {};
        std::atomic<float>* pitch[4]  {};
        std::atomic<float>* amp[4]    {};
        std::atomic<float>* egBias[4] {};
    } fnRaw_;
    juce::MidiBuffer channelScratch_;

    juce::SmoothedValue<float> masterGain_ { 1.0f };
    void applyMasterVolume (juce::AudioBuffer<float>& buffer, int numSamples);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VDX7AudioProcessor)
};
