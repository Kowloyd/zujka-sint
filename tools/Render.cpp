// Offline test tool: renders audio for every factory preset, measures CPU cost,
// checks for NaN/Inf/clipping and saves GUI snapshots at several scales.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static void writeWav (const File& f, const AudioBuffer<float>& b, double sr)
{
    f.deleteFile();
    WavAudioFormat wav;
    if (auto out = std::unique_ptr<AudioFormatWriter> (wav.createWriterFor (new FileOutputStream (f), sr, 2, 24, {}, 0)))
        out->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const File outDir = File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "render_out");
    outDir.createDirectory();

    const double sr = 48000.0;
    const int block = 256;
    int failures = 0;

    ZujkaProcessor proc;
    proc.setPlayConfigDetails (0, 2, sr, block);
    proc.prepareToPlay (sr, block);

    for (int prog = 0; prog < proc.getNumPrograms(); ++prog)
    {
        proc.setCurrentProgram (prog);
        proc.prepareToPlay (sr, block);
        const int seconds = 6;
        const int total = (int) sr * seconds;
        AudioBuffer<float> all (2, total);
        AudioBuffer<float> buf (2, block);

        // C3 chord, then a melody line, then release
        const int notes[] = { 48, 55, 60, 64 };
        double cpu = 0.0;
        for (int pos = 0; pos < total; pos += block)
        {
            MidiBuffer midi;
            const int n = jmin (block, total - pos);
            auto at = [&] (double sec) { const int s = (int) (sec * sr) - pos; return s >= 0 && s < n ? s : -1; };
            for (int i = 0; i < 4; ++i)
            {
                if (int s = at (0.05 + i * 0.01); s >= 0) midi.addEvent (MidiMessage::noteOn (1, notes[i], (uint8) 100), s);
                if (int s = at (2.5); s >= 0) midi.addEvent (MidiMessage::noteOff (1, notes[i]), s);
            }
            const int mel[] = { 60, 63, 67, 70, 72 };
            for (int i = 0; i < 5; ++i)
            {
                if (int s = at (3.0 + i * 0.4); s >= 0) midi.addEvent (MidiMessage::noteOn (1, mel[i], (uint8) 90), s);
                if (int s = at (3.35 + i * 0.4); s >= 0) midi.addEvent (MidiMessage::noteOff (1, mel[i]), s);
            }
            if (int s = at (1.0); s >= 0) midi.addEvent (MidiMessage::controllerEvent (1, 1, 64), s);   // mod wheel -> scan
            if (int s = at (1.5); s >= 0) midi.addEvent (MidiMessage::pitchWheel (1, 12000), s);
            if (int s = at (2.0); s >= 0) midi.addEvent (MidiMessage::pitchWheel (1, 8192), s);

            buf.setSize (2, n, false, false, true);
            const auto t0 = Time::getHighResolutionTicks();
            proc.processBlock (buf, midi);
            cpu += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
            for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, n);
        }

        float peak = 0.0f; double rms = 0.0; bool bad = false;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < total; ++i)
            {
                const float v = all.getSample (c, i);
                if (! std::isfinite (v)) bad = true;
                peak = jmax (peak, std::abs (v));
                rms += (double) v * v;
            }
        rms = std::sqrt (rms / (2.0 * total));
        const String name = proc.getProgramName (prog);
        std::printf ("%-18s peak %6.2f dBFS  rms %6.1f dBFS  CPU %5.2f %% of real time (4 voices)%s\n",
                     name.toRawUTF8(), Decibels::gainToDecibels (peak, -120.0f),
                     Decibels::gainToDecibels ((float) rms, -120.0f), 100.0 * cpu / seconds,
                     bad ? "  ** NaN/Inf **" : "");
        if (bad || peak > 1.0f || rms < 1.0e-4) ++failures;
        writeWav (outDir.getChildFile (String (prog) + "_" + name.replaceCharacter (' ', '_') + ".wav"), all, sr);
    }

    // every bank / slot alone with tone 0 – sanity per source
    proc.setCurrentProgram (0);
    for (int bank = 0; bank < 4; ++bank)
        for (int slot = 0; slot < 8; ++slot)
        {
            proc.apvts.getParameter (ID::bank)->setValueNotifyingHost (proc.apvts.getParameter (ID::bank)->convertTo0to1 ((float) bank));
            proc.apvts.getParameter (ID::scan)->setValueNotifyingHost (proc.apvts.getParameter (ID::scan)->convertTo0to1 ((float) slot));
            proc.prepareToPlay (sr, block);
            AudioBuffer<float> buf (2, block);
            float peak = 0.0f; double rms = 0.0; bool bad = false;
            const int blocks = (int) (sr * 1.0 / block);
            for (int b = 0; b < blocks; ++b)
            {
                MidiBuffer midi;
                if (b == 0) midi.addEvent (MidiMessage::noteOn (1, 60, (uint8) 127), 0);
                proc.processBlock (buf, midi);
                if (b > blocks / 4)
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < block; ++i)
                        {
                            const float v = buf.getSample (c, i);
                            bad |= ! std::isfinite (v); peak = jmax (peak, std::abs (v)); rms += (double) v * v;
                        }
            }
            proc.processBlock (buf, *std::make_unique<MidiBuffer>());
            MidiBuffer off; off.addEvent (MidiMessage::allSoundOff (1), 0); proc.processBlock (buf, off);
            rms = std::sqrt (rms / (2.0 * block * blocks * 0.75));
            std::printf ("  bank %d slot %d %-10s peak %6.1f  rms %6.1f dBFS%s\n", bank, slot, zdsp::slotDef (bank, slot).name,
                         Decibels::gainToDecibels (peak, -120.0f), Decibels::gainToDecibels ((float) rms, -120.0f), bad ? " NaN!" : "");
            if (bad || rms < 1.0e-4) ++failures;
        }

    // AUTOPILOT: no MIDI at all, must still produce sound
    {
        proc.setCurrentProgram (2);
        proc.apvts.getParameter (ID::autopilot)->setValueNotifyingHost (1.0f);
        proc.prepareToPlay (sr, block);
        const int total = (int) sr * 12;
        AudioBuffer<float> all (2, total), buf (2, block);
        MidiBuffer none;
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = jmin (block, total - pos);
            buf.setSize (2, n, false, false, true);
            proc.processBlock (buf, none);
            for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, n);
        }
        const float rmsL = all.getRMSLevel (0, 0, total);
        std::printf ("AUTOPILOT (no MIDI)  rms %6.1f dBFS  peak %6.2f dBFS\n", Decibels::gainToDecibels (rmsL, -120.0f),
                     Decibels::gainToDecibels (all.getMagnitude (0, total), -120.0f));
        if (rmsL < 1.0e-4f || all.getMagnitude (0, total) > 1.0f) ++failures;
        writeWav (outDir.getChildFile ("AUTOPILOT.wav"), all, sr);
        proc.apvts.getParameter (ID::autopilot)->setValueNotifyingHost (0.0f);
    }

    // RANDOM: several random steps must stay clean
    {
        proc.apvts.getParameter (ID::autopilot)->setValueNotifyingHost (1.0f);
        proc.apvts.getParameter (ID::randomMode)->setValueNotifyingHost (1.0f);
        proc.prepareToPlay (sr, block);
        const int total = (int) sr * 24;
        AudioBuffer<float> all (2, total), buf (2, block);
        MidiBuffer none;
        for (int pos = 0; pos < total; pos += block)
        {
            if (pos % (int) (sr * 3) < block) proc.randomStep();     // a change every 3 s
            const int n = jmin (block, total - pos);
            buf.setSize (2, n, false, false, true);
            proc.processBlock (buf, none);
            for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, n);
        }
        bool bad = false;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < total; ++i) bad |= ! std::isfinite (all.getSample (c, i));
        const float rmsL = all.getRMSLevel (0, 0, total);
        std::printf ("RANDOM + AUTOPILOT   rms %6.1f dBFS  peak %6.2f dBFS%s\n", Decibels::gainToDecibels (rmsL, -120.0f),
                     Decibels::gainToDecibels (all.getMagnitude (0, total), -120.0f), bad ? " NaN!" : "");
        if (bad || rmsL < 1.0e-4f || all.getMagnitude (0, total) > 1.0f) ++failures;
        writeWav (outDir.getChildFile ("RANDOM_AUTOPILOT.wav"), all, sr);
        proc.apvts.getParameter (ID::randomMode)->setValueNotifyingHost (0.0f);
    }

    // 16-step SEQUENCER: no MIDI, random pattern, must play
    {
        proc.setCurrentProgram (1);
        proc.apvts.getParameter (ID::stOn)->setValueNotifyingHost (1.0f);
        proc.randomisePattern();
        proc.prepareToPlay (sr, block);
        const int total = (int) sr * 8;
        AudioBuffer<float> all (2, total), buf (2, block);
        MidiBuffer none;
        for (int pos = 0; pos < total; pos += block)
        {
            const int n = jmin (block, total - pos);
            buf.setSize (2, n, false, false, true);
            proc.processBlock (buf, none);
            for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, n);
        }
        const float rmsL = all.getRMSLevel (0, 0, total);
        std::printf ("STEP SEQUENCER       rms %6.1f dBFS  peak %6.2f dBFS\n", Decibels::gainToDecibels (rmsL, -120.0f),
                     Decibels::gainToDecibels (all.getMagnitude (0, total), -120.0f));
        if (rmsL < 1.0e-4f || all.getMagnitude (0, total) > 1.0f) ++failures;
        writeWav (outDir.getChildFile ("SEQUENCER.wav"), all, sr);
    }

    // own tempo: count 16-step sequencer steps in 4 s at 60 and 180 BPM (1/16 -> 4 steps per beat)
    for (float bpmTest : { 60.0f, 180.0f })
    {
        proc.apvts.getParameter (ID::tempoSync)->setValueNotifyingHost (0.0f);
        proc.apvts.getParameter (ID::tempo)->setValueNotifyingHost (proc.apvts.getParameter (ID::tempo)->convertTo0to1 (bpmTest));
        proc.apvts.getParameter (ID::stRate)->setValueNotifyingHost (proc.apvts.getParameter (ID::stRate)->convertTo0to1 (2.0f));
        proc.prepareToPlay (sr, 64);
        AudioBuffer<float> buf (2, 64); MidiBuffer none;
        int changes = 0, last = -2;
        for (int pos = 0; pos < (int) sr * 4; pos += 64)
        {
            proc.processBlock (buf, none);
            const int st = proc.displayStep.load();
            if (st != last) { ++changes; last = st; }
        }
        const int expected = (int) (bpmTest / 60.0f * 4.0f * 4.0f);
        std::printf ("TEMPO %5.1f BPM: %d steps in 4 s (expected ~%d)\n", bpmTest, changes, expected);
        if (std::abs (changes - expected) > 2) ++failures;
    }
    proc.apvts.getParameter (ID::tempoSync)->setValueNotifyingHost (1.0f);

    // SCAN dial crossfade: gains of slot 2 and 3 while turning from 2.0 to 3.0
    {
        for (auto id : { ID::autopilot, ID::randomMode, ID::stOn })
            proc.apvts.getParameter (id)->setValueNotifyingHost (0.0f);
        proc.setCurrentProgram (0);
        proc.prepareToPlay (sr, block);
        AudioBuffer<float> buf (2, block); MidiBuffer none;
        std::printf ("SCAN crossfade (slot 3 -> slot 4):\n");
        for (float v : { 2.0f, 2.25f, 2.5f, 2.75f, 3.0f })
        {
            proc.apvts.getParameter (ID::scan)->setValueNotifyingHost (proc.apvts.getParameter (ID::scan)->convertTo0to1 (v));
            for (int b = 0; b < 40; ++b) proc.processBlock (buf, none);    // let the smoothing settle
            const float a = proc.displaySlot[2].load(), c = proc.displaySlot[3].load();
            std::printf ("  dial %.2f   slot3 %5.1f dB   slot4 %5.1f dB\n", v,
                         Decibels::gainToDecibels (a, -99.0f), Decibels::gainToDecibels (c, -99.0f));
        }
    }

    // GUI snapshots
    proc.setCurrentProgram (2);
    proc.apvts.getParameter (ID::autopilot)->setValueNotifyingHost (1.0f);
    proc.apvts.getParameter (ID::randomMode)->setValueNotifyingHost (1.0f);
    proc.apvts.getParameter (ID::stOn)->setValueNotifyingHost (0.0f);
    for (int shot = 0; shot < 4; ++shot)          // 50 %, 100 %, sequencer, MIDI learn
    {
        const float s = shot == 0 ? 0.5f : 1.0f;
        proc.apvts.getParameter (ID::stOn)->setValueNotifyingHost (shot == 2 ? 1.0f : 0.0f);
        proc.uiScale = s;
        std::unique_ptr<AudioProcessorEditor> ed (proc.createEditor());
        ed->setSize (roundToInt (ZujkaEditor::baseW * s), roundToInt (ZujkaEditor::baseH * s));
        auto* ze = dynamic_cast<ZujkaEditor*> (ed.get());
        if (shot == 3) { ze->setLearnMode (true); proc.startMidiLearn (ID::fDrive); }
        ze->tick();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
        const String name = shot == 0 ? "gui_50.png" : shot == 1 ? "gui_100.png" : shot == 2 ? "gui_seq.png" : "gui_learn.png";
        FileOutputStream os (outDir.getChildFile (name));
        os.setPosition (0); os.truncate();
        PNGImageFormat().writeImageToStream (img, os);
        if (shot == 3) { ze->setLearnMode (false); }
    }

    std::printf ("%s (%d failures)\n", failures == 0 ? "ALL OK" : "PROBLEMS", failures);
    return failures == 0 ? 0 : 1;
}
