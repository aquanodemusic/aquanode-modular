#pragma once
// Aquanode Modular - Aqua Vibrio

#include <JuceHeader.h>
#include <bitset>
#include <map>
#include <set>
#include "AquaVibrioNoteLayers.h"
#include "AquaVibrioMutator.h"

namespace aquavibrio
{

class Engine;
namespace original { class Engine; }

class NoteLayerManager : public juce::ChangeBroadcaster,
                         private juce::Timer
{
public:
    NoteLayerManager (juce::AudioProcessorValueTreeState& state, Engine& engine);
    ~NoteLayerManager() override;

    void setMirror (original::Engine* e);

    using Notes = std::bitset<128>;

    struct Layer
    {
        int number { 1 };
        int uid { 0 };
        Notes notes;
        std::map<int, float> values;
        bool full { false };
    };

    std::vector<Layer> getLayers() const;
    int  numberForNote (int note) const;
    bool isSelected (int note) const;
    Notes getSelection() const;
    bool hasSelection() const;
    bool selectionIsEdited() const;
    int  upcomingNumber() const;
    bool isChangedInSelection (int parameterIndex) const;
    juce::String describeSelection() const;

    void setSelected (int note, bool selected);
    void setSelection (const Notes& notes);
    void selectLayer (int number);
    void finishSelection();
    void cancelSelection();
    void resetToBase (const Notes& notes);
    void resetSelectionToBase();
    void clearAll();

    void loadWholePatch (const std::function<void()>& load, const juce::var& noteLayers);

    void mutate (Mutator::Strength strength);
    void randomAssign (Mutator::Strength strength);
    bool canStepBack() const;
    bool canStepForward() const;
    void stepBack();
    void stepForward();

    std::vector<float> committedBaseValues() const;
    std::vector<Layer> committedLayers() const;

    juce::ValueTree toValueTree() const;
    void restoreFrom (const juce::ValueTree& tree);
    juce::var toJson() const;
    static std::vector<Layer> layersFromJson (const juce::var& json);

    void writeCommittedState (juce::ValueTree& stateCopy) const;

    static const juce::Identifier treeType;

    void service();

    juce::CriticalSection& getLock() { return lock; }

private:
    void timerCallback() override { service(); }

    struct Session
    {
        bool open { false };
        int uid { 0 };
        Notes notes;
        std::vector<float> stash;
        std::vector<float> start;
        std::set<int> sourceKeys;
        bool full { false };
        bool wholePatch { false };
    };

    struct Generation
    {
        std::vector<float> values;
        std::vector<Layer> layers;
    };

    std::vector<float> readLive() const;
    void writeLive (const std::vector<float>& target, bool skipGlobal = false);
    void openSession (const Notes& notes);
    void deriveStart();
    void closeSession (bool restoreBase);
    bool editedLocked() const;
    std::map<int, float> sessionOverrides (const std::vector<float>& live) const;
    static void removeNotes (std::vector<Layer>& list, const Notes& notes);
    static int lowestFreeNumber (const std::vector<Layer>& list);
    std::vector<Layer> layersWithSessionCommitted (const std::vector<float>& live) const;
    void sortLayers();
    void publish();

    void pushGeneration (int context, bool withLayers);
    void restoreGeneration (const Generation& g);
    int historyContext() const { return session.open ? session.uid : 0; }

    juce::AudioProcessorValueTreeState& apvts;
    Engine& engine;
    original::Engine* mirror { nullptr };
    mutable juce::CriticalSection lock;
    std::vector<juce::RangedAudioParameter*> params;
    std::vector<std::atomic<float>*> raws;

    std::vector<Layer> layers;
    Session session;
    int nextUid { 1 };

    std::vector<Generation> history;
    int historyPos { -1 };
    int historyOwner { -1 };

    std::vector<std::unique_ptr<NoteLayerSnapshot>> snapshots;
    juce::uint64 serialCounter { 0 };
    juce::Random rng;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NoteLayerManager)
};

}
