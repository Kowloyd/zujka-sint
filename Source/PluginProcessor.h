#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <climits>
#include "Params.h"
#include "dsp/Voice.h"
#include "dsp/Fx.h"

class ZujkaProcessor : public juce::AudioProcessor,
                       private juce::Timer,
                       private juce::AudioProcessorParameter::Listener
{
public:
    static constexpr int maxPolyVoices = 4;

    ZujkaProcessor();
    ~ZujkaProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "ZUJKA SINT"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return true; }    // arpeggiator / sequencer / autopilot notes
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
    static bool isLearnable (const juce::String& paramID);
    void startMidiLearn (const juce::String& paramID);
    void cancelMidiLearn()                       { learnTarget.store (-1); }
    void clearMidiMapping (const juce::String& paramID);
    void clearAllMidiMappings();
    int  getMidiCCFor (const juce::String& paramID) const;     // -1 if none
    juce::String getLearningParamID() const;

    // ---- user presets (files) ------------------------------------------------------
    static juce::File getUserPresetFolder();
    juce::Array<juce::File> getUserPresets() const;
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::File&);
    juce::String getPresetName() const;          // factory / user / "RANDOM"
    std::atomic<bool> presetModified { false };

    // ---- GUI feedback ----------------------------------------------------------
    std::atomic<float> displayScan { 0.0f };     // dial position the engine really uses
    std::atomic<bool>  displayDialMoving { false };   // dial driven by SCAN SEQ or AUTOPILOT
    std::array<std::atomic<float>, 8> displaySlot {};
    std::atomic<int>   displaySeqStep { -1 };
    std::atomic<float> displayTrip { 0.0f };
    std::atomic<float> displayOut { 0.0f };
    std::atomic<float> uiScale { 0.0f };         // 0 = never set (editor fits the screen)
    std::atomic<int>   displayStep { -1 };       // current 16-step position
    std::atomic<int>   displayArpNote { -1 };
    std::atomic<float> displayBpm { 120.0f };    // tempo actually used by the clocks
    std::atomic<bool>  displayHostTempo { false };
    std::atomic<int>   randomFlash { 0 };        // GUI blink counter
    std::atomic<int>   midiOutFlash { 0 }, midiInFlash { 0 };
    std::atomic<bool>  displayAutopilot { false };
    std::atomic<bool>  dialHeld { false };       // the user holds the big dial with the mouse

    void randomiseSequence();
    void randomStep();                 // RANDOM: one new configuration (kept until the next press)
    void randomisePattern();
    void clearPattern();
    void processMessageThreadTasks() { timerCallback(); }   // for the offline test tool

private:
    struct GenNote { int note = -1; int samplesLeft = 0; };

    // MIDI
    void handleMidi (const juce::MidiMessage&);
    void noteOn (int note, float vel);
    void noteOff (int note);
    void allNotesOff (bool hard);
    void applyCC (int cc, int value);

    // generated notes (arp / 16-step / autopilot): synth + MIDI OUT
    void genOn (int note, float vel, int offset);
    void genOff (int note, int offset);
    bool isGenerated (int note) const;
    void flushMidiOut (int offset);
    juce::MidiBuffer outMidi;
    int chunkStart = 0, chunkLen = 0;
    std::array<int, 128> outCount {};
    std::array<int, 128> outChan {};
    bool midiOutWasOn = false;
    int lastOutCh = 0;

    // engine
    void renderChunk (float* L, float* R, int n, double ppqAtStart, bool playing, double bpm);
    void updateSequencer (int n, double ppqAtStart, bool playing, double bpm);
    void runAutopilot (int n, double ppqAtStart, bool playing, double bpm);
    void runStepSeq (int n, double ppqAtStart, bool playing, double bpm);
    void runArp (int n, double ppqAtStart, bool playing, double bpm);
    void timerCallback() override;
    void parameterValueChanged (int index, float newValue) override;
    void parameterGestureChanged (int, bool) override {}
    void loadPreset (int index);
    void setParamsFromTree (const juce::ValueTree&, bool includeEverything);

    // 16-step sequencer
    bool stRunning = false;
    bool clockFollowsHost = true;
    double stPos = 0.0;
    long long stLastStep = LLONG_MIN;
    std::array<GenNote, maxPolyVoices> stNotes {};

    // RANDOM (one-shot)
    std::atomic<int> randomPending { 0 };
    juce::Random msgRandom;
    int randomParamIndex = -1;
    std::vector<bool> ignoreForModified;
    std::atomic<bool> loadingPreset { false };
    juce::String presetName { "INIT" };
    juce::CriticalSection presetNameLock;

    int  findVoiceFor (int note);

    // direct pointers to the parameter values: no lookups/allocations on the audio thread
    struct ParamPtrs { std::atomic<float> *level, *pitch, *outGain, *trigger, *autopilot, *randomMode, *stOn, *tempoSync, *tempo,
                       *stRate, *stSteps, *stSwing, *sync, *attack, *decay, *sustain, *release, *bank, *scan, *seqOn, *seqRate,
                       *seqDiv, *seqMode, *seqGlide, *fuzzy, *tripSpeed, *tripFuzzy, *tripCut, *tripRes, *tripMode, *fType,
                       *cutoff, *reso, *fDrive, *tone, *bits, *downs, *crushMix, *clip, *polyMode, *voices, *glide, *bend,
                       *velo, *drift, *midiPitch, *midiCut, *warmth, *width,
                       *apDepth, *apSpeed, *apFeedback, *apEvents,
                       *arpOn, *arpRate, *arpOct, *arpGate, *arpSwing, *arpDir, *arpLen, *arpVel, *arpHold, *arpSync,
                       *midiInCh, *midiOut, *midiOutCh; } P {};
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
    zdsp::SelfOsc selfOsc;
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
    float scanSmooth = 0.0f, seqPos = 0.0f, effectivePos = 0.0f;
    float slotGainSm[8] {};
    int seqStep = 0, seqDir = 1;
    double seqPhase = 0.0;
    long long lastHostStep = -1;
    bool droneOn = false;

    // AUTOPILOT: self-oscillation + organic movement of the big dial
    std::array<GenNote, maxPolyVoices> apNotes {};
    bool apOn = false;
    double apPhase = 0.0;
    long long apLastStep = -1;
    float apCutOct = 0.0f;
    float apT1 = 1.0f, apT2 = 1.0f, apTarget1 = 0.0f, apTarget2 = 0.0f;
    float apL1a = 0.0f, apL1b = 0.0f, apL2a = 0.0f, apL2b = 0.0f;
    float apOffset = 0.0f, apHoldFade = 1.0f, apOnFade = 0.0f, apMotion = 0.0f;

    // ARPEGGIATOR
    struct ArpKey { int note = 0; float vel = 0.0f; uint32_t order = 0; };
    std::array<ArpKey, 32> arpKeys {};
    int arpNumKeys = 0, arpPhysCount = 0;
    bool arpPhysHeld[128] {};
    uint32_t arpOrderCounter = 0;
    std::array<int, 128> arpPattern {};
    std::array<float, 128> arpPatVel {};
    int arpPatLen = 0, arpIndex = 0;
    bool arpPatDirty = true, arpWasOn = false, arpWasPlaying = false, arpHoldWas = false;
    int arpLastDir = -1, arpLastOct = -1;
    double arpPos = 0.0;
    long long arpLastStep = LLONG_MIN;
    std::array<GenNote, 16> arpNotes {};
    void arpKeyOn (int note, float vel);
    void arpKeyOff (int note);
    void arpBuildPattern();
    void arpReleaseAll (int offset);

    juce::SmoothedValue<float> levelSm, outSm;

    // MIDI learn: cc -> parameter index
    std::array<std::atomic<int>, 128> ccMap;
    std::atomic<int> learnTarget { -1 };
    std::array<int, 128> lastCCValue {};

    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ZujkaProcessor)
};
