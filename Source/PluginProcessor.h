#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <climits>
#include "Params.h"
#include "dsp/Voice.h"
#include "dsp/Fx.h"

class ZujkaProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    static constexpr int maxPolyVoices = 4;

    ZujkaProcessor();
    ~ZujkaProcessor() override { stopTimer(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "ZUJKA SINT"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 12.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    // ---- MIDI learn ------------------------------------------------------------
    void startMidiLearn (const juce::String& paramID);
    void cancelMidiLearn()                       { learnTarget.store (-1); }
    void clearMidiMapping (const juce::String& paramID);
    void clearAllMidiMappings();
    int  getMidiCCFor (const juce::String& paramID) const;     // -1 if none
    juce::String getLearningParamID() const;

    // ---- GUI feedback ----------------------------------------------------------
    std::atomic<float> displayScan { 0.0f };
    std::array<std::atomic<float>, 8> displaySlot {};
    std::atomic<int>   displaySeqStep { -1 };
    std::atomic<float> displayTrip { 0.0f };
    std::atomic<float> displayOut { 0.0f };
    std::atomic<float> uiScale { 1.0f };

    void randomiseSequence();

    // RANDOM mode: every 4 bars a random preset or a random set of settings
    void randomStep();
    void randomisePattern();
    void clearPattern();
    std::atomic<int> displayStep { -1 };
    std::atomic<float> displayBpm { 120.0f };   // tempo actually used by the clocks
    std::atomic<bool> displayHostTempo { false };       // current 16-step position for the GUI
    std::atomic<int> randomFlash { 0 };   // GUI blink counter

private:
    struct ApNote { int note = -1; int samplesLeft = 0; };

    // MIDI
    void handleMidi (const juce::MidiMessage&);
    void noteOn (int note, float vel);
    void noteOff (int note);
    void allNotesOff (bool hard);
    void applyCC (int cc, int value);

    // engine
    void renderChunk (float* L, float* R, int n, double ppqAtStart, bool playing, double bpm);
    void updateSequencer (int n, double ppqAtStart, bool playing, double bpm);
    void runAutopilot (int n, double ppqAtStart, bool playing, double bpm);
    void runRandomClock (int n, double ppqAtStart, bool playing, double bpm);
    void runStepSeq (int n, double ppqAtStart, bool playing, double bpm);
    bool stRunning = false;
    bool clockFollowsHost = true;
    double stPos = 0.0;
    long long stLastStep = LLONG_MIN;
    std::array<ApNote, maxPolyVoices> stNotes {};
    void timerCallback() override;
    void loadPreset (int index);
    std::atomic<int> randomPending { 0 };
    double rndPhase = 0.0;
    long long rndLastBar = -1;
    bool rndWasOn = false;
    juce::Random msgRandom;
    int  findVoiceFor (int note);

    // direct pointers to the parameter values: no lookups/allocations on the audio thread
    struct ParamPtrs { std::atomic<float> *level, *pitch, *outGain, *trigger, *autopilot, *randomMode, *stOn, *tempoSync, *tempo, *stRate, *stSteps, *stSwing, *sync, *attack, *release, *bank, *scan, *seqOn, *seqRate, *seqDiv, *seqMode, *seqGlide, *fuzzy, *tripSpeed, *tripFuzzy, *tripCut, *tripRes, *tripMode, *fType, *cutoff, *reso, *fDrive, *tone, *bits, *downs, *crushMix, *clip, *polyMode, *voices, *glide, *bend, *velo, *drift, *midiPitch, *midiCut, *warmth, *width; } P {};
    std::array<std::atomic<float>*, 8> muteP {};
    std::array<std::atomic<float>*, 16> stGateP {}, stVolP {}, stPitchP {}, stDurP {};
    juce::Array<juce::RangedAudioParameter*> paramList;

    std::array<zdsp::Voice, maxPolyVoices> voices;
    zdsp::Voice drone;
    zdsp::VoiceControl vc;
    zdsp::Trip trip;
    zdsp::Crusher crusher;
    zdsp::Warmth warmth;
    zdsp::Width widthFx;
    zdsp::Rng rng;
    zdsp::Wander fuzzW;
    std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
    juce::AudioBuffer<float> work;

    double sr = 48000.0;
    float ctlRate = 1500.0f;
    static constexpr int chunk = 32;

    // voice state
    std::vector<int> noteStack;
    bool keyDown[128] {};
    bool sustain = false;
    float bendNorm = 0.0f, pressure = 0.0f;
    float lastNoteSemis = 0.0f;
    int lastPolyMode = -1;
    uint32_t noteCounter = 0;
    std::array<uint32_t, maxPolyVoices> voiceOrder {};

    // scanner / sequencer
    float scanSmooth = 0.0f, seqPos = 0.0f;
    float slotGainSm[8] {};
    int seqStep = 0, seqDir = 1;
    double seqPhase = 0.0;
    long long lastHostStep = -1;
    bool droneOn = false;

    // AUTOPILOT: self-playing mode (no MIDI needed)
    std::array<ApNote, maxPolyVoices> apNotes {};
    bool apOn = false;
    double apPhase = 0.0;
    long long apLastStep = -1;
    float apScanTarget = 0.0f, apScan = 0.0f, apCutOct = 0.0f;
    zdsp::Wander apWander;
public:
    std::atomic<bool> displayAutopilot { false };
private:

    juce::SmoothedValue<float> levelSm, outSm;

    // MIDI learn: cc -> parameter index
    std::array<std::atomic<int>, 128> ccMap;
    std::atomic<int> learnTarget { -1 };
    std::array<int, 128> lastCCValue {};

    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZujkaProcessor)
};
