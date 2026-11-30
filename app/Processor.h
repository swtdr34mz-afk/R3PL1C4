#pragma once
// R3PL1C4 · the plugin: plays the target, listens to your synth on the input, scores the attempt.
//
// Audio thread: target playback, input monitoring, waiting for your note, recording it, MIDI out (AUTO-PLAY).
// Worker thread: the analysis of a finished recording (never on the audio thread).
// Message thread: choosing targets, rendering them, progress, the 0MN1 link.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <map>
#include <memory>

#include "Analysis.h"
#include "Challenges.h"
#include "Score.h"

namespace r3
{
    class LinkServer;

    enum class Source { challenge, endless, sample };
    enum class Phase { idle, playingTarget, armed, capturing, analysing, resting };

    // What the user is working on.
    struct Selection
    {
        Source source = Source::challenge;
        int index = 0;                 // challenge index (Source::challenge)
        int level = 1;                 // level for endless / sample scoring
        uint32_t seed = 1;             // endless
        juce::String samplePath;       // sample
    };

    // The current target, ready for the audio thread.
    struct Target
    {
        Challenge challenge;           // name, blurb, hint, level, patch (for samples: name and level only)
        std::vector<float> audio;      // mono, at the current sample rate
        Features features;
        double sampleRate = 48000.0;
        int note = 48;                 // the key to play
        double hold = 1.6;             // s to hold it
        int lengthSamples = 0;
    };

    // One scored attempt for the editor.
    struct Shown
    {
        Result result;
        Features attempt;
        int seq = 0;
        double best = 0.0;
        int bestStars = 0;
        bool newBest = false;
    };

    class Processor : public juce::AudioProcessor,
                      private juce::Thread,
                      private juce::AsyncUpdater,
                      private juce::Timer,
                      private juce::AudioProcessorValueTreeState::Listener
    {
    public:
        Processor();
        ~Processor() override;

        // ---- AudioProcessor
        void prepareToPlay (double sampleRate, int samplesPerBlock) override;
        void releaseResources() override {}
        bool isBusesLayoutSupported (const BusesLayout&) const override;
        void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
        using juce::AudioProcessor::processBlock;

        juce::AudioProcessorEditor* createEditor() override;
        bool hasEditor() const override { return true; }

        const juce::String getName() const override { return "R3PL1C4"; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return true; }
        bool isMidiEffect() const override { return false; }
        double getTailLengthSeconds() const override { return 0.0; }

        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return "Default"; }
        void changeProgramName (int, const juce::String&) override {}

        void getStateInformation (juce::MemoryBlock&) override;
        void setStateInformation (const void*, int) override;

        // ---- parameters
        juce::AudioProcessorValueTreeState params;
        bool autoPlay() const;
        bool looping() const;

        // ---- what to train (message thread)
        const Selection& selection() const { return sel; }
        void selectChallenge (int index);
        void selectEndless (int level, bool fresh);
        void setSampleLevel (int level);
        bool loadSample (const juce::File&, juce::String& error);
        void step (int delta);                       // previous / next challenge
        std::shared_ptr<const Target> target() const;

        // ---- actions (message thread)
        void listen();                               // play the target
        void tryNow();                               // AUTO-PLAY: play the synth via MIDI and record
        void stop();
        void revealHint();
        bool hintShown() const;

        // ---- state for the editor
        Phase phase() const { return (Phase) phaseNow.load(); }
        float inputLevel() const { return inLevel.load(); }       // peak, linear, decays
        float holdProgress() const;                               // 0..1 while recording your note, -1 otherwise
        float playProgress() const;                               // 0..1 while the target plays, -1 otherwise
        Shown shown() const;
        int shownSeq() const { return seqNow.load(); }
        void clearShown();
        juce::String statusText() const;
        bool isStandalone() const { return wrapperType == wrapperType_Standalone; }

        // ---- progress (saved for all projects)
        double bestFor (const juce::String& id) const;
        int starsFor (const juce::String& id) const;
        int totalStars (int level) const;
        juce::PropertiesFile& settings();

        // ---- 0MN1 link
        LinkServer& link() { return *linkServer; }
        juce::String linkJson() const;

        std::function<void()> onTargetChanged;       // message thread
        std::function<void()> onResult;              // message thread

       #if R3PL1C4_SELFTEST
        void selfTestDeliver() { handleUpdateNowIfNeeded(); }
       #endif

        // UI scale kept with the project (0: not set)
        double projectUiScale = 0.0;

    private:
        static juce::AudioProcessorValueTreeState::ParameterLayout layout();
        void run() override;                          // analysis worker
        void handleAsyncUpdate() override;            // a result is ready
        void timerCallback() override;                // keeps the 0MN1 link's state fresh
        void parameterChanged (const juce::String&, float) override;
        void rebuildTarget();                         // message thread
        void storeProgress (const Target&, const Result&);
        void startCapture (int samples, bool fromPreroll);

        Selection sel;
        std::shared_ptr<const Target> current;        // message thread owns; audio reads `live`
        std::shared_ptr<const Target> live;           // guarded by targetLock
        juce::SpinLock targetLock;

        double sr = 48000.0;
        int blockSize = 512;

        // audio-thread state
        std::atomic<int> phaseNow { (int) Phase::idle };
        std::atomic<bool> wantListen { false }, wantTry { false }, wantStop { false };
        int playPos = 0;
        std::vector<float> capture;                   // preallocated, mono
        int capPos = 0, capLen = 0;
        std::vector<float> preroll;
        int preWrite = 0;
        int quietSamples = 0;
        int restSamples = 0;
        int midiOffIn = -1;                           // samples until the AUTO-PLAY note-off
        int midiNoteOn = -1;
        bool captureWasAuto = false;
        std::atomic<float> inLevel { 0.0f };
        std::atomic<int> holdNum { 0 }, holdDen { 1 }, playNum { 0 }, playDen { 1 };
        int loopWait = -1;

        // worker
        juce::WaitableEvent workReady;
        std::vector<float> workBuffer;
        std::shared_ptr<const Target> workTarget;
        bool workAuto = false;
        std::atomic<bool> workPending { false }, analysisDone { false };
        juce::CriticalSection workLock;             // the capture buffer while the worker copies it
        std::vector<float> scratch;
        juce::CriticalSection shownLock;
        Shown last;
        std::atomic<int> seqNow { 0 };
        std::shared_ptr<const Target> lastTarget;

        bool hintUsed = false;
        std::unique_ptr<juce::PropertiesFile> props;
        std::unique_ptr<LinkServer> linkServer;
        juce::AudioFormatManager formats;
        std::map<juce::String, double> sessionBest;   // endless and sample targets: this session only
        std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
    };

    juce::String phaseName (Phase);
}
