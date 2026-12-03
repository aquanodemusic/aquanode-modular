#pragma once
// Aquanode Modular - Aquatique

#include <JuceHeader.h>
#include "aquatique/Engine.h"
#include "aquatique/PresetImport.h"
#include "aquatique/PresetExport.h"
#include "aquatique/Factory.h"
#include "aquatique/GeneratorLevel.h"

class AquatiqueProcessor : public juce::AudioProcessor,
                            public aquanode::MpeReceiver,
                            private juce::Timer
{
public:
    void enableMpe (bool on) override { mpeOn = on; }
    void setSlideWavetableDepth (float eachWay) override { engine.slideDepth = eachWay; }
    bool mpeOn { false };
    AquatiqueProcessor();
    ~AquatiqueProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Aquatique"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return extra.name; }
    void changeProgramName (int, const juce::String& n) override { extra.name = n.toStdString(); }

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

    aquatique::Patch currentPatch() const;

    void applyPatch (const aquatique::Patch& p);

    void extraChanged() { extraSerial.fetch_add (1); }
    aquatique::Patch extra;

    bool loadPresetFile (const juce::File& f, juce::String& error);
    bool loadPresetData (const juce::MemoryBlock& data, const juce::String& name, juce::String& error);
    juce::MemoryBlock presetData();
    bool savePresetFile (const juce::File& f);
    void presetSaved (const juce::File& f, const juce::String& name);
    juce::File getLastPresetFile() const { return lastPresetFile; }
    void initPatch();

    bool importNmsvData (const juce::MemoryBlock& data, const juce::String& name, const juce::File& from, juce::String& error);
    bool exportNmsvData (juce::MemoryBlock& out, juce::String& error, const juce::String& name = {});
    bool hasExportTemplate() const;
    bool setExportTemplate (const juce::MemoryBlock& nmsv, juce::String& error);

    struct BundleSound { juce::String name, folder; juce::MemoryBlock data; };
    int importBundle (const juce::MemoryBlock& zip, const juce::String& name, juce::String& error);
    bool loadBundleSound (int index, juce::String& error);
    int getNumBundleSounds() const { return (int) bundle.size(); }
    const BundleSound& getBundleSound (int i) const { return bundle[(size_t) i]; }
    int getBundleIndex() const { return bundleIndex; }
    juce::String getBundleName() const { return bundleName; }
    void clearBundle();
    static bool isBundleZip (const juce::MemoryBlock& zip);

    static int getNumFactoryPatches() { return (int) aquatique::factoryPatches().size(); }
    void loadFactoryPatch (int index);
    int getFactoryIndex() const { return factoryIndex; }

    int setWavetableFolder (const juce::File& dir, int onlySlot = -1);
    juce::File getWavetableFolder() const { return tableFolder; }
    int getNumFileTables() const;

    int importWavetableZip (juce::InputStream& zip, juce::String& error);
    static juce::File ownTablesFolder();

    int loadOscTable (int osc, const juce::MemoryBlock& wav, const juce::String& fileName, juce::String& error);

    enum TableKind { tkStandIn = 0, tkFile, tkGenerated, tkUser };
    int slotKind (int slot) const { return slot >= 0 && slot < 87 ? rawKind[(size_t) slot] : 0; }
    juce::String slotUserName (int slot) const { return slot >= 0 && slot < 87 ? rawName[(size_t) slot] : juce::String(); }
    bool slotFromFile (int slot) const { return slotKind (slot) == tkFile; }
    std::shared_ptr<const aquatique::Wavetable> tableFor (int slot);
    std::shared_ptr<const aquatique::Wavetable> builtTable (int slot);

    void generateTable (int slot, int recipe, float a, float b, float c, int seed, int frames);
    void restoreTable (int slot);
    bool exportTable (int slot, const juce::File& wavFile);
    static juce::StringArray tableNames();

    juce::uint32 themeMetal { 0xffb8bdc8 }, themeGlow { 0xff3fe0f5 };

    int genType { aquatique::generator::tAnything }, genGenre { aquatique::generator::gAny };
    juce::String generatePatch (int type, int genre);

    std::atomic<float> outLevel { 0.0f };
    std::atomic<int> activeVoices { 0 };
    std::atomic<float> modView[8] {};
    std::atomic<float> posView[3] {};

    static juce::String knobId (int k) { return "k" + juce::String (k); }
    float knob (int k) const { return knobRaw[(size_t) k]->load(); }
    void setKnob (int k, float v);
    int choice (const juce::String& id) const { return (int) apvts.getRawParameterValue (id)->load(); }
    void setChoice (const juce::String& id, int v);

    static const char* knobName (int k);
    static juce::StringArray choiceList (const juce::String& paramId);
    static int choiceDefault (const juce::String& paramId);

    enum Split { splitFull = 0, splitVoices, splitEffects };
    int split { splitFull };
    static constexpr int kSplitBlock = 64;
    std::array<std::array<float, kSplitBlock>, 2> splitBypass {};
    std::array<float, 8> splitFxMod {};
    double tempoOverride { 0.0 };

private:
    void timerCallback() override;
    void readParams (aquatique::Patch& p) const;
    void writeParams (const aquatique::Patch& p);
    void loadDefaultFolder();
    juce::ValueTree patchToTree (const aquatique::Patch& p) const;
    static void treeToPatch (const juce::ValueTree& t, aquatique::Patch& p);
    void decodeTables (const juce::String& s);

    using Files = std::vector<std::pair<juce::String, juce::MemoryBlock>>;
    using FileSource = std::function<bool (const juce::String& path, juce::MemoryBlock& bytes)>;
    juce::ValueTree tablesToTree (Files& files);
    void treeToTables (const juce::ValueTree& t, const FileSource& files);
    void releaseOwnTables();
    int rescanTables (const std::array<bool, 87>& which);
    int scanFolder (const juce::File& dir, std::array<std::vector<float>, 87>& fresh, std::array<juce::File, 87>& from,
                    std::array<bool, 87>& got, const std::array<bool, 87>& want) const;
    juce::MemoryBlock writeContainer (bool forPreset);
    bool readContainer (const juce::MemoryBlock& data, bool fromPreset, juce::String& error);
    bool restoreTree (const juce::ValueTree& root, bool fromPreset, const FileSource& files, juce::String& error);
    static juce::File exportTemplateFile();

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    aquatique::Engine engine;
    aquatique::Patch audioPatch;
    juce::SpinLock patchLock;
    aquatique::Patch pendingPatch; bool pendingValid { false };
    std::atomic<int> extraSerial { 0 }; int sentSerial { -1 };

    std::array<std::vector<float>, 87> rawFrames;
    std::array<int, 87> rawKind {};

    std::array<std::atomic<float>*, aquatique::kNumKnobs> knobRaw {};
    enum ChoiceIdx { cWt = 0, cMode = 3, cOscOn = 6, cModOscOn = 9, cRmT, cPmT, cPosT, cFmT, cNoiseOn, cNoiseType, cFbOn, cFbPos,
                     cF1On, cF1Type, cF2On, cF2Type, cI1On, cI1Type, cI1Pos, cI2On, cI2Type, cI2Pos, cFx1On, cFx1Type, cFx2On, cFx2Type,
                     cAmpOn, cEqOn, cBypassOn, cBypassSrc, cBypassTgt, cVoices, cUnison, cUniPitchOn, cUniWtOn, cUniPanOn,
                     cVoiceMode, cTrigger, cVibMono, cModType, cNumChoices = cModType + 4 };
    std::array<std::atomic<float>*, cNumChoices> choiceRaw {};
    int rc (int i) const { return (int) choiceRaw[(size_t) i]->load(); }
    std::array<float, 87> rawDiv {};
    struct Recipe { int type { -1 }; float a { 0 }, b { 0 }, c { 0 }; int seed { 0 }, frames { 0 }; };
    std::array<Recipe, 87> rawRecipe {};
    std::array<juce::String, 87> rawName;
    std::array<juce::MemoryBlock, 87> rawFile;
    std::array<juce::File, 87> rawPath;
    juce::MemoryBlock importTemplate;
    bool soundFromImport { false };
    std::vector<BundleSound> bundle;
    juce::MemoryBlock bundleZip;
    juce::String bundleName;
    int bundleIndex { -1 };
    bool readBundleZip (const juce::MemoryBlock& zip, std::vector<BundleSound>& out) const;
    std::mutex buildMutex;
    std::array<std::atomic<bool>, 87> buildQueued {};
    int factoryIndex { -1 };
    std::array<std::shared_ptr<const aquatique::Wavetable>, 87> built;
    std::array<std::shared_ptr<const aquatique::Wavetable>, 3> pendingTable;

    juce::AbstractFifo retireFifo { 16 };
    std::array<std::shared_ptr<const aquatique::Wavetable>, 16> retired;
    bool swapTable (int osc, std::shared_ptr<const aquatique::Wavetable> t);
    void freeRetired();
    std::array<int, 3> pendingSlot { { -1, -1, -1 } }, liveSlot { { -1, -1, -1 } };
    juce::SpinLock tableLock;
    juce::File tableFolder, lastPresetFile;
    juce::ThreadPool builder { 1 };

    double sr { 44100.0 };
    std::vector<float> tmpL, tmpR, tmpBL, tmpBR;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AquatiqueProcessor)
};
