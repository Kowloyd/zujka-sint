#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// All parameter IDs of ZUJKA SINT in one place.
namespace ID
{
    // Performance
    inline constexpr const char* level    = "level";
    inline constexpr const char* pitch    = "pitch";
    inline constexpr const char* outGain  = "outGain";
    inline constexpr const char* trigger  = "trigger";
    inline constexpr const char* autopilot = "autopilot";
    inline constexpr const char* randomMode = "random";

    // 16-step sequencer (all IDs start with "st": they survive preset changes)
    inline constexpr const char* stOn    = "stOn";
    inline constexpr const char* tempoSync = "tempoSync";
    inline constexpr const char* tempo     = "tempo";
    inline constexpr const char* stRate  = "stRate";
    inline constexpr const char* stSteps = "stSteps";
    inline constexpr const char* stSwing = "stSwing";
    inline const juce::String stGate  (int i) { return "stGate"  + juce::String (i + 1); }
    inline const juce::String stVol   (int i) { return "stVol"   + juce::String (i + 1); }
    inline const juce::String stPitch (int i) { return "stPitch" + juce::String (i + 1); }
    inline const juce::String stDur   (int i) { return "stDur"   + juce::String (i + 1); }
    inline constexpr const char* sync     = "sync";
    inline constexpr const char* attack   = "attack";
    inline constexpr const char* decay    = "decay";
    inline constexpr const char* sustain  = "sustain";
    inline constexpr const char* release  = "release";

    // AUTOPILOT (self-oscillation + automatic dial movement)
    inline constexpr const char* apDepth    = "apDepth";
    inline constexpr const char* apSpeed    = "apSpeed";
    inline constexpr const char* apFeedback = "apFeedback";
    inline constexpr const char* apEvents   = "apEvents";

    // Arpeggiator
    inline constexpr const char* arpOn    = "arpOn";
    inline constexpr const char* arpRate  = "arpRate";
    inline constexpr const char* arpOct   = "arpOct";
    inline constexpr const char* arpGate  = "arpGate";
    inline constexpr const char* arpSwing = "arpSwing";
    inline constexpr const char* arpDir   = "arpDir";
    inline constexpr const char* arpLen   = "arpLen";
    inline constexpr const char* arpVel   = "arpVel";
    inline constexpr const char* arpHold  = "arpHold";
    inline constexpr const char* arpSync  = "arpSync";

    // MIDI channels / output
    inline constexpr const char* midiInCh  = "midiInCh";
    inline constexpr const char* midiOut   = "midiOut";
    inline constexpr const char* midiOutCh = "midiOutCh";

    // Scanner (big dial) + bank
    inline constexpr const char* bank     = "bank";
    inline constexpr const char* scan     = "scan";
    inline const juce::String mute (int i) { return "mute" + juce::String (i + 1); }

    // Sequencer
    inline constexpr const char* seqOn    = "seqOn";
    inline constexpr const char* seqRate  = "seqRate";
    inline constexpr const char* seqDiv   = "seqDiv";
    inline constexpr const char* seqMode  = "seqMode";
    inline constexpr const char* seqGlide = "seqGlide";
    inline constexpr const char* fuzzy    = "fuzzy";

    // Trip modulation
    inline constexpr const char* tripSpeed = "tripSpeed";
    inline constexpr const char* tripFuzzy = "tripFuzzy";
    inline constexpr const char* tripCut   = "tripCut";
    inline constexpr const char* tripRes   = "tripRes";
    inline constexpr const char* tripMode  = "tripMode";

    // Filter / tone
    inline constexpr const char* fType    = "fType";
    inline constexpr const char* cutoff   = "cutoff";
    inline constexpr const char* reso     = "reso";
    inline constexpr const char* fDrive   = "fDrive";
    inline constexpr const char* tone     = "tone";

    // Crusher
    inline constexpr const char* bits     = "bits";
    inline constexpr const char* downs    = "downs";
    inline constexpr const char* crushMix = "crushMix";
    inline constexpr const char* clip     = "clip";

    // Voice
    inline constexpr const char* polyMode  = "polyMode";
    inline constexpr const char* voices    = "voices";
    inline constexpr const char* glide     = "glide";
    inline constexpr const char* bend      = "bend";
    inline constexpr const char* velo      = "velo";
    inline constexpr const char* drift     = "drift";
    inline constexpr const char* midiPitch = "midiPitch";
    inline constexpr const char* midiCut   = "midiCut";

    // Output colour
    inline constexpr const char* warmth   = "warmth";
    inline constexpr const char* width    = "width";
}

namespace Choices
{
    inline const juce::StringArray sync     { "FREE", "HOST" };
    inline const juce::StringArray seqDiv   { "1/1", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
    inline const juce::StringArray seqMode  { "FWD", "BACK", "PING", "RAND" };
    inline const juce::StringArray tripMode { "PENDULUM", "RANDOM" };
    inline const juce::StringArray fType    { "LP", "HP", "BP", "NOTCH" };
    inline const juce::StringArray polyMode { "MONO", "POLY" };
    inline const juce::StringArray stRate   { "1/4", "1/8", "1/16", "1/32", "1/8T", "1/16T" };
    inline const juce::StringArray stSteps  { "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16" };
    inline const juce::StringArray voices   { "1 VOICE", "2 VOICES", "3 VOICES", "4 VOICES" };
    inline const juce::StringArray arpRate  { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32",
                                              "1/2T", "1/4T", "1/8T", "1/16T", "1/2D", "1/4D", "1/8D", "1/16D" };
    inline const juce::StringArray arpOct   { "1 OCT", "2 OCT", "3 OCT", "4 OCT" };
    inline const juce::StringArray arpDir   { "UP", "DOWN", "UP/DOWN", "RANDOM", "AS PLAYED", "ORDER" };
    inline const juce::StringArray arpLen   { "1 STEP", "2 STEPS", "3 STEPS", "4 STEPS" };
    inline const juce::StringArray midiIn   { "OMNI", "CH 1", "CH 2", "CH 3", "CH 4", "CH 5", "CH 6", "CH 7", "CH 8",
                                              "CH 9", "CH 10", "CH 11", "CH 12", "CH 13", "CH 14", "CH 15", "CH 16" };
    inline const juce::StringArray midiOutCh { "CH 1", "CH 2", "CH 3", "CH 4", "CH 5", "CH 6", "CH 7", "CH 8",
                                               "CH 9", "CH 10", "CH 11", "CH 12", "CH 13", "CH 14", "CH 15", "CH 16" };
}

inline double stRateToStepsPerBeat (int i)
{
    static const double v[] = { 1.0, 2.0, 4.0, 8.0, 3.0, 6.0 };
    return v[juce::jlimit (0, 5, i)];
}

// steps per quarter note for each arpRate entry
inline double arpRateToStepsPerBeat (int i)
{
    static const double v[] = { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0,           // straight
                                0.75, 1.5, 3.0, 6.0,                     // triplets
                                1.0 / 3.0, 2.0 / 3.0, 4.0 / 3.0, 8.0 / 3.0 };   // dotted
    return v[juce::jlimit (0, 13, i)];
}

// steps per quarter note for each seqDiv entry
inline double seqDivToStepsPerBeat (int i)
{
    static const double v[] = { 0.25, 0.5, 1.0, 2.0, 3.0, 4.0, 6.0, 8.0 };
    return v[juce::jlimit (0, 7, i)];
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;

    auto fl = [&] (const char* id, const char* name, NormalisableRange<float> r, float def,
                   const char* unit = "", int decimals = 2)
    {
        l.add (std::make_unique<AudioParameterFloat> (
            ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withLabel (unit)
                .withStringFromValueFunction ([decimals] (float v, int) { return String (v, decimals); })));
    };
    auto ch = [&] (const String& id, const char* name, const StringArray& c, int def)
    { l.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def)); };
    auto bo = [&] (const String& id, const String& name, bool def)
    { l.add (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };

    auto timeRange = [] (float lo, float hi) { NormalisableRange<float> r (lo, hi); r.setSkewForCentre (lo + (hi - lo) * 0.06f); return r; };
    NormalisableRange<float> freq (20.0f, 20000.0f); freq.setSkewForCentre (1000.0f);
    NormalisableRange<float> rate (0.02f, 20.0f);    rate.setSkewForCentre (1.0f);

    // Performance
    fl (ID::level,   "Level",    { -60.0f, 6.0f, 0.1f }, -6.0f, "dB", 1);
    fl (ID::pitch,   "Pitch",    { -24.0f, 24.0f, 0.01f }, 0.0f, "st", 2);
    fl (ID::outGain, "Out Gain", { -24.0f, 24.0f, 0.1f }, 0.0f, "dB", 1);
    bo (ID::trigger, "Trigger",  false);
    bo (ID::autopilot, "Autopilot", false);
    bo (ID::randomMode, "Random", false);

    // tempo: follow the DAW or run at your own BPM
    bo (ID::tempoSync, "Sync Tempo", true);
    fl (ID::tempo, "Tempo", { 30.0f, 300.0f, 0.1f }, 120.0f, "BPM", 1);

    // 16-step sequencer
    bo (ID::stOn,    "Step Seq On", false);
    ch (ID::stRate,  "Step Rate", Choices::stRate, 2);
    ch (ID::stSteps, "Step Count", Choices::stSteps, 15);
    fl (ID::stSwing, "Step Swing", { 0.0f, 0.75f }, 0.0f, "", 2);
    {
        NormalisableRange<float> dur (0.05f, 4.0f); dur.setSkewForCentre (0.75f);
        for (int i = 0; i < 16; ++i)
        {
            const String n = "Step " + String (i + 1);
            bo (ID::stGate (i), n + " Gate", i % 2 == 0);
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { ID::stVol (i), 1 }, n + " Volume",
                       NormalisableRange<float> (0.0f, 1.0f), i % 4 == 0 ? 1.0f : 0.7f));
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { ID::stPitch (i), 1 }, n + " Pitch",
                       NormalisableRange<float> (-24.0f, 24.0f, 1.0f), 0.0f));
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { ID::stDur (i), 1 }, n + " Length", dur, 0.5f));
        }
    }
    ch (ID::sync,    "Sync",     Choices::sync, 0);
    fl (ID::attack,  "Attack",   timeRange (0.001f, 10.0f), 0.01f, "s", 3);
    fl (ID::decay,   "Decay",    timeRange (0.001f, 10.0f), 0.3f, "s", 3);
    fl (ID::sustain, "Sustain",  { 0.0f, 1.0f }, 1.0f, "", 2);   // 1.0 = old AR behaviour
    fl (ID::release, "Release",  timeRange (0.005f, 12.0f), 0.6f, "s", 3);

    // AUTOPILOT
    {
        NormalisableRange<float> apRate (0.01f, 2.0f); apRate.setSkewForCentre (0.15f);
        fl (ID::apDepth,    "Autopilot Depth",    { 0.0f, 1.0f }, 0.6f, "", 2);
        fl (ID::apSpeed,    "Autopilot Speed",    apRate, 0.12f, "Hz", 2);
        fl (ID::apFeedback, "Autopilot Feedback", { 0.0f, 1.0f }, 0.6f, "", 2);
        bo (ID::apEvents,   "Autopilot Events", true);
    }

    // Arpeggiator
    bo (ID::arpOn,    "Arp On", false);
    ch (ID::arpRate,  "Arp Rate", Choices::arpRate, 4);
    ch (ID::arpOct,   "Arp Octaves", Choices::arpOct, 0);
    fl (ID::arpGate,  "Arp Gate", { 0.05f, 1.0f }, 0.6f, "", 2);
    fl (ID::arpSwing, "Arp Swing", { 0.0f, 0.75f }, 0.0f, "", 2);
    ch (ID::arpDir,   "Arp Direction", Choices::arpDir, 0);
    ch (ID::arpLen,   "Arp Note Length", Choices::arpLen, 0);
    fl (ID::arpVel,   "Arp Velocity", { 0.0f, 1.0f }, 0.0f, "", 2);      // 0 = as played
    bo (ID::arpHold,  "Arp Hold", false);
    bo (ID::arpSync,  "Arp Sync", true);

    // MIDI
    ch (ID::midiInCh,  "MIDI In Channel", Choices::midiIn, 0);
    bo (ID::midiOut,   "MIDI Out", true);
    ch (ID::midiOutCh, "MIDI Out Channel", Choices::midiOutCh, 0);

    // Scanner
    ch (ID::bank, "Bank", StringArray { "LAB", "ETHER", "MAGNET", "DUST" }, 0);
    fl (ID::scan, "Scan", { 0.0f, 7.0f, 0.0f }, 0.0f, "", 2);
    for (int i = 0; i < 8; ++i)
        bo (ID::mute (i), "Mute " + String (i + 1), false);

    // Sequencer
    bo (ID::seqOn,   "Seq On",    false);
    fl (ID::seqRate, "Seq Rate",  rate, 2.0f, "Hz", 2);
    ch (ID::seqDiv,  "Seq Division", Choices::seqDiv, 3);
    ch (ID::seqMode, "Seq Mode",  Choices::seqMode, 0);
    fl (ID::seqGlide,"Seq Glide", { 0.0f, 1.0f }, 0.15f, "", 2);
    fl (ID::fuzzy,   "Fuzzy",     { 0.0f, 1.0f }, 0.0f, "", 2);

    // Trip
    fl (ID::tripSpeed, "Trip Speed", rate, 0.3f, "Hz", 2);
    fl (ID::tripFuzzy, "Trip Fuzzy", { 0.0f, 1.0f }, 0.0f, "", 2);
    fl (ID::tripCut,   "Trip > Cutoff", { -1.0f, 1.0f }, 0.0f, "", 2);
    fl (ID::tripRes,   "Trip > Resonance", { -1.0f, 1.0f }, 0.0f, "", 2);
    ch (ID::tripMode,  "Trip Mode", Choices::tripMode, 0);

    // Filter
    ch (ID::fType,  "Filter Type", Choices::fType, 0);
    fl (ID::cutoff, "Cutoff",    freq, 12000.0f, "Hz", 0);
    fl (ID::reso,   "Resonance", { 0.0f, 1.0f }, 0.15f, "", 2);
    fl (ID::fDrive, "Drive",     { 0.0f, 1.0f }, 0.2f, "", 2);
    fl (ID::tone,   "Tone",      { 0.0f, 1.0f }, 0.0f, "", 2);

    // Crusher
    fl (ID::bits,     "Bits",       { 1.0f, 16.0f, 0.01f }, 16.0f, "bit", 1);
    fl (ID::downs,    "Downsample", { 1.0f, 50.0f, 0.01f, 0.5f }, 1.0f, "x", 1);
    fl (ID::crushMix, "Crush Mix",  { 0.0f, 1.0f }, 0.0f, "", 2);
    fl (ID::clip,     "Clip",       { 0.0f, 1.0f }, 0.0f, "", 2);

    // Voice
    ch (ID::polyMode, "Voice Mode", Choices::polyMode, 1);
    ch (ID::voices,   "Voices",     Choices::voices, 3);
    fl (ID::glide,    "Glide",      timeRange (0.0f, 2.0f), 0.0f, "s", 3);
    fl (ID::bend,     "Bend Range", { 0.0f, 24.0f, 1.0f }, 2.0f, "st", 0);
    fl (ID::velo,     "Velocity",   { 0.0f, 1.0f }, 0.5f, "", 2);
    fl (ID::drift,    "Drift",      { 0.0f, 1.0f }, 0.25f, "", 2);
    bo (ID::midiPitch,"MIDI > Pitch",  true);
    bo (ID::midiCut,  "MIDI > Cutoff", false);

    // Colour
    fl (ID::warmth, "Warmth", { 0.0f, 1.0f }, 0.35f, "", 2);
    fl (ID::width,  "Width",  { 0.0f, 1.0f }, 0.5f, "", 2);

    return l;
}
