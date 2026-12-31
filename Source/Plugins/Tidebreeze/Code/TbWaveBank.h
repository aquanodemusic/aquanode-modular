#pragma once
// Aquanode Modular - Tidebreeze

#include "TbParams.h"

namespace tb
{
    class WaveBank
    {
    public:
        WaveBank();
        ~WaveBank();

        struct Slot
        {
            enum Kind { Empty, Rolled, Sample, Print };      // (Print: 7.6.1, TbPrints.cpp)
            Kind kind = Empty;
            int archetype = 0; juce::uint32 seed = 0;
            int print = -1;
            SamplePtr sample; SampleSettings settings;
            juce::String name;
            bool used() const { return kind != Empty; }
        };

       #if JUCE_ANDROID
        static constexpr double kMaxSampleSeconds = 30.0;
       #else
        static constexpr double kMaxSampleSeconds = 60.0;
       #endif

        const Slot& slot (int i) const { return slots[(size_t) juce::jlimit (0, kUserWaveSlots - 1, i)]; }
        static bool isUser (int choice) { return choice >= numFactoryWaves() && choice < numWaveChoices(); }
        static int slotOf (int choice) { return choice - numFactoryWaves(); }
        static int choiceOf (int slot) { return numFactoryWaves() + slot; }
        juce::String waveName (int choice) const;
        juce::String groupName (int choice) const;

        int nextSlot();

        int rollWave (int archetype, juce::uint32 seed = 0, int slot = -1);

        int setPrint (const juce::String& name, int slot = -1);        // a fitted wave into a slot; the wave to choose for it, -1: there is none of that name

        int loadFile (const juce::File& file, int slot, juce::String& error);

        int setSample (SamplePtr sample, const SampleSettings& settings, const juce::String& name, int slot);
        void setSampleSettings (int slot, const SampleSettings& settings);
        void clearSlot (int slot);
        void clearAll();

        void copyFrom (const WaveBank& other, const std::function<bool (int slot)>& include = {});

        void requestWave (int choice);

        WavePtr peekWave (int choice) const;

        WavePtr tryWave (int choice) const;

        void ensure (const std::vector<bool>& used);
        bool pending() const { return jobsInFlight.load() > 0; }
        bool waitFor (int timeoutMs);

        std::atomic<bool> changed { false };
        juce::uint32 slotsVersion() const { return version.load(); }

        void writeXml (juce::XmlElement& parent, const std::function<bool (int slot)>& include = {}) const;

        void readXml (const juce::XmlElement* userWaves);

    private:
        struct Job { int choice = 0; Slot::Kind kind = Slot::Empty; int archetype = 0; juce::uint32 seed = 0; int print = -1;
                     SamplePtr sample; SampleSettings settings; int gen = 0; };
        class Thread;

        void runJob (const Job&);
        void slotChanged (int slot, bool keepOldWave);
        void queue (int choice, bool evenIfThere);

        std::array<Slot, kUserWaveSlots> slots;
        int nextUserSlot = 0;
        std::atomic<juce::uint32> version { 1 };

        std::vector<WavePtr> liveWaves;
        mutable juce::SpinLock waveLock;
        std::vector<WavePtr> retired;
        juce::CriticalSection jobLock;
        std::vector<Job> jobs;
        std::vector<bool> queued;
        std::array<int, kUserWaveSlots> userGen {};
        std::atomic<int> jobsInFlight { 0 };
        std::unique_ptr<Thread> thread;

        JUCE_DECLARE_NON_COPYABLE (WaveBank)
    };
}
