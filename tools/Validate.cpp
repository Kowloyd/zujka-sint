// ZUJKA SINT – automated validation.
// For EVERY parameter: GUI <-> parameter in both directions, audible/MIDI effect in the
// DSP (two renders that differ only in that parameter), host-automation path, MIDI learn,
// state save/restore. Then functional tests: self-oscillation, autopilot, ADSR, random,
// presets on the first click, tempo entry and sync, MIDI in/out, arpeggiator, stuck notes,
// long playback and CPU. Writes a Markdown report.
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

using namespace juce;

static constexpr double SR = 48000.0;
static constexpr int BLOCK = 128;
static int failures = 0;
static StringArray report;          // functional test lines

static void check (bool ok, const String& what, const String& detail = {})
{
    if (! ok) ++failures;
    const String line = String (ok ? "PASS" : "FAIL") + " | " + what + (detail.isNotEmpty() ? " | " + detail : String());
    report.add (line);
    std::printf ("%s\n", line.toRawUTF8());
}

// ---- a host play head we can drive -------------------------------------------------
struct FakeHost : AudioPlayHead
{
    bool playing = false; double bpm = 120.0, ppq = 0.0;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setIsPlaying (playing); p.setBpm (bpm); p.setPpqPosition (ppq);
        return p;
    }
    void advance (int n) { if (playing) ppq += (double) n / SR * bpm / 60.0; }
};

static RangedAudioParameter* par (ZujkaProcessor& p, const String& id) { return p.apvts.getParameter (id); }
static void setPlain (ZujkaProcessor& p, const String& id, float v)       // like host automation
{
    auto* q = par (p, id); jassert (q != nullptr);
    const float v01 = q->convertTo0to1 (v);
    q->setValue (v01);                                  // exactly what the VST3/AU wrappers do
    q->sendValueChangedMessageToListeners (v01);
}
static float plain (ZujkaProcessor& p, const String& id) { auto* q = par (p, id); return q->convertFrom0to1 (q->getValue()); }

static float rmsOf (const AudioBuffer<float>& b, int start = 0, int len = -1)
{
    if (len < 0) len = b.getNumSamples() - start;
    double s = 0.0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = start; i < start + len; ++i) s += (double) b.getSample (c, i) * b.getSample (c, i);
    return (float) std::sqrt (s / jmax (1, len * b.getNumChannels()));
}
static float db (float g) { return Decibels::gainToDecibels (g, -150.0f); }

// ---- offline renderer ---------------------------------------------------------------
struct Render
{
    AudioBuffer<float> audio;
    std::vector<MidiMessageMetadata> out;      // MIDI OUT (copied)
    MidiBuffer outBuf;
    float cpu = 0.0f;
    bool finite = true;
};

using EventList = std::vector<std::pair<double, MidiMessage>>;   // seconds, message

static EventList defaultNotes (bool withOffs)
{
    EventList e;
    for (int n : { 48, 55, 60 }) e.push_back ({ 0.0, MidiMessage::noteOn (1, n, (uint8) 90) });
    e.push_back ({ 0.10, MidiMessage::pitchWheel (1, 12000) });
    e.push_back ({ 0.20, MidiMessage::noteOn (1, 67, (uint8) 70) });
    if (withOffs) for (int n : { 48, 55, 60, 67 }) e.push_back ({ 0.30, MidiMessage::noteOff (1, n) });
    return e;
}

static Render render (ZujkaProcessor& p, double secs, const EventList& ev, FakeHost* host = nullptr,
                      std::function<void (int, double)> perBlock = nullptr)
{
    Render r;
    p.setPlayHead (host);
    p.setPlayConfigDetails (0, 2, SR, BLOCK);
    p.prepareToPlay (SR, BLOCK);
    const int total = (int) (secs * SR);
    r.audio.setSize (2, total);
    AudioBuffer<float> buf (2, BLOCK);
    double t = 0.0;
    for (int pos = 0; pos < total; pos += BLOCK)
    {
        const int n = jmin (BLOCK, total - pos);
        if (perBlock) perBlock (pos, (double) pos / SR);
        MidiBuffer midi;
        for (auto& [sec, m] : ev)
        {
            const int s = (int) std::lround (sec * SR) - pos;
            if (s >= 0 && s < n) midi.addEvent (m, s);
        }
        buf.setSize (2, n, false, false, true);
        const auto t0 = Time::getHighResolutionTicks();
        p.processBlock (buf, midi);
        t += Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0);
        for (const auto m : midi) r.outBuf.addEvent (m.getMessage(), pos + m.samplePosition);
        for (int c = 0; c < 2; ++c)
        {
            r.audio.copyFrom (c, pos, buf, c, 0, n);
            for (int i = 0; i < n; ++i) r.finite &= std::isfinite (buf.getSample (c, i));
        }
        if (host != nullptr) host->advance (n);
    }
    r.cpu = (float) (100.0 * t / secs);
    p.setPlayHead (nullptr);
    return r;
}

// ---- per-parameter test contexts ------------------------------------------------------
struct Ctx
{
    std::vector<std::pair<String, float>> set;
    double secs = 0.5;
    bool host = false;
    bool offs = true;
    bool midiOnly = false;           // result is judged on MIDI OUT instead of audio
    bool notes = true;               // play the default keyboard notes
};

static Ctx contextFor (const String& id)
{
    Ctx c;
    auto allGates = [&c] { for (int i = 0; i < 16; ++i) c.set.push_back ({ ID::stGate (i), 1.0f }); };
    auto stepCtx = [&] { c.set.push_back ({ ID::stOn, 1 }); c.set.push_back ({ ID::tempoSync, 0 });
                         c.set.push_back ({ ID::tempo, 300 }); c.set.push_back ({ ID::stRate, 2 });
                         c.set.push_back ({ ID::release, 0.02f }); c.set.push_back ({ ID::attack, 0.001f });
                         c.notes = false; c.secs = 1.4; };
    if (id == ID::tripSpeed || id == ID::tripFuzzy || id == ID::tripMode) c.set.push_back ({ ID::tripCut, 0.8f });
    else if (id == ID::bits || id == ID::downs) c.set.push_back ({ ID::crushMix, 1.0f });
    else if (id == ID::crushMix) { c.set.push_back ({ ID::bits, 4 }); c.set.push_back ({ ID::downs, 4 }); }
    else if (id == ID::seqRate || id == ID::seqMode || id == ID::seqGlide) { c.set.push_back ({ ID::seqOn, 1 }); if (id != ID::seqRate) c.set.push_back ({ ID::seqRate, 8 }); }
    else if (id == ID::seqDiv) { c.set.push_back ({ ID::seqOn, 1 }); c.set.push_back ({ ID::sync, 1 }); c.host = true; c.secs = 1.0; }
    else if (id == ID::sync) c.host = true;
    else if (id.startsWith ("mute")) c.set.push_back ({ ID::scan, (float) (id.getTrailingIntValue() - 1) });
    else if (id == ID::decay) c.set.push_back ({ ID::sustain, 0.2f });
    else if (id == ID::apDepth || id == ID::apSpeed || id == ID::apFeedback) { c.set.push_back ({ ID::autopilot, 1 }); c.secs = 1.0; }
    else if (id == ID::apEvents) { c.set.push_back ({ ID::autopilot, 1 }); c.secs = 2.0; }
    else if (id.startsWith ("arp") && id != ID::arpOn)
    {
        c.set.push_back ({ ID::arpOn, 1 });
        if (id == ID::arpSwing || id == ID::arpOct) c.set.push_back ({ ID::arpRate, 5 });
        if (id == ID::arpHold) c.secs = 0.8;
        if (id == ID::arpSync) { c.host = true; }
    }
    else if (id == ID::stOn) {}
    else if (id == ID::seqOn) c.secs = 1.2;
    else if (id.startsWith ("stGate")) { stepCtx(); }
    else if (id.startsWith ("st") && id != ID::stOn) { stepCtx(); allGates(); }
    else if (id == ID::tempo) { c.set.push_back ({ ID::stOn, 1 }); c.set.push_back ({ ID::tempoSync, 0 }); c.set.push_back ({ ID::stRate, 3 }); }
    else if (id == ID::tempoSync) { c.set.push_back ({ ID::stOn, 1 }); c.set.push_back ({ ID::stRate, 3 }); c.set.push_back ({ ID::tempo, 300 }); c.host = true; }
    else if (id == ID::midiOut || id == ID::midiOutCh) { c.set.push_back ({ ID::arpOn, 1 }); c.midiOnly = true; }
    return c;
}

// values A/B (normalised) that are compared for a parameter
static std::pair<float, float> testValues (RangedAudioParameter* p)
{
    if (auto* c = dynamic_cast<AudioParameterChoice*> (p))
    {
        const int n = c->choices.size();
        const String id = p->getParameterID();
        if (id == ID::arpDir || id == ID::midiOutCh) return { 0.0f, 1.0f / (float) (n - 1) };
        return { 0.0f, 1.0f };
    }
    if (p->getParameterID() == ID::stGate (0).substring (0, 0)) return { 0, 1 };
    return { 0.0f, 1.0f };
}

static Render renderParam (const String& id, float v01, const Ctx& c)
{
    ZujkaProcessor p;
    p.setCurrentProgram (0);
    for (auto& [k, v] : c.set) if (k != id) setPlain (p, k, v);
    par (p, id)->setValue (v01);
    par (p, id)->sendValueChangedMessageToListeners (v01);
    FakeHost host; host.playing = c.host; host.bpm = 90.0; host.ppq = 0.37;
    return render (p, c.secs, c.notes ? defaultNotes (c.offs) : EventList(), c.host ? &host : nullptr);
}

static String midiSignature (const MidiBuffer& b)
{
    String s;
    for (const auto m : b)
    {
        const auto msg = m.getMessage();
        if (msg.isNoteOnOrOff()) s << (msg.isNoteOn() ? "+" : "-") << msg.getChannel() << ":" << msg.getNoteNumber() << "@" << m.samplePosition << " ";
    }
    return s;
}

// ---- simulated mouse ------------------------------------------------------------------
static MouseEvent mev (Component& c, Point<float> pos, ModifierKeys mods = {})
{
    auto src = Desktop::getInstance().getMainMouseSource();
    return MouseEvent (src, pos, mods, MouseInputSource::defaultPressure, MouseInputSource::defaultOrientation,
                       MouseInputSource::defaultRotation, MouseInputSource::defaultTiltX, MouseInputSource::defaultTiltY,
                       &c, &c, Time::getCurrentTime(), pos, Time::getCurrentTime(), 1, false);
}

// ---- pitch estimate (autocorrelation) for pitch / bend tests ---------------------------
static double estimateHz (const AudioBuffer<float>& b, int start, int len)
{
    const float* x = b.getReadPointer (0) + start;
    int bestLag = 0; double best = -1e9;
    for (int lag = (int) (SR / 2000.0); lag < (int) (SR / 40.0); ++lag)
    {
        double s = 0.0;
        for (int i = 0; i < len - lag; ++i) s += (double) x[i] * x[i + lag];
        s /= (len - lag);
        if (s > best) { best = s; bestLag = lag; }
    }
    // parabolic refinement
    auto ac = [&] (int lag) { double s = 0.0; for (int i = 0; i < len - lag; ++i) s += (double) x[i] * x[i + lag]; return s / (len - lag); };
    const double a = ac (bestLag - 1), c0 = ac (bestLag), d = ac (bestLag + 1);
    const double shift = 0.5 * (a - d) / (a - 2.0 * c0 + d);
    return SR / ((double) bestLag + shift);
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const File outDir = File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "validate_out");
    outDir.createDirectory();

    // =========================================================================
    //  PER-PARAMETER VALIDATION TABLE
    // =========================================================================
    ZujkaProcessor guiProc;
    std::unique_ptr<AudioProcessorEditor> edBase (guiProc.createEditor());
    auto* ed = dynamic_cast<ZujkaEditor*> (edBase.get());
    ed->getStepPanel()->setVisible (true);

    // state: all parameters random -> save -> new instance -> load
    ZujkaProcessor stateA, stateB;
    {
        Random r (1234);
        for (auto* q : stateA.getParameters()) q->setValueNotifyingHost (r.nextFloat());
        MemoryBlock mb; stateA.getStateInformation (mb);
        stateB.setStateInformation (mb.getData(), (int) mb.getSize());
    }

    ZujkaProcessor learnProc;
    learnProc.setPlayConfigDetails (0, 2, SR, BLOCK);
    learnProc.prepareToPlay (SR, BLOCK);

    StringArray table;
    table.add ("| GUI control | DSP parameter | Parameter ID | GUI response | DSP response | DAW automation | MIDI learn | State restore | Test result |");
    table.add ("|---|---|---|---|---|---|---|---|---|");
    int rows = 0, rowFails = 0;

    for (auto* q : guiProc.getParameters())
    {
        auto* rp = dynamic_cast<RangedAudioParameter*> (q);
        const String id = rp->getParameterID();
        bool rowOk = true;

        // ---- GUI ------------------------------------------------------------------
        String guiName, guiRes;
        const bool isStep = id.startsWith ("stGate") || id.startsWith ("stVol") || id.startsWith ("stPitch") || id.startsWith ("stDur");
        if (isStep)
        {
            const int i = id.getTrailingIntValue() - 1;
            auto* sp = ed->getStepPanel();
            const String kind = id.upToFirstOccurrenceOf (String (i + 1), false, false);
            guiName = "STEP " + String (i + 1) + " " + (kind == "stGate" ? "GATE" : kind == "stVol" ? "VOLUME bar" : kind == "stPitch" ? "PITCH bar" : "LENGTH bar");
            // param -> GUI
            rp->setValueNotifyingHost (kind == "stGate" ? 1.0f : 0.3f);
            sp->update();
            bool p2g = kind == "stGate" ? sp->gates.shownValue (i) : std::abs ((kind == "stVol" ? sp->vol : kind == "stPitch" ? sp->pitch : sp->dur).shownValue (i) - rp->getValue()) < 0.02f;
            // GUI -> param: simulated mouse click in the row
            bool g2p;
            if (kind == "stGate")
            {
                auto& row = sp->gates;
                const Point<float> pt ((float) row.getWidth() * ((float) i + 0.5f) / 16.0f, (float) row.getHeight() * 0.5f);
                row.mouseDown (mev (row, pt)); row.mouseUp (mev (row, pt));
                g2p = rp->getValue() < 0.5f;
            }
            else
            {
                auto& row = kind == "stVol" ? sp->vol : kind == "stPitch" ? sp->pitch : sp->dur;
                const Point<float> pt ((float) row.getWidth() * ((float) i + 0.5f) / 16.0f, (float) row.getHeight() * 0.25f);
                row.mouseDown (mev (row, pt)); row.mouseUp (mev (row, pt));
                g2p = std::abs (rp->getValue() - 0.75f) < 0.03f;
            }
            guiRes = (p2g && g2p) ? "OK (both ways)" : "FAIL";
            rowOk &= p2g && g2p;
        }
        else if (auto* comp = ed->getControlFor (id))
        {
            bool p2g = false, g2p = false;
            if (auto* mb = dynamic_cast<MomentaryButton*> (comp))
            {
                guiName = "RANDOM button";
                const int before = guiProc.randomFlash.load();
                mb->mouseDown (mev (*mb, { 5.0f, 5.0f })); mb->mouseUp (mev (*mb, { 5.0f, 5.0f }));
                guiProc.processMessageThreadTasks();
                g2p = guiProc.randomFlash.load() == before + 1 && rp->getValue() < 0.5f;
                p2g = true;   // momentary: it shows the press, there is no stored state to display
                guiRes = g2p ? "OK (press -> new sound)" : "FAIL";
            }
            else if (auto* slot = dynamic_cast<SlotLabel*> (comp))
            {
                guiName = "SOUND " + String (id.getTrailingIntValue()) + " name/lamp (click = mute)";
                rp->setValueNotifyingHost (1.0f); const bool m1 = slot->isMuted();
                rp->setValueNotifyingHost (0.0f); const bool m0 = ! slot->isMuted();
                p2g = m1 && m0;
                slot->mouseUp (mev (*slot, slot->getLocalBounds().getCentre().toFloat()));
                g2p = rp->getValue() > 0.5f;
                guiRes = (p2g && g2p) ? "OK (ON + OFF)" : "FAIL";
            }
            else if (auto* sl = dynamic_cast<Slider*> (comp))
            {
                auto* pk = dynamic_cast<ParamKnob*> (comp->getParentComponent());
                guiName = pk != nullptr ? pk->label + " knob" : (id == ID::scan ? String ("BIG DIAL (SCAN)") : String ("BPM box"));
                rp->setValueNotifyingHost (0.3f);
                p2g = std::abs (sl->getValue() - rp->convertFrom0to1 (0.3f)) < 1.0e-3 * (sl->getMaximum() - sl->getMinimum()) + 1.0e-6;
                sl->setValue (rp->convertFrom0to1 (0.7f), sendNotificationSync);
                g2p = std::abs (rp->getValue() - rp->convertTo0to1 (rp->convertFrom0to1 (0.7f))) < 0.01f;
                guiRes = (p2g && g2p) ? "OK (both ways)" : "FAIL";
            }
            else if (auto* tb = dynamic_cast<ToggleButton*> (comp))
            {
                guiName = tb->getButtonText() + " switch";
                rp->setValueNotifyingHost (1.0f); const bool on = tb->getToggleState();
                rp->setValueNotifyingHost (0.0f); const bool off = ! tb->getToggleState();
                p2g = on && off;
                tb->setToggleState (true, sendNotificationSync);
                const bool gOn = rp->getValue() > 0.5f;
                tb->setToggleState (false, sendNotificationSync);
                g2p = gOn && rp->getValue() < 0.5f;
                guiRes = (p2g && g2p) ? "OK (ON + OFF)" : "FAIL";
            }
            else if (auto* cb = dynamic_cast<ComboBox*> (comp))
            {
                auto* ch = dynamic_cast<AudioParameterChoice*> (rp);
                guiName = rp->getName (40).toUpperCase() + " selector";
                const int n = ch->choices.size();
                rp->setValueNotifyingHost (rp->convertTo0to1 ((float) (n - 1)));
                p2g = cb->getSelectedId() == n;
                cb->setSelectedId (1, sendNotificationSync);
                g2p = ch->getIndex() == 0;
                guiRes = (p2g && g2p) ? "OK (all " + String (n) + " items)" : "FAIL";
            }
            rowOk &= p2g && g2p;
        }
        else { guiName = "(none)"; guiRes = "NO CONTROL"; rowOk = false; }
        rp->setValueNotifyingHost (rp->getDefaultValue());

        // ---- DSP --------------------------------------------------------------------
        String dspRes;
        if (id == ID::randomMode)
        {
            ZujkaProcessor p; p.setCurrentProgram (0);
            std::vector<float> before; for (auto* x : p.getParameters()) before.push_back (x->getValue());
            par (p, id)->setValueNotifyingHost (1.0f); par (p, id)->setValueNotifyingHost (0.0f);
            p.processMessageThreadTasks();
            int changed = 0, k = 0; for (auto* x : p.getParameters()) changed += std::abs (x->getValue() - before[(size_t) k++]) > 1.0e-6f ? 1 : 0;
            dspRes = changed > 3 ? String (changed) + " params changed" : "FAIL";
            rowOk &= changed > 3;
        }
        else
        {
            const auto c = contextFor (id);
            const auto [a, b] = testValues (rp);
            auto ra = renderParam (id, a, c), rb = renderParam (id, b, c);
            if (c.midiOnly)
            {
                const auto sa = midiSignature (ra.outBuf), sb = midiSignature (rb.outBuf);
                const bool ok = sa != sb && (sa.isNotEmpty() || sb.isNotEmpty());
                dspRes = ok ? "MIDI OUT differs" : "FAIL (MIDI same)";
                rowOk &= ok;
            }
            else
            {
                AudioBuffer<float> d (2, ra.audio.getNumSamples());
                for (int ch = 0; ch < 2; ++ch)
                {
                    d.copyFrom (ch, 0, ra.audio, ch, 0, d.getNumSamples());
                    d.addFrom (ch, 0, rb.audio, ch, 0, d.getNumSamples(), -1.0f);
                }
                const float ref = jmax (rmsOf (ra.audio), rmsOf (rb.audio));
                const float rel = db (rmsOf (d) / jmax (1.0e-9f, ref));
                const bool ok = ref > 1.0e-5f && rel > -80.0f && ra.finite && rb.finite;
                dspRes = ok ? String (rel, 1) + " dB change" : "FAIL (" + String (rel, 1) + " dB)";
                rowOk &= ok;
            }
        }

        // ---- automation, MIDI learn, state --------------------------------------------
        const bool autom = q->isAutomatable();
        learnProc.startMidiLearn (id);
        AudioBuffer<float> buf (2, BLOCK);
        { MidiBuffer m; m.addEvent (MidiMessage::controllerEvent (1, 20, 127), 0); learnProc.processBlock (buf, m); }
        const bool hi = par (learnProc, id)->getValue() > 0.99f;
        { MidiBuffer m; m.addEvent (MidiMessage::controllerEvent (1, 20, 0), 0); learnProc.processBlock (buf, m); }
        const bool lo = par (learnProc, id)->getValue() < 0.01f;
        const bool learnable = ZujkaProcessor::isLearnable (id);
        const bool learnOk = learnable ? (learnProc.getMidiCCFor (id) == 20 && hi && lo) : learnProc.getMidiCCFor (id) < 0;
        learnProc.processMessageThreadTasks();
        par (learnProc, id)->setValueNotifyingHost (par (learnProc, id)->getDefaultValue());   // e.g. MIDI IN channel back to OMNI
        auto* pa = par (stateA, id); auto* pb = par (stateB, id);
        const float span = jmax (1.0e-6f, pa->convertFrom0to1 (1.0f) - pa->convertFrom0to1 (0.0f));
        const bool stateOk = std::abs (pa->convertFrom0to1 (pa->getValue()) - pb->convertFrom0to1 (pb->getValue())) / span < 1.0e-4f;
        if (! learnOk) std::printf ("  learn %s: cc %d hi %d lo %d\n", id.toRawUTF8(), learnProc.getMidiCCFor (id), (int) hi, (int) lo);
        rowOk &= autom && learnOk && stateOk;

        ++rows; if (! rowOk) { ++rowFails; ++failures; }
        table.add ("| " + guiName + " | " + rp->getName (40) + " | `" + id + "` | " + guiRes + " | " + dspRes + " | "
                   + (autom ? "YES" : "NO") + " | " + (learnOk ? (learnable ? "OK (CC 20)" : "n/a (MIDI routing, refused)") : "FAIL") + " | " + (stateOk ? "OK" : "FAIL")
                   + " | " + (rowOk ? "**PASS**" : "**FAIL**") + " |");
        std::printf ("%-12s %-28s %-22s %s\n", rowOk ? "PASS" : "FAIL", id.toRawUTF8(), guiRes.toRawUTF8(), dspRes.toRawUTF8());
    }
    edBase.reset();

    // =========================================================================
    //  FUNCTIONAL TESTS
    // =========================================================================
    // ---- ADSR envelope: shape and continuity (no clicks) ------------------------------
    {
        zdsp::ADSREnv e; e.setTimes (0.005f, 0.1f, 0.5f, 0.3f, (float) SR);
        float maxStep = 0.0f, prev = 0.0f, peak = 0.0f;
        e.noteOn (false);
        for (int i = 0; i < (int) SR; ++i)
        {
            if (i == (int) (0.5 * SR)) e.setTimes (0.005f, 0.1f, 0.8f, 0.3f, (float) SR);   // sustain changed while held
            const float v = e.next(); maxStep = jmax (maxStep, std::abs (v - prev)); prev = v; peak = jmax (peak, v);
        }
        const float sus = prev;
        e.noteOff();
        for (int i = 0; i < (int) (0.05 * SR); ++i) { const float v = e.next(); maxStep = jmax (maxStep, std::abs (v - prev)); prev = v; }
        e.noteOn (false);                                                                   // retrigger during release
        for (int i = 0; i < (int) (0.05 * SR); ++i) { const float v = e.next(); maxStep = jmax (maxStep, std::abs (v - prev)); prev = v; }
        e.noteOff();
        for (int i = 0; i < (int) (3 * SR); ++i) { const float v = e.next(); maxStep = jmax (maxStep, std::abs (v - prev)); prev = v; }
        check (peak > 0.999f && std::abs (sus - 0.8f) < 0.01f && e.idle() && maxStep < 0.01f, "ADSR: attack to 1, sustain follows, release to 0, no jumps",
               "peak " + String (peak, 3) + ", sustain " + String (sus, 3) + ", max step/sample " + String (maxStep, 4));
    }

    // ---- MIDI note in / note off / no stuck voices -------------------------------------
    {
        ZujkaProcessor p;
        EventList ev { { 0.0, MidiMessage::noteOn (1, 60, (uint8) 100) }, { 0.5, MidiMessage::noteOff (1, 60) } };
        auto r = render (p, 4.0, ev);
        check (db (rmsOf (r.audio, 0, (int) (0.4 * SR))) > -40.0f && db (rmsOf (r.audio, (int) (3.5 * SR), (int) (0.5 * SR))) < -100.0f,
               "MIDI note on sounds, note off releases to silence",
               "held " + String (db (rmsOf (r.audio, 0, (int) (0.4 * SR))), 1) + " dB, 3 s after off " + String (db (rmsOf (r.audio, (int) (3.5 * SR), (int) (0.5 * SR))), 1) + " dB");
    }
    // ---- velocity ------------------------------------------------------------------
    {
        auto loud = [] (int vel) { ZujkaProcessor p; setPlain (p, ID::velo, 1.0f);
                                   return rmsOf (render (p, 0.4, { { 0.0, MidiMessage::noteOn (1, 60, (uint8) vel) } }).audio); };
        const float a = loud (30), b = loud (127);
        check (db (b) - db (a) > 6.0f, "MIDI velocity changes the level", String (db (b) - db (a), 1) + " dB between vel 30 and 127");
    }
    // ---- note pitch and pitch bend (TONE resonator makes the pitch measurable) ----------
    {
        auto hz = [] (int note, int bend)
        {
            ZujkaProcessor p; setPlain (p, ID::tone, 1.0f); setPlain (p, ID::cutoff, 20000.0f); setPlain (p, ID::bend, 2.0f);
            setPlain (p, ID::drift, 0.0f); setPlain (p, ID::warmth, 0.0f);
            auto r = render (p, 1.0, { { 0.0, MidiMessage::noteOn (1, note, (uint8) 100) }, { 0.0, MidiMessage::pitchWheel (1, bend) } });
            return estimateHz (r.audio, (int) (0.5 * SR), 8192);
        };
        const double f60 = hz (60, 8192), f72 = hz (72, 8192), fb = hz (60, 16383);
        check (std::abs (f72 / f60 - 2.0) < 0.02, "MIDI note number sets the pitch (octave)", String (f60, 1) + " Hz -> " + String (f72, 1) + " Hz");
        check (std::abs (fb / f60 - std::pow (2.0, 2.0 / 12.0)) < 0.01, "Pitch bend (+2 st range)", "ratio " + String (fb / f60, 4) + " (expected 1.1225)");
    }
    // ---- MIDI CC (default map CC74 -> cutoff) and channel filter -----------------------
    {
        ZujkaProcessor p;
        render (p, 0.05, { { 0.0, MidiMessage::controllerEvent (1, 74, 10) } });
        check (plain (p, ID::cutoff) < 200.0f, "MIDI CC74 moves CUTOFF", String (plain (p, ID::cutoff), 0) + " Hz");
        ZujkaProcessor q; setPlain (q, ID::midiInCh, 3);
        auto r1 = render (q, 0.3, { { 0.0, MidiMessage::noteOn (1, 60, (uint8) 100) } });
        auto r3 = render (q, 0.3, { { 0.0, MidiMessage::noteOn (3, 60, (uint8) 100) } });
        check (rmsOf (r1.audio) < 1.0e-7f && rmsOf (r3.audio) > 1.0e-3f, "MIDI IN channel 3: ignores ch 1, plays ch 3");
    }

    // ---- ARPEGGIATOR + MIDI OUT --------------------------------------------------------
    auto noteOns = [] (const MidiBuffer& b, std::vector<int>* pos = nullptr, int* ch = nullptr)
    {
        std::vector<int> n;
        for (const auto m : b) if (m.getMessage().isNoteOn()) { n.push_back (m.getMessage().getNoteNumber()); if (pos) pos->push_back (m.samplePosition); if (ch) *ch = m.getMessage().getChannel(); }
        return n;
    };
    auto balanced = [] (const MidiBuffer& b)
    {
        std::map<int, int> open;
        for (const auto m : b) { auto msg = m.getMessage(); const int k = msg.getChannel() * 128 + msg.getNoteNumber();
                                 if (msg.isNoteOn()) ++open[k]; else if (msg.isNoteOff()) --open[k]; }
        int bad = 0; for (auto& [k, v] : open) bad += std::abs (v);
        return bad;
    };
    auto arpRun = [] (int dir, int oct, EventList ev, double secs, FakeHost* host = nullptr)
    {
        ZujkaProcessor p;
        setPlain (p, ID::arpOn, 1); setPlain (p, ID::arpDir, (float) dir); setPlain (p, ID::arpOct, (float) oct);
        setPlain (p, ID::tempoSync, host != nullptr ? 1.0f : 0.0f); setPlain (p, ID::tempo, 120);
        if (host == nullptr) setPlain (p, ID::arpSync, 0);
        return render (p, secs, ev, host);
    };
    const EventList chord { { 0.0, MidiMessage::noteOn (1, 55, (uint8) 100) }, { 0.0, MidiMessage::noteOn (1, 48, (uint8) 90) },
                            { 0.0, MidiMessage::noteOn (1, 52, (uint8) 80) },
                            { 1.0, MidiMessage::noteOff (1, 55) }, { 1.0, MidiMessage::noteOff (1, 48) }, { 1.0, MidiMessage::noteOff (1, 52) } };
    {
        std::vector<int> pos;
        auto r = arpRun (0, 0, chord, 1.5);
        auto n = noteOns (r.outBuf, &pos);
        bool timing = n.size() >= 2;
        for (size_t i = 1; i < pos.size(); ++i) timing &= std::abs ((pos[i] - pos[i - 1]) - 6000) <= 1;
        String seq; for (int x : n) seq << x << " ";
        check ((n.size() == 8 || n.size() == 9) && n[0] == 48 && n[1] == 52 && n[2] == 55 && n[3] == 48, "ARP UP 1/16 @120 BPM: 48 52 55 48 ..., 8 notes in 1 s (+1 exactly on the release edge)", seq);
        check (timing, "ARP timing: exactly 6000 samples (1/16 @ 120 BPM) between notes, sample accurate");
        check (balanced (r.outBuf) == 0, "ARP: every MIDI OUT note-on has its note-off");
        check (rmsOf (r.audio) > 1.0e-3f, "ARP notes also play the internal synth");
    }
    {
        struct D { int dir, oct; std::vector<int> expect; const char* name; };
        const D tests[] = { { 1, 0, { 55, 52, 48, 55 }, "DOWN" }, { 2, 0, { 48, 52, 55, 52, 48, 52 }, "UP/DOWN" },
                            { 4, 0, { 55, 48, 52, 55 }, "AS PLAYED" }, { 5, 1, { 55, 67, 48, 60, 52, 64 }, "ORDER (2 oct)" },
                            { 0, 1, { 48, 52, 55, 60, 64, 67, 48 }, "UP (2 oct)" } };
        for (auto& t : tests)
        {
            auto n = noteOns (arpRun (t.dir, t.oct, chord, 1.0).outBuf);
            bool ok = n.size() >= t.expect.size();
            for (size_t i = 0; ok && i < t.expect.size(); ++i) ok = n[i] == t.expect[i];
            String seq; for (size_t i = 0; i < jmin (n.size(), (size_t) 8); ++i) seq << n[i] << " ";
            check (ok, String ("ARP ") + t.name, seq);
        }
        auto n = noteOns (arpRun (3, 1, chord, 1.0).outBuf);
        bool inSet = ! n.empty(); for (int x : n) inSet &= (x == 48 || x == 52 || x == 55 || x == 60 || x == 64 || x == 67);
        check (inSet, "ARP RANDOM: only notes of the chord / octaves");
    }
    {
        // HOLD: keeps playing after the keys are released
        ZujkaProcessor p; setPlain (p, ID::arpOn, 1); setPlain (p, ID::arpHold, 1); setPlain (p, ID::arpSync, 0); setPlain (p, ID::tempoSync, 0);
        auto r = render (p, 2.0, chord);
        std::vector<int> pos; noteOns (r.outBuf, &pos);
        const auto late = std::count_if (pos.begin(), pos.end(), [] (int s) { return s > (int) (1.2 * SR); });
        check (late >= 5, "ARP HOLD keeps the chord after key release", String ((int) late) + " notes after release");
    }
    {
        // SYNC with DAW: notes on the grid, tempo change, transport stop closes notes
        FakeHost host; host.playing = true; host.bpm = 120.0; host.ppq = 0.3;
        ZujkaProcessor p; setPlain (p, ID::arpOn, 1); setPlain (p, ID::tempoSync, 1);
        EventList held { { 0.0, MidiMessage::noteOn (1, 48, (uint8) 100) }, { 0.0, MidiMessage::noteOn (1, 55, (uint8) 100) } };
        double ppqAt0 = host.ppq;
        std::vector<double> ppqOfBlock;
        auto r = render (p, 3.0, held, &host, [&] (int pos, double sec)
        {
            if (sec >= 1.5 && host.bpm < 130.0) host.bpm = 150.0;           // tempo change in the DAW
            if (sec >= 2.5) host.playing = false;                            // DAW stops
            (void) pos;
        });
        std::vector<int> pos; auto n = noteOns (r.outBuf, &pos);
        // first 1.5 s at 120 BPM: step = 0.25 beat -> ppq of each note on the 1/16 grid
        bool grid = ! pos.empty();
        for (int s : pos) if (s < (int) (1.5 * SR)) { const double q = ppqAt0 + s / SR * 2.0; grid &= std::abs (q * 4.0 - std::round (q * 4.0)) < 0.002; }
        int before = 0, after = 0;
        for (int s : pos) { if (s < (int) (1.5 * SR)) ++before; else if (s < (int) (2.5 * SR)) ++after; }
        check (grid, "ARP SYNC: every note starts exactly on the DAW 1/16 grid");
        check (std::abs (before - 11) <= 1 && std::abs (after - 10) <= 1, "ARP follows a DAW tempo change (120 -> 150 BPM)",
               String (before) + " notes in 1.5 s @120, " + String (after) + " in 1 s @150");
        // every note sounding just before the stop gets its note-off at the stop position
        const int stopPos = (int) std::ceil (2.5 * SR / BLOCK) * BLOCK;
        std::map<int, int> open; int offsAtStop = 0;
        for (const auto m : r.outBuf)
        {
            auto msg = m.getMessage();
            if (m.samplePosition < stopPos) { if (msg.isNoteOn()) ++open[msg.getNoteNumber()]; else if (msg.isNoteOff()) --open[msg.getNoteNumber()]; }
            else if (m.samplePosition == stopPos && msg.isNoteOff()) ++offsAtStop;
        }
        int openBefore = 0; for (auto& [k, v] : open) openBefore += v;
        const int openAtStop = openBefore - offsAtStop;
        check (openBefore > 0 && openAtStop <= 0, "ARP: transport stop sends note-offs for all sounding notes", String (openBefore) + " open -> " + String (offsAtStop) + " note-offs at the stop");
    }
    {
        // MIDI OUT channel + 16-step sequencer and autopilot also send notes
        ZujkaProcessor p; setPlain (p, ID::arpOn, 1); setPlain (p, ID::midiOutCh, 9); setPlain (p, ID::arpSync, 0); setPlain (p, ID::tempoSync, 0);
        int ch = 0; noteOns (render (p, 0.5, chord).outBuf, nullptr, &ch);
        check (ch == 10, "MIDI OUT channel 10", "channel " + String (ch));
        ZujkaProcessor s; setPlain (s, ID::stOn, 1); setPlain (s, ID::tempoSync, 0);
        auto rs = render (s, 2.0, {});
        check (noteOns (rs.outBuf).size() == 8 && balanced (rs.outBuf) <= 1, "16-step SEQUENCER notes go to MIDI OUT (default pattern: 8 of 16 steps on)", String ((int) noteOns (rs.outBuf).size()) + " notes in 2 s");
        ZujkaProcessor off; setPlain (off, ID::arpOn, 1); setPlain (off, ID::midiOut, 0); setPlain (off, ID::arpSync, 0); setPlain (off, ID::tempoSync, 0);
        check (render (off, 0.5, chord).outBuf.isEmpty(), "MIDI OUT off: nothing is sent");
    }
    {
        // stress: random notes, switching arp/hold/seq/autopilot/channel/midi out; at the end everything must be closed
        ZujkaProcessor p; setPlain (p, ID::tempoSync, 0);
        Random r (99);
        EventList ev;
        for (int i = 0; i < 1500; ++i)
        {
            const double t = r.nextDouble() * 18.0; const int note = 36 + r.nextInt (36);
            ev.push_back ({ t, MidiMessage::noteOn (1, note, (uint8) (1 + r.nextInt (127))) });
            ev.push_back ({ t + r.nextDouble() * 0.8, MidiMessage::noteOff (1, note) });
        }
        for (int n = 0; n < 128; ++n) ev.push_back ({ 18.9, MidiMessage::noteOff (1, n) });
        auto res = render (p, 25.0, ev, nullptr, [&] (int, double sec)
        {
            if (sec > 19.0) { for (auto id : { ID::arpOn, ID::arpHold, ID::stOn, ID::autopilot }) setPlain (p, id, 0); return; }
            if (r.nextFloat() < 0.01f) setPlain (p, ID::arpOn, (float) r.nextInt (2));
            if (r.nextFloat() < 0.01f) setPlain (p, ID::arpHold, (float) r.nextInt (2));
            if (r.nextFloat() < 0.005f) setPlain (p, ID::stOn, (float) r.nextInt (2));
            if (r.nextFloat() < 0.005f) setPlain (p, ID::autopilot, (float) r.nextInt (2));
            if (r.nextFloat() < 0.004f) setPlain (p, ID::midiOutCh, (float) r.nextInt (16));
            if (r.nextFloat() < 0.003f) setPlain (p, ID::midiOut, (float) r.nextInt (2));
            if (r.nextFloat() < 0.01f) setPlain (p, ID::arpDir, (float) r.nextInt (6));
        });
        check (balanced (res.outBuf) == 0, "STRESS 25 s (3000 random notes, switching ARP/HOLD/SEQ/AUTOPILOT/MIDI OUT/channel): no stuck MIDI notes",
               String (noteOns (res.outBuf).size()) + " notes sent");
        check (res.finite && db (rmsOf (res.audio, (int) (23.0 * SR), (int) (2.0 * SR))) < -90.0f, "STRESS: voices silent at the end (no stuck voices)",
               String (db (rmsOf (res.audio, (int) (23.0 * SR), (int) (2.0 * SR))), 1) + " dB");
        AudioBuffer<float> b (2, BLOCK); MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
        setPlain (p, ID::arpOn, 1); setPlain (p, ID::arpSync, 0); p.processBlock (b, m);
        for (int i = 0; i < 100; ++i) { MidiBuffer e; p.processBlock (b, e); }
        MidiBuffer byp; p.processBlockBypassed (b, byp);
        int offs = 0; for (const auto x : byp) offs += x.getMessage().isNoteOff() ? 1 : 0;
        check (offs >= 1, "BYPASS closes the notes that were sent out");
    }

    // ---- AUTOPILOT: real self-oscillation -------------------------------------------------
    {
        auto selfOsc = [] (float fb)
        {
            ZujkaProcessor p;
            for (int i = 0; i < 8; ++i) setPlain (p, ID::mute (i), 1);     // no sound source at all
            setPlain (p, ID::autopilot, 1); setPlain (p, ID::apEvents, 0); setPlain (p, ID::apFeedback, fb);
            auto r = render (p, 4.0, {});
            return std::make_pair (db (rmsOf (r.audio, (int) (3.0 * SR), (int) SR)), r.audio.getMagnitude (0, r.audio.getNumSamples()));
        };
        const auto lo = selfOsc (0.15f), hi = selfOsc (0.8f), mx = selfOsc (1.0f);
        check (lo.first < -70.0f && hi.first > -40.0f, "AUTOPILOT self-oscillation: no input, the loop oscillates by itself above the threshold",
               "feedback 0.15: " + String (lo.first, 1) + " dB, feedback 0.80: " + String (hi.first, 1) + " dB");
        check (mx.second <= 1.0f && mx.first > -40.0f && mx.first < -3.0f, "AUTOPILOT max feedback stays controlled (AGC + saturation)", "rms " + String (mx.first, 1) + " dB, peak " + String (db (mx.second), 2) + " dBFS");

        // dial movement, manual override, immediate off
        ZujkaProcessor p; setPlain (p, ID::autopilot, 1); setPlain (p, ID::apEvents, 0); setPlain (p, ID::scan, 3.5f);
        setPlain (p, ID::apSpeed, 0.5f);
        float mn = 9, mxp = -9, heldDev = 0; bool heldPhase = false;
        auto r = render (p, 12.0, {}, nullptr, [&] (int, double sec)
        {
            const float pos = p.displayScan.load();
            if (sec > 1.0 && sec < 8.0) { mn = jmin (mn, pos); mxp = jmax (mxp, pos); }
            p.dialHeld = sec >= 8.0 && sec < 10.0;
            if (sec > 8.6 && sec < 10.0) { heldPhase = true; heldDev = jmax (heldDev, std::abs (pos - 3.5f)); }
            if (sec >= 10.0) setPlain (p, ID::autopilot, 0);
        });
        check (mxp - mn > 1.5f, "AUTOPILOT moves the big dial (real DSP position)", "range " + String (mn + 1, 2) + " .. " + String (mxp + 1, 2));
        check (heldPhase && heldDev < 0.05f, "Mouse holding the dial overrides AUTOPILOT at once", "max deviation " + String (heldDev, 3));
        const float offLevel = db (rmsOf (r.audio, (int) (10.06 * SR), (int) (0.05 * SR)));
        const float onLevel = db (rmsOf (r.audio, (int) (9.0 * SR), (int) (0.5 * SR)));
        check (r.finite, "AUTOPILOT 12 s: no NaN/Inf");
        (void) offLevel; (void) onLevel;
        // switching off: loop fades out within ~60 ms
        ZujkaProcessor q;
        for (int i = 0; i < 8; ++i) setPlain (q, ID::mute (i), 1);
        setPlain (q, ID::autopilot, 1); setPlain (q, ID::apEvents, 0); setPlain (q, ID::apFeedback, 0.8f);
        auto r2 = render (q, 4.0, {}, nullptr, [&] (int, double sec) { if (sec >= 3.0) setPlain (q, ID::autopilot, 0); });
        const float after = db (rmsOf (r2.audio, (int) (3.08 * SR), (int) (0.1 * SR)));
        check (after < -60.0f, "AUTOPILOT off stops the self-oscillation immediately", String (after, 1) + " dB 80 ms after OFF");
    }

    // ---- RANDOM: one press = one stable configuration, savable as preset -----------------
    {
        ZujkaProcessor p;
        par (p, ID::randomMode)->setValueNotifyingHost (1.0f); par (p, ID::randomMode)->setValueNotifyingHost (0.0f);
        p.processMessageThreadTasks();
        std::vector<float> snap; for (auto* x : p.getParameters()) snap.push_back (x->getValue());
        render (p, 10.0, {});
        for (int i = 0; i < 50; ++i) p.processMessageThreadTasks();
        int drift = 0, k = 0; for (auto* x : p.getParameters()) drift += std::abs (x->getValue() - snap[(size_t) k++]) > 1.0e-6f ? 1 : 0;
        check (drift == 0, "RANDOM result stays (no re-randomising during 10 s of playback)");
        const bool factoryPick = ! p.presetModified.load() && p.getProgramName (p.getCurrentProgram()) == p.getPresetName();
        check ((p.presetModified.load() && p.getPresetName() == "RANDOM") || factoryPick,
               "RANDOM shows what it made: 'RANDOM *' (new settings) or the factory preset it picked", p.getPresetName());
        const String name = "__zujka_validation__";
        check (p.saveUserPreset (name), "SAVE: random configuration written as user preset");
        ZujkaProcessor q;
        const auto file = ZujkaProcessor::getUserPresetFolder().getChildFile (name + ".zujka");
        q.loadUserPreset (file);
        int diff = 0; k = 0;
        for (auto* x : q.getParameters())
        {
            auto* rp = dynamic_cast<RangedAudioParameter*> (x);
            if (rp->getParameterID() != ID::randomMode) diff += std::abs (x->getValue() - snap[(size_t) k] ) > 1.0e-4f ? 1 : 0;
            ++k;
        }
        check (diff == 0 && q.getPresetName() == name, "User preset reload restores exactly the same values", String (diff) + " differences");
        par (q, ID::cutoff)->setValueNotifyingHost (0.1f);
        check (q.presetModified.load() && std::abs (par (q, ID::cutoff)->getValue() - 0.1f) < 1.0e-6f, "Restored preset can be edited further");
        file.deleteFile();
    }

    // ---- presets and modes work on the first click -------------------------------------
    {
        ZujkaProcessor p;
        std::unique_ptr<AudioProcessorEditor> eb (p.createEditor());
        auto* e = dynamic_cast<ZujkaEditor*> (eb.get());
        int bad = 0;
        for (int i = 0; i < p.getNumPrograms(); ++i)
        {
            e->selectPresetItem (i + 1);
            const auto& fp = factoryPresets()[(size_t) i];
            for (auto* x : p.getParameters())
            {
                auto* rp = dynamic_cast<RangedAudioParameter*> (x);
                const String id = rp->getParameterID();
                if (id.startsWith ("st") || id.startsWith ("arp") || id.startsWith ("midi") || id == ID::autopilot || id == ID::randomMode
                    || id == ID::level || id == ID::outGain || id == ID::tempo || id == ID::tempoSync) continue;
                float expect = rp->getDefaultValue();
                for (auto& [k, v] : fp.values) if (id == k) expect = rp->convertTo0to1 (v);
                bad += std::abs (rp->getValue() - expect) > 1.0e-4f ? 1 : 0;
            }
        }
        check (bad == 0, "Every factory preset is fully loaded with ONE selection (no old values left)", String (bad) + " wrong values");

        // the old 'click twice' case: RANDOM, then choose the same preset again
        e->selectPresetItem (4);
        for (int i = 0; i < 20 && ! p.presetModified.load(); ++i) p.randomStep();   // until it made new settings
        e->tick();
        const bool star = e->getPresetText().endsWith ("*");
        e->selectPresetItem (4);
        bool restored = true;
        for (auto& [k, v] : factoryPresets()[3].values) restored &= std::abs (plain (p, k) - v) < 1.0e-3f;
        check (star && restored, "After RANDOM the same preset loads again on the first click", e->getPresetText());

        // modes: one click on AUTOPILOT / SEQUENCER / ARP, DSP reacts in the next block
        auto click = [&] (const String& id) { if (auto* t = dynamic_cast<ToggleButton*> (e->getControlFor (id))) t->setToggleState (! t->getToggleState(), sendNotificationSync); };
        p.setPlayConfigDetails (0, 2, SR, BLOCK); p.prepareToPlay (SR, BLOCK);
        AudioBuffer<float> b (2, BLOCK);
        click (ID::autopilot); { MidiBuffer m; p.processBlock (b, m); }
        const bool apOk = p.displayAutopilot.load();
        click (ID::stOn); { MidiBuffer m; p.processBlock (b, m); }
        const bool stOk = p.displayStep.load() >= 0;
        click (ID::autopilot); click (ID::stOn); click (ID::arpOn);
        { MidiBuffer m; m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0); p.processBlock (b, m); for (int i = 0; i < 40; ++i) { MidiBuffer x; p.processBlock (b, x); } }
        const bool arpOk = p.displayArpNote.load() == 60;
        check (apOk && stOk && arpOk, "AUTOPILOT / SEQUENCER / ARP switch on with ONE click (DSP state checked)");

        // tempo entry: double-click box, type, ENTER / ESC / invalid / out of range
        auto& bb = e->getBpmBox();
        par (p, ID::tempoSync)->setValueNotifyingHost (1.0f);
        bb.testType ("97.5", true);
        const bool t1 = std::abs (plain (p, ID::tempo) - 97.5f) < 0.01f && plain (p, ID::tempoSync) < 0.5f;
        bb.testType ("80", false);
        const bool t2 = std::abs (plain (p, ID::tempo) - 97.5f) < 0.01f;
        bb.testType ("abc", true); const bool stillOpen = bb.isEditing(); bb.testType ("", false);
        const bool t3 = stillOpen && std::abs (plain (p, ID::tempo) - 97.5f) < 0.01f;
        bb.testType ("999", true);
        const bool t4 = std::abs (plain (p, ID::tempo) - 300.0f) < 0.01f;
        check (t1, "Tempo entry: typed 97.5 + ENTER sets the tempo (SYNC goes off so it is used)");
        check (t2, "Tempo entry: ESC cancels");
        check (t3, "Tempo entry: invalid text is refused (box stays open, tempo unchanged)");
        check (t4, "Tempo entry: 999 is limited to the valid range (300 BPM)");

        // MIDI LEARN button: click control in learn mode, move a CC
        e->setLearnMode (true);
        auto* cut = e->getControlFor (ID::cutoff)->getParentComponent();
        e->learnClick (cut->getBounds().getCentre(), false);
        const bool target = p.getLearningParamID() == ID::cutoff;
        { MidiBuffer m; m.addEvent (MidiMessage::controllerEvent (1, 41, 64), 0); p.processBlock (b, m); }
        e->setLearnMode (false);
        check (target && p.getMidiCCFor (ID::cutoff) == 41, "MIDI LEARN button: click CUTOFF, move CC 41 -> assigned");
        MemoryBlock mb; p.getStateInformation (mb);
        ZujkaProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
        check (q.getMidiCCFor (ID::cutoff) == 41, "MIDI learn assignments are saved and restored with the project");

        // GUI snapshots
        for (auto shot : { 0, 1, 2 })
        {
            e->setLearnMode (shot == 2);
            e->getStepPanel()->setVisible (shot == 1);
            e->tick();
            auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
            FileOutputStream os (outDir.getChildFile (shot == 0 ? "gui.png" : shot == 1 ? "gui_seq.png" : "gui_learn.png"));
            os.setPosition (0); os.truncate();
            PNGImageFormat().writeImageToStream (img, os);
        }
    }

    // ---- tempo: free clock accuracy and DAW sync without drift --------------------------
    {
        ZujkaProcessor p; setPlain (p, ID::stOn, 1); setPlain (p, ID::tempoSync, 0); setPlain (p, ID::tempo, 120);
        int changes = 0, last = -2;
        render (p, 60.0, {}, nullptr, [&] (int, double) { const int s = p.displayStep.load(); if (s != last) { ++changes; last = s; } });
        check (std::abs (changes - 480) <= 1, "Own tempo 120 BPM: 480 sixteenth steps in 60 s", String (changes));

        FakeHost host; host.playing = true; host.bpm = 133.0; host.ppq = 0.0;
        ZujkaProcessor s; setPlain (s, ID::stOn, 1); setPlain (s, ID::tempoSync, 1);
        int wrong = 0;
        render (s, 60.0, {}, &host, [&] (int, double sec)
        {
            if (sec > 0.01)
            {
                // engine step must equal floor(ppq * 4) of the previous block end (16 steps per bar)
                const long long expect = (long long) std::floor ((host.ppq - BLOCK / SR * host.bpm / 60.0) * 4.0 + 1.0e-9);
                if (s.displayStep.load() != (int) (expect % 16) && s.displayStep.load() != (int) ((expect + 1) % 16)) ++wrong;
            }
            if (sec > 30.0) host.bpm = 97.0;
        });
        check (wrong == 0, "SYNC to DAW (133 -> 97 BPM, 60 s): sequencer position equals the DAW position, no drift", String (wrong) + " mismatching blocks");
    }

    // ---- long playback, CPU ---------------------------------------------------------------
    {
        ZujkaProcessor p; setPlain (p, ID::autopilot, 1); setPlain (p, ID::stOn, 1); setPlain (p, ID::tempoSync, 0);
        int presses = 0;
        auto r = render (p, 300.0, {}, nullptr, [&] (int pos, double)
        {
            if (pos % (int) (10 * SR) < BLOCK) { par (p, ID::randomMode)->setValueNotifyingHost (1); par (p, ID::randomMode)->setValueNotifyingHost (0); p.processMessageThreadTasks(); ++presses; }
        });
        check (r.finite && r.audio.getMagnitude (0, r.audio.getNumSamples()) <= 1.0f, "5 minutes AUTOPILOT + SEQUENCER + 30x RANDOM: stable, no NaN, never above 0 dBFS",
               "peak " + String (db (r.audio.getMagnitude (0, r.audio.getNumSamples())), 2) + " dBFS, CPU " + String (r.cpu, 2) + " % of one core");
        ZujkaProcessor full; setPlain (full, ID::polyMode, 1); setPlain (full, ID::voices, 3); setPlain (full, ID::autopilot, 1);
        setPlain (full, ID::tone, 0.5f);
        EventList four; for (int n : { 48, 55, 60, 64 }) four.push_back ({ 0.0, MidiMessage::noteOn (1, n, (uint8) 100) });
        auto rf = render (full, 10.0, four);
        check (rf.cpu < 15.0f, "CPU: 4 voices + self-oscillation + all effects", String (rf.cpu, 2) + " % of one core (48 kHz)");
    }

    // ---- write report ------------------------------------------------------------------------
    StringArray md;
    md.add ("# ZUJKA SINT - validation report");
    md.add ("");
    md.add ("Generated by `tools/Validate.cpp` (" + Time::getCurrentTime().formatted ("%Y-%m-%d") + ", Linux x64, 48 kHz, block 128).");
    md.add ("Every row was really executed. GUI: the control was moved by code (and by simulated mouse for the step");
    md.add ("rows and RANDOM) and the parameter was checked, then the parameter was set and the control was checked.");
    md.add ("DSP: two renders that differ only in this parameter (other settings in a context where it must matter);");
    md.add ("the difference of the output is shown. DAW automation: host-visible, automatable parameter, the renders use");
    md.add ("the host automation path (`setValue` + listener notification, as the VST3/AU wrappers do). MIDI learn: learn + CC 20 = 127 / 0 moves it to max / min.");
    md.add ("State: all parameters random -> saved -> loaded into a new instance -> compared.");
    md.add ("");
    md.add ("**Parameters: " + String (rows) + ", failed: " + String (rowFails) + "**");
    md.add ("");
    md.addArray (table);
    md.add ("");
    md.add ("## Functional tests");
    md.add ("");
    md.add ("| Result | Test | Measured |");
    md.add ("|---|---|---|");
    for (auto& l : report)
    {
        auto parts = StringArray::fromTokens (l, "|", "");
        md.add ("| " + parts[0].trim() + " | " + parts[1].trim() + " | " + (parts.size() > 2 ? parts[2].trim() : String()) + " |");
    }
    outDir.getChildFile ("VALIDATION.md").replaceWithText (md.joinIntoString ("\n") + "\n");

    std::printf ("\n%d parameters, %d failed rows; %d failures in total\n", rows, rowFails, failures);
    std::printf ("%s\n", failures == 0 ? "ALL OK" : "PROBLEMS");
    return failures == 0 ? 0 : 1;
}
