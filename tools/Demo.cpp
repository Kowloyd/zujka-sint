// Offline audio demo: renders a scripted tour through the real plugin code
// (scanner dial, factory presets, arpeggiator, 16-step sequencer, self-oscillating
// AUTOPILOT, RANDOM) into one WAV file.  Usage: ZujkaDemo <out.wav>
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

using namespace juce;

static constexpr double SR = 48000.0;
static constexpr int BLOCK = 256;

static void setPlain (ZujkaProcessor& p, const String& id, float v)
{
    auto* q = dynamic_cast<RangedAudioParameter*> (p.apvts.getParameter (id));
    jassert (q != nullptr);
    const float v01 = q->convertTo0to1 (v);
    q->setValue (v01);
    q->sendValueChangedMessageToListeners (v01);
}

struct Section
{
    String name; double start, end;
    std::function<void (ZujkaProcessor&)> setup;                         // at section start
    std::function<void (ZujkaProcessor&, double t, MidiBuffer&, int, double)> tick; // per block (t = time in section)
};

static void cleanSlate (ZujkaProcessor& p, int program)
{
    p.setCurrentProgram (program);
    for (auto* id : { ID::arpOn, ID::stOn, ID::autopilot, ID::arpHold })
        setPlain (p, id, 0.0f);
    setPlain (p, ID::tempoSync, 0.0f);
    setPlain (p, ID::tempo, 120.0f);
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const File out = File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "ZujkaSint_demo.wav");

    ZujkaProcessor proc;
    proc.setPlayConfigDetails (0, 2, SR, BLOCK);
    proc.prepareToPlay (SR, BLOCK);

    // helper: a note at time `at` (section time) inside this block
    auto noteAt = [] (MidiBuffer& m, double t, int n, double at, int note, int vel, bool on)
    {
        const int s = (int) std::round ((at - t) * SR);
        if (s >= 0 && s < n)
            m.addEvent (on ? MidiMessage::noteOn (1, note, (uint8) vel) : MidiMessage::noteOff (1, note), s);
    };

    std::vector<Section> secs;

    // 1 - SCANNER: the big dial crossfades through the 8 sounds of LAB, then DUST
    secs.push_back ({ "SCANNER (LAB -> DUST)", 0.0, 14.0,
        [] (ZujkaProcessor& p) { cleanSlate (p, 0); setPlain (p, ID::trigger, 1.0f); setPlain (p, ID::bank, 0);
                                 setPlain (p, ID::cutoff, 12000.0f); setPlain (p, ID::warmth, 0.4f); setPlain (p, ID::width, 0.6f); },
        [] (ZujkaProcessor& p, double t, MidiBuffer&, int, double)
        {
            if (t < 7.0) setPlain (p, ID::scan, (float) jlimit (0.0, 7.0, t / 6.6 * 7.0));
            else
            {
                setPlain (p, ID::bank, 3);
                setPlain (p, ID::scan, (float) jlimit (0.0, 7.0, (t - 7.0) / 6.6 * 7.0));
            }
        } });

    // 2 - factory presets (drone, 3 s each)
    const int tour[] = { 4, 3, 6, 9, 8, 12 };      // KLIKOVI, KLIPOVANJE, KRATKI TALAS, MAGNETNA TRAKA, GLITCH, VJETAR
    for (int i = 0; i < 6; ++i)
    {
        const int prog = tour[i];
        secs.push_back ({ "PRESET " + proc.getProgramName (prog), 14.0 + i * 3.0, 17.0 + i * 3.0,
            [prog] (ZujkaProcessor& p) { cleanSlate (p, prog); setPlain (p, ID::trigger, 1.0f); },
            nullptr });
    }

    // 3 - ARPEGGIATOR on a held chord, filter sweep, then RANDOM direction + triplets
    secs.push_back ({ "ARPEGGIATOR", 32.0, 48.0,
        [] (ZujkaProcessor& p)
        {
            cleanSlate (p, 0);
            setPlain (p, ID::trigger, 0.0f); setPlain (p, ID::bank, 1); setPlain (p, ID::scan, 3.0f);
            setPlain (p, ID::fType, 2); setPlain (p, ID::reso, 0.35f); setPlain (p, ID::tone, 0.0f); setPlain (p, ID::midiCut, 1.0f); setPlain (p, ID::crushMix, 0.3f); setPlain (p, ID::bits, 6.0f);
            setPlain (p, ID::attack, 0.002f); setPlain (p, ID::decay, 0.15f); setPlain (p, ID::sustain, 0.4f); setPlain (p, ID::release, 0.12f);
            setPlain (p, ID::warmth, 0.6f); setPlain (p, ID::width, 0.7f);
            setPlain (p, ID::arpOn, 1.0f); setPlain (p, ID::arpRate, 4); setPlain (p, ID::arpOct, 1);
            setPlain (p, ID::arpDir, 2); setPlain (p, ID::arpGate, 0.5f); setPlain (p, ID::arpSwing, 0.15f);
        },
        [noteAt] (ZujkaProcessor& p, double t, MidiBuffer& m, int n, double)
        {
            const int chord1[] = { 48, 51, 55, 58 }, chord2[] = { 44, 48, 51, 55 };
            for (int k = 0; k < 4; ++k)
            {
                noteAt (m, t, n, 0.01, chord1[k], 100, true);  noteAt (m, t, n, 7.9, chord1[k], 0, false);
                noteAt (m, t, n, 8.0, chord2[k], 100, true);   noteAt (m, t, n, 15.8, chord2[k], 0, false);
            }
            setPlain (p, ID::cutoff, (float) (400.0 * std::pow (2.0, 4.5 * (0.5 - 0.5 * std::cos (t / 16.0 * MathConstants<double>::twoPi)))));
            if (t >= 8.0) { setPlain (p, ID::arpDir, 3); setPlain (p, ID::arpRate, 11); }   // RANDOM, 1/16T
        } });

    // 4 - 16-step SEQUENCER (random pattern), MAGNET bank
    secs.push_back ({ "16-STEP SEQUENCER", 48.0, 62.0,
        [] (ZujkaProcessor& p)
        {
            cleanSlate (p, 0);
            setPlain (p, ID::trigger, 0.0f); setPlain (p, ID::bank, 2); setPlain (p, ID::scan, 2.0f);
            setPlain (p, ID::fType, 0); setPlain (p, ID::cutoff, 3500.0f); setPlain (p, ID::reso, 0.4f); setPlain (p, ID::tone, 0.0f);
            setPlain (p, ID::fDrive, 0.6f); setPlain (p, ID::clip, 0.3f); setPlain (p, ID::warmth, 0.7f);
            setPlain (p, ID::attack, 0.001f); setPlain (p, ID::decay, 0.12f); setPlain (p, ID::sustain, 0.3f); setPlain (p, ID::release, 0.08f);
            setPlain (p, ID::seqOn, 1.0f); setPlain (p, ID::seqRate, 0.6f); setPlain (p, ID::seqGlide, 0.5f);
            setPlain (p, ID::stRate, 2); setPlain (p, ID::stSwing, 0.2f);
            Random r (51);
            const int pitches[] = { 0, 0, 3, 7, -5, 12, 10, 0 };
            for (int i = 0; i < 16; ++i)
            {
                setPlain (p, ID::stGate (i), (i % 4 == 0 || r.nextFloat() < 0.45f) ? 1.0f : 0.0f);
                setPlain (p, ID::stVol (i), 0.55f + 0.45f * r.nextFloat());
                setPlain (p, ID::stPitch (i), (float) pitches[r.nextInt (8)]);
                setPlain (p, ID::stDur (i), 30.0f + 120.0f * r.nextFloat());
            }
            setPlain (p, ID::stOn, 1.0f);
        },
        [] (ZujkaProcessor& p, double t, MidiBuffer&, int, double)
        { setPlain (p, ID::cutoff, (float) (1500.0 * std::pow (2.0, 2.5 * t / 14.0))); } });

    // 5 - AUTOPILOT: self-oscillation, FEEDBACK slowly up
    secs.push_back ({ "AUTOPILOT (self-oscillation)", 62.0, 80.0,
        [] (ZujkaProcessor& p)
        {
            cleanSlate (p, 0);
            setPlain (p, ID::bank, 1); setPlain (p, ID::apDepth, 0.8f); setPlain (p, ID::apSpeed, 0.25f);
            setPlain (p, ID::apFeedback, 0.25f); setPlain (p, ID::apEvents, 1.0f);
            setPlain (p, ID::warmth, 0.5f); setPlain (p, ID::width, 0.8f);
            setPlain (p, ID::autopilot, 1.0f);
        },
        [] (ZujkaProcessor& p, double t, MidiBuffer&, int, double)
        { setPlain (p, ID::apFeedback, (float) jlimit (0.25, 0.9, 0.25 + 0.65 * t / 14.0)); } });

    // 6 - RANDOM + AUTOPILOT: three presses
    secs.push_back ({ "RANDOM + AUTOPILOT", 80.0, 98.0,
        [] (ZujkaProcessor& p) { cleanSlate (p, 0); setPlain (p, ID::autopilot, 1.0f); setPlain (p, ID::apFeedback, 0.5f); },
        [] (ZujkaProcessor& p, double t, MidiBuffer&, int, double dt)
        {
            for (double press : { 0.0, 6.0, 12.0 })
                if (t <= press && t + dt > press)
                {
                    setPlain (p, ID::randomMode, 1.0f); p.processMessageThreadTasks(); setPlain (p, ID::randomMode, 0.0f);
                    setPlain (p, ID::autopilot, 1.0f);
                }
        } });

    const double total = secs.back().end;
    const int totalS = (int) (total * SR);
    AudioBuffer<float> all (2, totalS);
    AudioBuffer<float> buf (2, BLOCK);
    size_t cur = (size_t) -1;
    const double dt = BLOCK / SR;

    for (int pos = 0; pos < totalS; pos += BLOCK)
    {
        const int n = jmin (BLOCK, totalS - pos);
        const double now = pos / SR;
        size_t s = 0;
        while (s + 1 < secs.size() && now >= secs[s + 1].start) ++s;
        if (s != cur)
        {
            cur = s;
            secs[s].setup (proc);
            proc.processMessageThreadTasks();
            std::printf ("%6.1f s  %s\n", secs[s].start, secs[s].name.toRawUTF8());
        }
        MidiBuffer midi;
        if (secs[s].tick) secs[s].tick (proc, now - secs[s].start, midi, n, dt);
        buf.setSize (2, n, false, false, true);
        proc.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, n);
        if ((pos / BLOCK) % 8 == 0) proc.processMessageThreadTasks();
    }

    // short fades around every section change (factory presets jump), long fade at the end
    auto gainAt = [&] (double t)
    {
        double g = 1.0;
        for (size_t i = 1; i < secs.size(); ++i)
        {
            const double d = std::abs (t - secs[i].start);
            if (d < 0.12) g = jmin (g, d / 0.12);
        }
        g = jmin (g, t / 0.5, (total - t) / 2.5);
        return (float) jlimit (0.0, 1.0, g);
    };
    // even loudness: every section is brought towards the same RMS (max +15 dB), then a soft limiter
    for (auto& sec : secs)
    {
        const int a = (int) (sec.start * SR), b = jmin (totalS, (int) (sec.end * SR));
        double e = 0.0;
        for (int c = 0; c < 2; ++c) for (int i = a; i < b; ++i) { const float v = all.getSample (c, i); if (std::isfinite (v)) e += (double) v * v; }
        const double rms = std::sqrt (e / jmax (1, 2 * (b - a)));
        const float g = (float) jlimit (0.25, 5.6, 0.16 / jmax (1.0e-6, rms));   // target about -16 dBFS
        for (int c = 0; c < 2; ++c) for (int i = a; i < b; ++i) all.setSample (c, i, std::tanh (all.getSample (c, i) * g * 1.1f) / 1.1f);
        std::printf ("  %-32s rms %6.1f dB -> gain %+5.1f dB\n", sec.name.toRawUTF8(), Decibels::gainToDecibels (rms), Decibels::gainToDecibels (g));
    }
    float peak = 0.0f;
    for (int i = 0; i < totalS; ++i)
    {
        const float g = gainAt (i / SR);
        for (int c = 0; c < 2; ++c)
        {
            float v = all.getSample (c, i);
            if (! std::isfinite (v)) v = 0.0f;
            v *= g; all.setSample (c, i, v); peak = jmax (peak, std::abs (v));
        }
    }
    if (peak > 0.0f) all.applyGain (0.89f / peak);           // -1 dBFS peak

    out.deleteFile();
    WavAudioFormat wav;
    if (auto w = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (new FileOutputStream (out), SR, 2, 24, {}, 0)))
        w->writeFromAudioSampleBuffer (all, 0, totalS);
    std::printf ("wrote %s (%.1f s, raw peak %.2f dBFS)\n", out.getFullPathName().toRawUTF8(), total, Decibels::gainToDecibels (peak));
    return 0;
}
