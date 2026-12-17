#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

using namespace juce;

ZujkaProcessor::ZujkaProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ZUJKA", createParameterLayout())
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
            paramList.add (rp);

    auto raw = [this] (const juce::String& id) { auto* v = apvts.getRawParameterValue (id); jassert (v != nullptr); return v; };
    P.level = raw (ID::level);       P.pitch = raw (ID::pitch);         P.outGain = raw (ID::outGain);
    P.trigger = raw (ID::trigger);   P.autopilot = raw (ID::autopilot); P.randomMode = raw (ID::randomMode);
    P.stOn = raw (ID::stOn);         P.tempoSync = raw (ID::tempoSync); P.tempo = raw (ID::tempo);
    P.stRate = raw (ID::stRate);     P.stSteps = raw (ID::stSteps);     P.stSwing = raw (ID::stSwing);
    for (int i = 0; i < 16; ++i)
    {
        stGateP[(size_t) i]  = raw (ID::stGate (i));
        stVolP[(size_t) i]   = raw (ID::stVol (i));
        stPitchP[(size_t) i] = raw (ID::stPitch (i));
        stDurP[(size_t) i]   = raw (ID::stDur (i));
    }
    P.sync = raw (ID::sync);
    P.attack = raw (ID::attack);     P.decay = raw (ID::decay);         P.sustain = raw (ID::sustain);
    P.release = raw (ID::release);
    P.bank = raw (ID::bank);         P.scan = raw (ID::scan);
    P.seqOn = raw (ID::seqOn);       P.seqRate = raw (ID::seqRate);     P.seqDiv = raw (ID::seqDiv);
    P.seqMode = raw (ID::seqMode);   P.seqGlide = raw (ID::seqGlide);   P.fuzzy = raw (ID::fuzzy);
    P.tripSpeed = raw (ID::tripSpeed); P.tripFuzzy = raw (ID::tripFuzzy); P.tripCut = raw (ID::tripCut);
    P.tripRes = raw (ID::tripRes);   P.tripMode = raw (ID::tripMode);
    P.fType = raw (ID::fType);       P.cutoff = raw (ID::cutoff);       P.reso = raw (ID::reso);
    P.fDrive = raw (ID::fDrive);     P.tone = raw (ID::tone);
    P.bits = raw (ID::bits);         P.downs = raw (ID::downs);         P.crushMix = raw (ID::crushMix);
    P.clip = raw (ID::clip);
    P.polyMode = raw (ID::polyMode); P.voices = raw (ID::voices);       P.glide = raw (ID::glide);
    P.bend = raw (ID::bend);         P.velo = raw (ID::velo);           P.drift = raw (ID::drift);
    P.midiPitch = raw (ID::midiPitch); P.midiCut = raw (ID::midiCut);
    P.warmth = raw (ID::warmth);     P.width = raw (ID::width);
    P.apDepth = raw (ID::apDepth);   P.apSpeed = raw (ID::apSpeed);     P.apFeedback = raw (ID::apFeedback);
    P.apEvents = raw (ID::apEvents);
    P.arpOn = raw (ID::arpOn);       P.arpRate = raw (ID::arpRate);     P.arpOct = raw (ID::arpOct);
    P.arpGate = raw (ID::arpGate);   P.arpSwing = raw (ID::arpSwing);   P.arpDir = raw (ID::arpDir);
    P.arpLen = raw (ID::arpLen);     P.arpVel = raw (ID::arpVel);       P.arpHold = raw (ID::arpHold);
    P.arpSync = raw (ID::arpSync);
    P.midiInCh = raw (ID::midiInCh); P.midiOut = raw (ID::midiOut);     P.midiOutCh = raw (ID::midiOutCh);
    for (int i = 0; i < 8; ++i) muteP[(size_t) i] = raw (ID::mute (i));

    for (auto& c : ccMap) c.store (-1);
    lastCCValue.fill (-1);
    noteStack.reserve (256);                  // never allocates on the audio thread
    outMidi.ensureSize (8192);

    // sensible default controller assignments (can be re-learned / cleared)
    auto indexOf = [this] (const char* id)
    {
        for (int i = 0; i < paramList.size(); ++i)
            if (paramList[i]->getParameterID() == id) return i;
        return -1;
    };
    ccMap[1].store (indexOf (ID::scan));      // mod wheel   -> big dial
    ccMap[74].store (indexOf (ID::cutoff));   // brightness  -> cutoff
    ccMap[71].store (indexOf (ID::reso));     // timbre      -> resonance

    // parameters that do not make a preset "modified" (performance / routing switches)
    const auto& all = getParameters();
    ignoreForModified.assign ((size_t) all.size(), false);
    for (auto* p : all)
    {
        auto* rp = dynamic_cast<RangedAudioParameter*> (p);
        const String id = rp != nullptr ? rp->getParameterID() : String();
        const bool perf = id == ID::autopilot || id == ID::randomMode || id == ID::level || id == ID::outGain
                       || id == ID::tempo || id == ID::tempoSync || id.startsWith ("st") || id.startsWith ("arp")
                       || id.startsWith ("midi") || id == ID::trigger;
        ignoreForModified[(size_t) p->getParameterIndex()] = perf;
        if (id == ID::randomMode) randomParamIndex = p->getParameterIndex();
        p->addListener (this);
    }

    startTimerHz (20);   // RANDOM is applied on the message thread
}

ZujkaProcessor::~ZujkaProcessor()
{
    stopTimer();
    for (auto* p : getParameters()) p->removeListener (this);
}

bool ZujkaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == AudioChannelSet::stereo() || out == AudioChannelSet::mono();
}

void ZujkaProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    ctlRate = (float) (sr / chunk);

    // 2x oversampling around the voice engine + saturation keeps the analogue
    // nonlinearities clean without spending CPU on higher factors.
    oversampler = std::make_unique<dsp::Oversampling<float>> (
        2, 1, dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampler->initProcessing ((size_t) chunk);

    const float osRate = (float) (sr * 2.0);
    for (int i = 0; i < maxPolyVoices; ++i) voices[(size_t) i].prepare (osRate, i);
    drone.prepare (osRate, 7);
    static const float pans[] = { -0.30f, 0.30f, -0.12f, 0.12f };
    for (int i = 0; i < maxPolyVoices; ++i) voices[(size_t) i].pan = pans[i];

    trip.prepare (0xC0FFEEu, ctlRate);
    fuzzW.prepare (7.0f, ctlRate, 0xF00Du);
    warmth.prepare (osRate);
    warmth.reset();
    selfOsc.prepare (osRate, 0x5E1F05Cu);
    crusher.reset();
    widthFx.reset();
    rng.seed (0x5EEDu);

    work.setSize (2, jmax (samplesPerBlock, chunk), false, true, true);
    levelSm.reset (sr, 0.03);
    outSm.reset (sr, 0.03);
    levelSm.setCurrentAndTargetValue (Decibels::decibelsToGain (P.level->load(), -60.0f));
    outSm.setCurrentAndTargetValue (Decibels::decibelsToGain (P.outGain->load()));

    scanSmooth = seqPos = effectivePos = P.scan->load();
    noteStack.clear();
    std::fill (std::begin (keyDown), std::end (keyDown), false);
    for (auto* arr : { &stNotes, &apNotes }) for (auto& a : *arr) a.note = -1;
    for (auto& a : arpNotes) a.note = -1;
    outCount.fill (0);
    arpNumKeys = arpPhysCount = 0;
    std::fill (std::begin (arpPhysHeld), std::end (arpPhysHeld), false);
    arpPatLen = 0; arpPatDirty = true; arpWasOn = false;
    apOn = false; apOnFade = 0.0f; apOffset = 0.0f; apT1 = apT2 = 1.0f;
    apL1a = apL1b = apL2a = apL2b = apMotion = 0.0f; apHoldFade = 1.0f;
    stRunning = false; droneOn = false; lastPolyMode = -1;
    setLatencySamples (0);
}

// =============================================================================
//  MIDI
// =============================================================================
int ZujkaProcessor::findVoiceFor (int note)
{
    const int n = (int) P.voices->load() + 1;
    for (int i = 0; i < n; ++i)                       // same note already sounding -> reuse
        if (voices[(size_t) i].isActive() && voices[(size_t) i].getNote() == note) return i;
    for (int i = 0; i < n; ++i)                       // free voice
        if (! voices[(size_t) i].isActive()) return i;

    int best = -1; float bestLevel = 2.0f;            // quietest released voice
    for (int i = 0; i < n; ++i)
        if (! voices[(size_t) i].isGateOn() && voices[(size_t) i].getLevel() < bestLevel)
        { best = i; bestLevel = voices[(size_t) i].getLevel(); }
    if (best >= 0) return best;

    uint32_t oldest = UINT32_MAX;                     // steal the oldest
    for (int i = 0; i < n; ++i)
        if (voiceOrder[(size_t) i] < oldest) { oldest = voiceOrder[(size_t) i]; best = i; }
    return jmax (0, best);
}

// keyDown[] is only for keys of the MIDI keyboard (set in handleMidi), never for
// generated notes – otherwise their note-offs would be ignored.
void ZujkaProcessor::noteOn (int note, float vel)
{
    const bool glideOn = P.glide->load() > 0.0005f;
    const float semis = (float) note - 60.0f;

    if ((int) P.polyMode->load() == 0)                 // MONO, legato
    {
        noteStack.erase (std::remove (noteStack.begin(), noteStack.end(), note), noteStack.end());
        noteStack.push_back (note);
        auto& v = voices[0];
        const bool legato = v.isGateOn();
        v.noteOn (note, vel, legato, glideOn ? (v.isActive() ? v.currentSemis() : lastNoteSemis) : semis);
    }
    else
    {
        const int i = findVoiceFor (note);
        voiceOrder[(size_t) i] = ++noteCounter;
        voices[(size_t) i].noteOn (note, vel, false, glideOn ? lastNoteSemis : semis);
    }
    lastNoteSemis = semis;
}

void ZujkaProcessor::noteOff (int note)
{
    if (sustain && keyDown[note]) return;

    if ((int) P.polyMode->load() == 0)
    {
        const bool wasTop = ! noteStack.empty() && noteStack.back() == note;
        noteStack.erase (std::remove (noteStack.begin(), noteStack.end(), note), noteStack.end());
        auto& v = voices[0];
        if (noteStack.empty())
            v.noteOff();
        else if (wasTop)                              // fall back to previous held key
        {
            const int prev = noteStack.back();
            v.noteOn (prev, 0.8f, true, v.currentSemis());
            lastNoteSemis = (float) prev - 60.0f;
        }
    }
    else
    {
        for (auto& v : voices)
            if (v.isGateOn() && v.getNote() == note) v.noteOff();
    }
}

void ZujkaProcessor::allNotesOff (bool hard)
{
    noteStack.clear();
    std::fill (std::begin (keyDown), std::end (keyDown), false);
    for (auto& v : voices) { if (hard) v.kill(); else v.noteOff(); }
}

void ZujkaProcessor::applyCC (int cc, int value)
{
    const int target = learnTarget.load();
    if (target >= 0)
    {
        for (auto& c : ccMap) if (c.load() == target) c.store (-1);
        ccMap[(size_t) cc].store (target);
        learnTarget.store (-1);
    }

    const int idx = ccMap[(size_t) cc].load();
    if (idx < 0 || idx >= paramList.size()) return;
    if (lastCCValue[(size_t) cc] == value) return;
    lastCCValue[(size_t) cc] = value;

    auto* p = paramList[idx];
    p->setValueNotifyingHost ((float) value / 127.0f);
}

void ZujkaProcessor::handleMidi (const MidiMessage& m)
{
    // MIDI IN channel filter (OMNI = everything)
    const int inCh = (int) P.midiInCh->load();
    if (inCh > 0 && m.getChannel() > 0 && m.getChannel() != inCh) return;

    const bool arp = P.arpOn->load() > 0.5f;
    if (m.isNoteOn())
    {
        midiInFlash.fetch_add (1);
        if (arp) arpKeyOn (m.getNoteNumber(), m.getFloatVelocity());
        else   { keyDown[m.getNoteNumber()] = true; noteOn (m.getNoteNumber(), m.getFloatVelocity()); }
    }
    else if (m.isNoteOff())
    {
        const int nn = m.getNoteNumber();
        if (arpPhysHeld[nn]) arpKeyOff (nn);
        else if (keyDown[nn])
        {
            keyDown[nn] = false;
            if (! sustain && ! isGenerated (nn)) noteOff (nn);
        }
    }
    else if (m.isPitchWheel())        bendNorm = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
    else if (m.isChannelPressure())   pressure = (float) m.getChannelPressureValue() / 127.0f;
    else if (m.isAftertouch())        pressure = (float) m.getAfterTouchValue() / 127.0f;
    else if (m.isAllNotesOff())       { allNotesOff (false); arpNumKeys = arpPhysCount = 0; std::fill (std::begin (arpPhysHeld), std::end (arpPhysHeld), false); arpPatDirty = true; }
    else if (m.isAllSoundOff())       { allNotesOff (true);  arpNumKeys = arpPhysCount = 0; std::fill (std::begin (arpPhysHeld), std::end (arpPhysHeld), false); arpPatDirty = true; }
    else if (m.isSustainPedalOn())    sustain = true;
    else if (m.isSustainPedalOff())
    {
        sustain = false;
        for (int n = 0; n < 128; ++n)
            if (! keyDown[n] && ! isGenerated (n)) noteOff (n);
    }
    else if (m.isController())        applyCC (m.getControllerNumber(), m.getControllerValue());
}

// =============================================================================
//  Generated notes (ARP, 16-step SEQUENCER, AUTOPILOT events):
//  they play the internal voices AND go out as real MIDI events (MIDI OUT).
// =============================================================================
bool ZujkaProcessor::isGenerated (int note) const
{
    for (auto& a : stNotes)  if (a.note == note) return true;
    for (auto& a : apNotes)  if (a.note == note) return true;
    for (auto& a : arpNotes) if (a.note == note) return true;
    return false;
}

void ZujkaProcessor::genOn (int note, float vel, int offset)
{
    noteOn (note, vel);
    if (P.midiOut->load() > 0.5f)
    {
        const int ch = (int) P.midiOutCh->load() + 1;
        const int at = chunkStart + jlimit (0, jmax (0, chunkLen - 1), offset);
        outMidi.addEvent (MidiMessage::noteOn (ch, note, (uint8) jlimit (1, 127, (int) std::lround (vel * 127.0f))), at);
        ++outCount[(size_t) note];
        outChan[(size_t) note] = ch;
        midiOutFlash.fetch_add (1);
    }
}

// The caller has already removed the note from its own list.
void ZujkaProcessor::genOff (int note, int offset)
{
    if (! keyDown[note] && ! isGenerated (note)) noteOff (note);
    if (outCount[(size_t) note] > 0)
    {
        const int at = chunkStart + jlimit (0, jmax (0, chunkLen - 1), offset);
        outMidi.addEvent (MidiMessage::noteOff (outChan[(size_t) note], note), at);
        --outCount[(size_t) note];
    }
}

// Note-offs for everything that was sent out: no stuck notes in the DAW.
void ZujkaProcessor::flushMidiOut (int offset)
{
    for (int n = 0; n < 128; ++n)
        while (outCount[(size_t) n] > 0)
        {
            outMidi.addEvent (MidiMessage::noteOff (outChan[(size_t) n], n), jmax (0, offset));
            --outCount[(size_t) n];
        }
}

// =============================================================================
//  ARPEGGIATOR
// =============================================================================
void ZujkaProcessor::arpKeyOn (int note, float vel)
{
    if (arpPhysHeld[note]) return;
    const bool hold = P.arpHold->load() > 0.5f;
    if (hold && arpPhysCount == 0) arpNumKeys = 0;          // HOLD: a new chord replaces the latched one
    const bool wasEmpty = arpNumKeys == 0;
    arpPhysHeld[note] = true;
    ++arpPhysCount;

    bool found = false;
    for (int i = 0; i < arpNumKeys; ++i)
        if (arpKeys[(size_t) i].note == note) { arpKeys[(size_t) i].vel = vel; found = true; }
    if (! found && arpNumKeys < (int) arpKeys.size())
        arpKeys[(size_t) arpNumKeys++] = { note, vel, ++arpOrderCounter };

    if (wasEmpty) { arpIndex = 0; arpPos = 0.0; if (! arpWasPlaying) arpLastStep = LLONG_MIN; }
    arpPatDirty = true;
}

void ZujkaProcessor::arpKeyOff (int note)
{
    if (! arpPhysHeld[note]) return;
    arpPhysHeld[note] = false;
    --arpPhysCount;
    if (P.arpHold->load() > 0.5f) return;                 // latched
    for (int i = 0; i < arpNumKeys; ++i)
        if (arpKeys[(size_t) i].note == note)
        {
            for (int k = i; k < arpNumKeys - 1; ++k) arpKeys[(size_t) k] = arpKeys[(size_t) k + 1];
            --arpNumKeys;
            break;
        }
    arpPatDirty = true;
}

void ZujkaProcessor::arpBuildPattern()
{
    arpPatDirty = false;
    arpPatLen = 0;
    if (arpNumKeys == 0) return;

    std::array<ArpKey, 32> byPitch = arpKeys, byOrder = arpKeys;
    std::sort (byPitch.begin(), byPitch.begin() + arpNumKeys, [] (const ArpKey& a, const ArpKey& b) { return a.note < b.note; });
    std::sort (byOrder.begin(), byOrder.begin() + arpNumKeys, [] (const ArpKey& a, const ArpKey& b) { return a.order < b.order; });

    const int octs = (int) P.arpOct->load() + 1;
    const int dir  = (int) P.arpDir->load();
    auto push = [this] (int note, float vel)
    {
        if (note <= 127 && arpPatLen < (int) arpPattern.size())
        { arpPattern[(size_t) arpPatLen] = note; arpPatVel[(size_t) arpPatLen] = vel; ++arpPatLen; }
    };

    if (dir == 5)                                            // ORDER: each key through its octaves, in played order
    {
        for (int i = 0; i < arpNumKeys; ++i)
            for (int o = 0; o < octs; ++o) push (byOrder[(size_t) i].note + 12 * o, byOrder[(size_t) i].vel);
        return;
    }
    const auto& src = dir == 4 ? byOrder : byPitch;          // AS PLAYED uses the order of the keys
    for (int o = 0; o < octs; ++o)
        for (int i = 0; i < arpNumKeys; ++i) push (src[(size_t) i].note + 12 * o, src[(size_t) i].vel);

    if (dir == 1)                                            // DOWN
    {
        std::reverse (arpPattern.begin(), arpPattern.begin() + arpPatLen);
        std::reverse (arpPatVel.begin(), arpPatVel.begin() + arpPatLen);
    }
    else if (dir == 2 && arpPatLen > 2)                      // UP/DOWN (no repeated end notes)
    {
        const int up = arpPatLen;
        for (int i = up - 2; i >= 1; --i) push (arpPattern[(size_t) i], arpPatVel[(size_t) i]);
    }
}

void ZujkaProcessor::arpReleaseAll (int offset)
{
    for (auto& a : arpNotes)
        if (a.note >= 0) { const int nn = a.note; a.note = -1; genOff (nn, offset); }
}

void ZujkaProcessor::runArp (int n, double ppq, bool playing, double bpm)
{
    const bool on = P.arpOn->load() > 0.5f;
    if (on != arpWasOn)
    {
        arpWasOn = on;
        arpReleaseAll (0);
        if (on)
        {
            // keys played directly before stay with the synth until released; keys that
            // already arrived for the arpeggiator in this block are kept
            for (int k = 0; k < 128; ++k) if (keyDown[k]) noteOff (k);
        }
        else
        {
            arpNumKeys = arpPhysCount = 0;
            std::fill (std::begin (arpPhysHeld), std::end (arpPhysHeld), false);
        }
        arpIndex = 0; arpPos = 0.0; arpLastStep = LLONG_MIN; arpPatDirty = true;
        displayArpNote.store (-1);
    }
    if (! on) return;

    // HOLD switched off: drop the latched keys that are no longer pressed
    const bool hold = P.arpHold->load() > 0.5f;
    if (! hold && arpHoldWas)
    {
        int w = 0;
        for (int i = 0; i < arpNumKeys; ++i)
            if (arpPhysHeld[arpKeys[(size_t) i].note]) arpKeys[(size_t) w++] = arpKeys[(size_t) i];
        arpNumKeys = w;
        arpPatDirty = true;
    }
    arpHoldWas = hold;

    const int dir = (int) P.arpDir->load(), oct = (int) P.arpOct->load();
    if (dir != arpLastDir || oct != arpLastOct) { arpLastDir = dir; arpLastOct = oct; arpPatDirty = true; }
    if (arpPatDirty) arpBuildPattern();

    // note-offs due in this chunk (sample accurate)
    for (auto& a : arpNotes)
        if (a.note >= 0 && a.samplesLeft < n) { const int nn = a.note; a.note = -1; genOff (nn, jmax (0, a.samplesLeft)); }

    // clock: locked to the DAW grid (SYNC + transport running) or free on its own tempo
    const bool synced = P.arpSync->load() > 0.5f && playing;
    if (synced != arpWasPlaying)
    {
        arpWasPlaying = synced;
        arpReleaseAll (0);                                   // transport start / stop: clean restart
        arpLastStep = LLONG_MIN; arpPos = 0.0; arpIndex = 0;
    }

    const double spb = arpRateToStepsPerBeat ((int) P.arpRate->load());
    const double stepsPerSample = jmax (20.0, bpm) / 60.0 * spb / sr;
    const double p0 = synced ? ppq * spb : arpPos;
    const double p1 = p0 + (double) n * stepsPerSample;
    if (! synced) arpPos = p1;

    if (arpPatLen == 0)
    {
        if (! synced) { arpPos = 0.0; arpLastStep = LLONG_MIN; }   // free clock restarts with the next key
        displayArpNote.store (-1);
    }
    else
    {
        if (synced && arpLastStep != LLONG_MIN && (long long) std::floor (p0) < arpLastStep - 1)
            arpLastStep = LLONG_MIN;                                 // DAW loop / jump back

        const double swing = P.arpSwing->load() * 0.5;
        for (long long k = (long long) std::floor (p0) - 1; k <= (long long) std::floor (p1); ++k)
        {
            const double start = (double) k + ((k & 1) ? swing : 0.0);
            if (start < p0 || start >= p1 || (arpLastStep != LLONG_MIN && k <= arpLastStep)) continue;
            arpLastStep = k;

            const int offset = jlimit (0, n - 1, (int) ((start - p0) / stepsPerSample));
            int idx;
            if (dir == 3) idx = jmin (arpPatLen - 1, (int) (rng.uni() * (float) arpPatLen));
            else          idx = arpIndex++ % arpPatLen;
            const int note = arpPattern[(size_t) idx];
            const float v = P.arpVel->load();
            const float vel = v > 0.001f ? v : arpPatVel[(size_t) idx];
            const double stepSamples = 1.0 / stepsPerSample;
            const int dur = jmax (16, (int) (P.arpGate->load() * ((int) P.arpLen->load() + 1) * stepSamples));

            GenNote* slot = nullptr;
            for (auto& a : arpNotes)
                if (a.note == note) { a.note = -1; genOff (note, offset); slot = &a; }
            if (slot == nullptr) for (auto& a : arpNotes) if (a.note < 0) { slot = &a; break; }
            if (slot == nullptr)
            {
                slot = &*std::min_element (arpNotes.begin(), arpNotes.end(),
                                           [] (const GenNote& x, const GenNote& y) { return x.samplesLeft < y.samplesLeft; });
                const int old = slot->note; slot->note = -1; genOff (old, offset);
            }
            slot->note = note;
            slot->samplesLeft = offset + dur;
            genOn (note, vel, offset);
            displayArpNote.store (note);

            if (slot->samplesLeft < n) { slot->note = -1; genOff (note, slot->samplesLeft); }   // very short note
        }
    }

    for (auto& a : arpNotes) if (a.note >= 0) a.samplesLeft -= n;
}

// =============================================================================
//  Sequencer / scanner
// =============================================================================
void ZujkaProcessor::updateSequencer (int n, double ppq, bool playing, double bpm)
{
    bool muted[8]; int numUnmuted = 0;
    for (int i = 0; i < 8; ++i) { muted[i] = muteP[(size_t) i]->load() > 0.5f; numUnmuted += muted[i] ? 0 : 1; }
    auto isOn = [&] (int i) { return numUnmuted == 0 || ! muted[i]; };

    auto advance = [&]
    {
        const int mode = (int) P.seqMode->load();
        int s = seqStep;
        if (mode == 3)
        {
            if (numUnmuted <= 1) { for (int i = 0; i < 8; ++i) if (isOn (i)) s = i; }
            else do s = (int) (rng.uni() * 8.0f) & 7; while (! isOn (s) || s == seqStep);
        }
        else
        {
            int dir = mode == 1 ? -1 : (mode == 2 ? seqDir : 1);
            for (int tries = 0; tries < 16; ++tries)
            {
                int next = s + dir;
                if (mode == 2 && (next < 0 || next > 7)) { dir = -dir; seqDir = dir; next = s + dir; }
                s = (next + 8) & 7;
                if (isOn (s)) break;
            }
        }
        seqStep = s;
    };

    const float chunkSec = (float) n / (float) sr;
    const bool seqOn = P.seqOn->load() > 0.5f;

    if (seqOn)
    {
        if ((int) P.sync->load() == 1 && playing)
        {
            const long long step = (long long) std::floor (ppq * seqDivToStepsPerBeat ((int) P.seqDiv->load()));
            if (step != lastHostStep) { lastHostStep = step; advance(); }
        }
        else if ((int) P.sync->load() == 1)           // HOST division, but running on the own tempo
        {
            seqPhase += bpm / 60.0 * seqDivToStepsPerBeat ((int) P.seqDiv->load()) * chunkSec;
            if (seqPhase >= 1.0) { seqPhase -= std::floor (seqPhase); advance(); }
            lastHostStep = -1;
        }
        else
        {
            seqPhase += P.seqRate->load() * chunkSec;
            if (seqPhase >= 1.0) { seqPhase -= std::floor (seqPhase); advance(); }
            lastHostStep = -1;
        }
        const float g = P.seqGlide->load();
        const float glideSec = g * g * 1.5f;
        const float coef = glideSec < 0.001f ? 1.0f : 1.0f - std::exp (-chunkSec / (glideSec * 0.3f));
        seqPos += coef * ((float) seqStep - seqPos);
        scanSmooth = seqPos;
        displaySeqStep.store (seqStep);
    }
    else
    {
        const float target = P.scan->load();      // mouse / MIDI CC / automation
        scanSmooth += (1.0f - std::exp (-chunkSec / 0.02f)) * (target - scanSmooth);
        seqPos = scanSmooth;
        seqStep = jlimit (0, 7, (int) std::round (scanSmooth));
        displaySeqStep.store (-1);
    }

    // fuzzy: nervous jitter of the dial; AUTOPILOT moves it around the set position
    const float fz = P.fuzzy->load();
    const float jitter = fuzzW.next (7.0f + 10.0f * fz, ctlRate);
    float pos = scanSmooth + apOffset + fz * fz * 1.6f * jitter;
    if (pos < 0.0f) pos = -pos;                  // reflect at the ends instead of sticking
    if (pos > 7.0f) pos = 14.0f - pos;
    pos = zdsp::clampf (pos, 0.0f, 7.0f);
    effectivePos = pos;
    displayScan.store (pos);
    displayDialMoving.store (seqOn || apOnFade > 0.01f);

    // equal-power crossfade between the two neighbouring slots
    float target[8] {};
    const int i0 = jmin (6, (int) pos);
    const float f = pos - (float) i0;
    target[i0]     = std::cos (f * zdsp::pi * 0.5f);
    target[i0 + 1] = std::sin (f * zdsp::pi * 0.5f);
    const float smooth = 1.0f - std::exp (-chunkSec / 0.012f);
    for (int i = 0; i < 8; ++i)
    {
        const float t = muted[i] ? 0.0f : target[i];
        slotGainSm[i] += smooth * (t - slotGainSm[i]);
        if (slotGainSm[i] < 1.0e-4f && t <= 0.0f) slotGainSm[i] = 0.0f;
        vc.slotGain[i] = slotGainSm[i];
        displaySlot[(size_t) i].store (slotGainSm[i]);
    }
}

// =============================================================================
//  AUTOPILOT – SELF-OSCILLATION
//  * switches in a real feedback loop (zdsp::SelfOsc) that oscillates by itself
//    (FEEDBACK sets the loop gain, AGC + saturation keep it safe),
//  * moves the big dial organically around the position you set (DEPTH, SPEED);
//    the dial position re-tunes the loop and crossfades the noises,
//  * optional EVENTS: notes in time with the tempo (the old autopilot).
//  Priority of the dial: mouse (holding the dial) > autopilot > position.
//  MIDI CC / automation move the centre position, autopilot keeps moving around it.
// =============================================================================
void ZujkaProcessor::runAutopilot (int n, double ppq, bool playing, double bpm)
{
    const bool on = P.autopilot->load() > 0.5f;
    if (on != apOn)
    {
        apOn = on;
        displayAutopilot.store (on);
        if (on) { apLastStep = -1; apPhase = 0.0; }
        else
            for (auto& a : apNotes)
                if (a.note >= 0) { const int nn = a.note; a.note = -1; genOff (nn, 0); }
    }

    const float chunkSec = (float) n / (float) sr;

    // movement fades in slowly, stops at once when switched off
    apOnFade += (1.0f - std::exp (-chunkSec / (apOn ? 0.4f : 0.03f))) * ((apOn ? 1.0f : 0.0f) - apOnFade);
    // manual override: holding the dial with the mouse takes over immediately
    const bool held = dialHeld.load();
    apHoldFade += (1.0f - std::exp (-chunkSec / (held ? 0.06f : 1.5f))) * ((held ? 0.0f : 1.0f) - apHoldFade);

    if (apOn || apOnFade > 1.0e-4f)
    {
        // organic motion: smoothed random targets (with occasional far jumps) + a faster layer
        const float speed = P.apSpeed->load();
        apT1 += speed * chunkSec;
        if (apT1 >= 1.0f) { apT1 -= std::floor (apT1); apTarget1 = rng.uni() < 0.15f ? (rng.uni() < 0.5f ? -1.0f : 1.0f) : rng.bi(); }
        apT2 += speed * 3.1f * chunkSec;
        if (apT2 >= 1.0f) { apT2 -= std::floor (apT2); apTarget2 = rng.bi(); }
        const float c1 = 1.0f - std::exp (-zdsp::twoPi * speed * 1.2f * chunkSec);
        const float c2 = 1.0f - std::exp (-zdsp::twoPi * speed * 3.7f * chunkSec);
        apL1a += c1 * (apTarget1 - apL1a); apL1b += c1 * (apL1a - apL1b);
        apL2a += c2 * (apTarget2 - apL2a); apL2b += c2 * (apL2a - apL2b);
        apMotion = zdsp::clampf (apL1b * 1.3f + 0.3f * apL2b, -1.0f, 1.0f);
    }
    const float depth = P.apDepth->load();
    apOffset = depth * 3.5f * apMotion * apOnFade * apHoldFade;
    apCutOct = apL2b * 0.8f * depth * apOnFade;

    if (! apOn) return;

    // ---- optional EVENTS (notes in time with the tempo) ----------------------
    for (auto& a : apNotes)
        if (a.note >= 0 && (a.samplesLeft -= n) <= 0) { const int nn = a.note; a.note = -1; genOff (nn, 0); }

    if (P.apEvents->load() < 0.5f) return;

    // eighth-note clock: host tempo when the DAW plays, otherwise free at the same tempo
    const double stepsPerBeat = 2.0;
    bool step = false;
    if (playing)
    {
        const long long s = (long long) std::floor (ppq * stepsPerBeat);
        if (s != apLastStep) { apLastStep = s; step = true; }
    }
    else
    {
        apPhase += (bpm / 60.0) * stepsPerBeat * chunkSec;
        if (apPhase >= 1.0) { apPhase -= std::floor (apPhase); step = true; }
        apLastStep = -1;
    }
    const float stepSec = (float) (60.0 / jmax (20.0, bpm) / stepsPerBeat);

    // the 16-step sequencer and the arpeggiator have priority
    if (step && ! stRunning && ! (P.arpOn->load() > 0.5f && arpPatLen > 0))
    {
        const int maxEv = (int) P.polyMode->load() == 0 ? 1 : (int) P.voices->load() + 1;
        int active = 0;
        for (auto& a : apNotes) active += a.note >= 0 ? 1 : 0;
        if (active < maxEv && rng.uni() < 0.32f)
        {
            static const int offsets[] = { -12, -7, -5, 0, 0, 0, 2, 5, 7, 12, -24, 19 };
            const int note = jlimit (12, 115, 60 + offsets[(int) (rng.uni() * 12.0f) % 12]);
            const int steps = 1 + (int) (rng.uni() * rng.uni() * 16.0f);
            for (auto& a : apNotes)
                if (a.note < 0)
                {
                    a.note = note;
                    a.samplesLeft = (int) (steps * stepSec * (float) sr);
                    genOn (note, 0.35f + 0.65f * rng.uni(), 0);
                    break;
                }
        }
    }
}

void ZujkaProcessor::randomiseSequence()
{
    // called from the GUI: random mute pattern (at least 3 active) and mode
    Random r;
    int active = 0;
    bool m[8];
    do { active = 0; for (int i = 0; i < 8; ++i) { m[i] = r.nextFloat() < 0.4f; active += m[i] ? 0 : 1; } } while (active < 3);
    for (int i = 0; i < 8; ++i)
        if (auto* p = apvts.getParameter (ID::mute (i))) p->setValueNotifyingHost (m[i] ? 1.0f : 0.0f);
    if (auto* p = apvts.getParameter (ID::seqMode))  p->setValueNotifyingHost (p->convertTo0to1 ((float) r.nextInt (4)));
    if (auto* p = apvts.getParameter (ID::seqGlide)) p->setValueNotifyingHost (r.nextFloat() * 0.7f);
}

// =============================================================================
//  Audio
// =============================================================================
void ZujkaProcessor::renderChunk (float* L, float* R, int n, double ppq, bool playing, double bpm)
{
    const float chunkSec = (float) n / (float) sr;

    // --- mono/poly switch ----------------------------------------------------
    const int polyMode = (int) P.polyMode->load();
    if (polyMode != lastPolyMode) { if (lastPolyMode >= 0) allNotesOff (false); lastPolyMode = polyMode; }

    // --- drone / trigger (Free = button, Host = transport) ---------------------
    // tempo clocks lock to the DAW position only while SYNC TEMPO is on
    const bool clockPlaying = playing && clockFollowsHost;
    runArp (n, ppq, clockPlaying, bpm);
    runStepSeq (n, ppq, clockPlaying, bpm);
    runAutopilot (n, ppq, clockPlaying, bpm);
    const bool wantDrone = apOn || ((int) P.sync->load() == 1 ? playing : P.trigger->load() > 0.5f);
    if (wantDrone != droneOn)
    {
        droneOn = wantDrone;
        if (droneOn) drone.noteOn (60, 1.0f, false, 0.0f); else drone.noteOff();
    }

    updateSequencer (n, ppq, clockPlaying, bpm);

    // --- trip modulation -----------------------------------------------------
    const float t = trip.advance (P.tripSpeed->load(), P.tripFuzzy->load(), (int) P.tripMode->load(), chunkSec);
    displayTrip.store (t);

    // --- shared voice controls -------------------------------------------------
    vc.bank        = (int) P.bank->load();
    vc.pitchSemis  = P.pitch->load() + bendNorm * P.bend->load();
    vc.glideSec    = P.glide->load();
    vc.attack      = P.attack->load();
    vc.decay       = P.decay->load();
    vc.sustain     = P.sustain->load();
    vc.release     = P.release->load();
    vc.cutoffHz    = P.cutoff->load();
    vc.reso        = P.reso->load();
    vc.drive       = P.fDrive->load();
    vc.filterType  = (int) P.fType->load();
    vc.tone        = P.tone->load();
    vc.tripCutOct  = t * P.tripCut->load() * 4.0f + apCutOct;
    vc.tripRes     = t * P.tripRes->load() * 0.6f;
    vc.velSens     = P.velo->load();
    vc.drift       = P.drift->load();
    vc.midiPitch   = P.midiPitch->load() > 0.5f;
    vc.midiCut     = P.midiCut->load() > 0.5f;
    vc.pressureOct = pressure * 1.5f;

    levelSm.setTargetValue (Decibels::decibelsToGain (P.level->load(), -60.0f));
    outSm.setTargetValue (Decibels::decibelsToGain (P.outGain->load()));

    bool anyActive = drone.isActive() || apOn || selfOsc.isActive();
    for (auto& v : voices) anyActive |= v.isActive();

    FloatVectorOperations::clear (L, n);
    FloatVectorOperations::clear (R, n);
    if (! anyActive)
    {
        levelSm.skip (n); outSm.skip (n);
        return;                                           // idle: (almost) zero CPU
    }

    // --- oversampled section: voices + warmth -----------------------------------
    float* chans[2] = { L, R };
    dsp::AudioBlock<float> block (chans, 2, (size_t) n);
    auto up = oversampler->processSamplesUp (block);
    const int on = (int) up.getNumSamples();
    float* uL = up.getChannelPointer (0);
    float* uR = up.getChannelPointer (1);
    FloatVectorOperations::clear (uL, on);
    FloatVectorOperations::clear (uR, on);

    // the drone ignores MIDI pitch and velocity
    if (drone.isActive())
    {
        auto dc = vc;
        dc.midiPitch = true; dc.velSens = 0.0f;
        drone.render (dc, uL, uR, on);
    }
    const int numV = polyMode == 0 ? 1 : (int) P.voices->load() + 1;
    for (int i = 0; i < maxPolyVoices; ++i)
    {
        if (i >= numV && voices[(size_t) i].isGateOn()) voices[(size_t) i].noteOff();
        voices[(size_t) i].render (vc, uL, uR, on);
    }

    // AUTOPILOT: self-oscillating feedback loop, tuned by the (moving) dial
    selfOsc.process (uL, uR, on, apOn ? 1.0f : 0.0f, P.apFeedback->load(), effectivePos / 7.0f, apMotion);

    // instrument level (pre-effects), then analogue warmth
    const float l0 = levelSm.getCurrentValue();
    levelSm.skip (n);
    const float l1 = levelSm.getCurrentValue();
    for (int i = 0; i < on; ++i)
    {
        const float g = l0 + (l1 - l0) * (float) i / (float) on;
        uL[i] *= g; uR[i] *= g;
    }
    warmth.process (uL, uR, on, P.warmth->load());

    oversampler->processSamplesDown (block);
}

void ZujkaProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    if (numSamples == 0) return;

    if (work.getNumSamples() < numSamples) work.setSize (2, numSamples, false, false, true);
    outMidi.clear();
    float* L = work.getWritePointer (0);
    float* R = work.getWritePointer (1);

    // host transport
    bool playing = false, hostHasTempo = false; double ppq = 0.0, hostBpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto p = pos->getPpqPosition()) ppq = *p;
            if (auto b = pos->getBpm()) { hostBpm = *b; hostHasTempo = true; }
        }

    // SYNC TEMPO on: follow the DAW tempo and position. Off: own tempo, free running.
    const bool syncTempo = P.tempoSync->load() > 0.5f && hostHasTempo;
    const double bpm = syncTempo ? hostBpm : (double) P.tempo->load();
    clockFollowsHost = syncTempo;
    displayBpm.store ((float) bpm);
    displayHostTempo.store (syncTempo);
    const double ppqPerSample = bpm / 60.0 / sr;

    // MIDI OUT switched off or moved to another channel: close every open note first
    const bool midiOutOn = P.midiOut->load() > 0.5f;
    const int outCh = (int) P.midiOutCh->load();
    if ((midiOutWasOn && ! midiOutOn) || outCh != lastOutCh) flushMidiOut (0);
    midiOutWasOn = midiOutOn; lastOutCh = outCh;

    // render in control chunks, splitting at MIDI events (sample accurate)
    auto it = midi.begin();
    int pos = 0;
    while (pos < numSamples)
    {
        while (it != midi.end() && (*it).samplePosition <= pos)
        {
            handleMidi ((*it).getMessage());
            ++it;
        }
        int end = jmin (numSamples, pos + chunk);
        if (it != midi.end()) end = jmin (end, jmax (pos + 1, (*it).samplePosition));
        chunkStart = pos; chunkLen = end - pos;
        renderChunk (L + pos, R + pos, end - pos, ppq + pos * ppqPerSample, playing, bpm);
        pos = end;
    }
    for (; it != midi.end(); ++it) handleMidi ((*it).getMessage());

    // the incoming MIDI was consumed; what goes out are the generated notes
    midi.swapWith (outMidi);

    // --- post (base rate): crusher, width, out gain -----------------------------
    crusher.process (L, R, numSamples, P.bits->load(), P.downs->load(), P.crushMix->load());
    // CLIP: hard digital clipper, loudness compensated
    if (const float cl = P.clip->load(); cl > 0.001f)
    {
        const float drive = 1.0f + cl * cl * 40.0f;
        const float ceil = 0.75f;
        const float comp = 1.0f / (0.6f + 0.4f * std::sqrt (drive));
        for (int i = 0; i < numSamples; ++i)
        {
            L[i] = jlimit (-ceil, ceil, L[i] * drive) * jmax (comp, 0.55f) / ceil * 0.8f;
            R[i] = jlimit (-ceil, ceil, R[i] * drive) * jmax (comp, 0.55f) / ceil * 0.8f;
        }
    }
    widthFx.process (L, R, numSamples, P.width->load());

    float peak = 0.0f;
    for (int i = 0; i < numSamples; ++i)
    {
        const float g = outSm.getNextValue();
        float l = L[i] * g, r = R[i] * g;
        // transparent safety stage: only touches peaks above ~0 dBFS
        if (std::abs (l) > 0.9f) l = 0.9f * (l > 0 ? 1.0f : -1.0f) + 0.1f * zdsp::softClip ((std::abs (l) - 0.9f) * 10.0f) * (l > 0 ? 1.0f : -1.0f);
        if (std::abs (r) > 0.9f) r = 0.9f * (r > 0 ? 1.0f : -1.0f) + 0.1f * zdsp::softClip ((std::abs (r) - 0.9f) * 10.0f) * (r > 0 ? 1.0f : -1.0f);
        L[i] = l; R[i] = r;
        peak = jmax (peak, std::abs (l), std::abs (r));
    }
    displayOut.store (jmax (peak, displayOut.load() * 0.85f));

    if (buffer.getNumChannels() >= 2)
    {
        buffer.copyFrom (0, 0, L, numSamples);
        buffer.copyFrom (1, 0, R, numSamples);
        for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, numSamples);
    }
    else if (buffer.getNumChannels() == 1)
    {
        buffer.copyFrom (0, 0, L, numSamples, 0.5f);
        buffer.addFrom  (0, 0, R, numSamples, 0.5f);
    }
}

void ZujkaProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    // bypass: silence, stop every voice and close all notes we sent out
    outMidi.clear();
    for (auto* arr : { &stNotes, &apNotes }) for (auto& a : *arr) a.note = -1;
    for (auto& a : arpNotes) a.note = -1;
    flushMidiOut (0);
    allNotesOff (true);
    midi.swapWith (outMidi);
    buffer.clear();
}

// =============================================================================
//  MIDI learn API (message thread)
// =============================================================================
static int paramIndex (const Array<RangedAudioParameter*>& list, const String& id)
{
    for (int i = 0; i < list.size(); ++i)
        if (list[i]->getParameterID() == id) return i;
    return -1;
}

// MIDI routing (channels, MIDI OUT) is not CC-assignable: a CC could switch off its own channel
bool ZujkaProcessor::isLearnable (const String& id) { return ! id.startsWith ("midi"); }

void ZujkaProcessor::startMidiLearn (const String& id)
{
    if (isLearnable (id)) learnTarget.store (paramIndex (paramList, id));
}

void ZujkaProcessor::clearMidiMapping (const String& id)
{
    const int idx = paramIndex (paramList, id);
    for (auto& c : ccMap) if (c.load() == idx) c.store (-1);
}

void ZujkaProcessor::clearAllMidiMappings() { for (auto& c : ccMap) c.store (-1); }

int ZujkaProcessor::getMidiCCFor (const String& id) const
{
    const int idx = paramIndex (paramList, id);
    if (idx < 0) return -1;
    for (int cc = 0; cc < 128; ++cc) if (ccMap[(size_t) cc].load() == idx) return cc;
    return -1;
}

String ZujkaProcessor::getLearningParamID() const
{
    const int t = learnTarget.load();
    return t >= 0 && t < paramList.size() ? paramList[t]->getParameterID() : String();
}

// =============================================================================
//  Programs & state
// =============================================================================
int ZujkaProcessor::getNumPrograms() { return (int) factoryPresets().size(); }

const String ZujkaProcessor::getProgramName (int i)
{
    return isPositiveAndBelow (i, getNumPrograms()) ? String (factoryPresets()[(size_t) i].name) : String();
}

void ZujkaProcessor::setCurrentProgram (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    currentProgram = index;
    loadPreset (index);
}

// Loads a factory preset but keeps the performance switches (AUTOPILOT, RANDOM,
// levels, tempo), the 16-step pattern, the arpeggiator and the MIDI routing.
// Everything happens synchronously, so the new sound is there on the first click.
void ZujkaProcessor::loadPreset (int index)
{
    loadingPreset = true;
    for (auto* p : paramList)
    {
        const auto& id = p->getParameterID();
        const bool keep = id == ID::autopilot || id == ID::randomMode || id == ID::level || id == ID::outGain
                       || id == ID::tempo || id == ID::tempoSync
                       || id.startsWith ("st") || id.startsWith ("arp") || id.startsWith ("midi");
        if (! keep && std::abs (p->getValue() - p->getDefaultValue()) > 1.0e-7f)
        {
            p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture();
        }
    }
    for (auto& [id, v] : factoryPresets()[(size_t) index].values)
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture();
        }
    loadingPreset = false;
    presetModified = false;
    const ScopedLock sl (presetNameLock);
    presetName = factoryPresets()[(size_t) index].name;
}

juce::String ZujkaProcessor::getPresetName() const
{
    const ScopedLock sl (presetNameLock);
    return presetName;
}

// a preset changes as soon as a sound parameter is touched (GUI, MIDI, automation)
void ZujkaProcessor::parameterValueChanged (int index, float newValue)
{
    if (index == randomParamIndex)
    {
        if (newValue > 0.5f) randomPending.fetch_add (1);   // RANDOM pressed (button, MIDI CC, automation)
        return;
    }
    if (! loadingPreset.load() && isPositiveAndBelow (index, (int) ignoreForModified.size()) && ! ignoreForModified[(size_t) index])
        presetModified = true;
}

// ---- user presets ---------------------------------------------------------------
juce::File ZujkaProcessor::getUserPresetFolder()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory)
             .getChildFile ("fiftyONE3").getChildFile ("ZUJKA SINT").getChildFile ("Presets");
}

juce::Array<juce::File> ZujkaProcessor::getUserPresets() const
{
    auto files = getUserPresetFolder().findChildFiles (File::findFiles, false, "*.zujka");
    files.sort();
    return files;
}

bool ZujkaProcessor::saveUserPreset (const juce::String& rawName)
{
    const String name = File::createLegalFileName (rawName.trim());
    if (name.isEmpty()) return false;
    auto dir = getUserPresetFolder();
    if (! dir.createDirectory()) return false;

    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("MIDIMAP"), nullptr);
    std::unique_ptr<XmlElement> xml (state.createXml());
    if (xml == nullptr) return false;
    xml->setAttribute ("presetName", name);
    xml->setAttribute ("zujkaPresetVersion", 1);
    if (! xml->writeTo (dir.getChildFile (name + ".zujka"))) return false;

    presetModified = false;
    const ScopedLock sl (presetNameLock);
    presetName = name;
    return true;
}

// Sets every parameter from a saved tree, synchronously (GUI + DSP see it at once).
void ZujkaProcessor::setParamsFromTree (const ValueTree& tree, bool includeEverything)
{
    loadingPreset = true;
    for (auto* p : paramList)
    {
        const auto& id = p->getParameterID();
        if (id == ID::randomMode) continue;
        if (! includeEverything && (id == ID::autopilot || id == ID::level || id == ID::outGain)) continue;
        auto child = tree.getChildWithProperty ("id", id);
        const float v01 = child.isValid() ? p->convertTo0to1 ((float) child.getProperty ("value"))
                                          : p->getDefaultValue();     // older file: parameter did not exist yet
        if (std::abs (p->getValue() - v01) > 1.0e-7f)
        {
            p->beginChangeGesture(); p->setValueNotifyingHost (v01); p->endChangeGesture();
        }
    }
    loadingPreset = false;
}

bool ZujkaProcessor::loadUserPreset (const juce::File& f)
{
    auto xml = XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return false;
    setParamsFromTree (ValueTree::fromXml (*xml), true);
    presetModified = false;
    const ScopedLock sl (presetNameLock);
    presetName = xml->getStringAttribute ("presetName", f.getFileNameWithoutExtension());
    return true;
}

// =============================================================================
//  RANDOM – one press = one new configuration. It is applied to the real
//  parameters (so GUI, DSP, automation and presets all see the same values) and
//  stays until RANDOM is pressed again or you change it. Nothing re-randomises
//  by itself. Save it with SAVE in the preset section.
// =============================================================================
void ZujkaProcessor::timerCallback()
{
    if (randomPending.exchange (0) > 0)
        randomStep();
}

void ZujkaProcessor::randomStep()
{
    auto& r = msgRandom;
    auto set = [this] (const char* id, float v)
    {
        if (auto* p = apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (v));
            p->endChangeGesture();
        }
    };
    auto setRaw = [this] (const String& id, float v01)
    {
        if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (v01); p->endChangeGesture(); }
    };
    auto logRange = [&r] (float lo, float hi) { return lo * std::pow (hi / lo, r.nextFloat()); };

    if (r.nextFloat() < 0.3f)
    {
        // a random factory preset (not INIT, not the current one)
        int idx = currentProgram;
        while (idx == currentProgram && getNumPrograms() > 2) idx = 1 + r.nextInt (getNumPrograms() - 1);
        currentProgram = idx;
        loadPreset (idx);
    }
    else
    {
        // a random set of noise settings – never tonal (TONE stays at 0)
        set (ID::bank, (float) r.nextInt (4));
        set (ID::scan, r.nextFloat() * 7.0f);
        int active = 0;
        for (int i = 0; i < 8; ++i)
        {
            const bool m = r.nextFloat() < 0.35f;
            active += m ? 0 : 1;
            setRaw (ID::mute (i), m ? 1.0f : 0.0f);
        }
        if (active < 2) setRaw (ID::mute (r.nextInt (8)), 0.0f);
        set (ID::seqOn, r.nextFloat() < 0.6f ? 1.0f : 0.0f);
        set (ID::seqMode, (float) r.nextInt (4));
        set (ID::seqRate, logRange (0.1f, 8.0f));
        set (ID::seqGlide, r.nextFloat());
        set (ID::fuzzy, r.nextFloat() * r.nextFloat());
        set (ID::tripMode, (float) r.nextInt (2));
        set (ID::tripSpeed, logRange (0.05f, 6.0f));
        set (ID::tripFuzzy, r.nextFloat() * 0.8f);
        set (ID::tripCut, r.nextFloat() * 1.4f - 0.7f);
        set (ID::tripRes, r.nextFloat() * 0.8f - 0.4f);
        set (ID::fType, (float) r.nextInt (4));
        set (ID::cutoff, logRange (300.0f, 18000.0f));
        set (ID::reso, r.nextFloat() * 0.6f);
        set (ID::fDrive, r.nextFloat());
        set (ID::tone, 0.0f);
        const bool crush = r.nextFloat() < 0.4f;
        set (ID::bits, crush ? 3.0f + r.nextFloat() * 10.0f : 16.0f);
        set (ID::downs, crush ? 1.0f + r.nextFloat() * r.nextFloat() * 20.0f : 1.0f);
        set (ID::crushMix, crush ? 0.3f + 0.7f * r.nextFloat() : 0.0f);
        set (ID::clip, r.nextFloat() < 0.4f ? r.nextFloat() * 0.8f : 0.0f);
        set (ID::warmth, r.nextFloat() * 0.9f);
        set (ID::width, 0.3f + 0.7f * r.nextFloat());
        set (ID::drift, r.nextFloat() * 0.7f);
        set (ID::attack, logRange (0.002f, 1.5f));
        set (ID::decay, logRange (0.05f, 3.0f));
        set (ID::sustain, 0.35f + 0.65f * r.nextFloat());
        set (ID::release, logRange (0.1f, 4.0f));
        set (ID::apDepth, 0.2f + 0.8f * r.nextFloat());
        set (ID::apSpeed, logRange (0.03f, 0.8f));
        set (ID::apFeedback, r.nextFloat());
        presetModified = true;
        const ScopedLock sl (presetNameLock);
        presetName = "RANDOM";
    }
    if (P.stOn->load() > 0.5f) randomisePattern();
    randomFlash.fetch_add (1);
}

// =============================================================================
//  16-step sequencer: volume (velocity), pitch and length per step
// =============================================================================
void ZujkaProcessor::runStepSeq (int n, double ppq, bool playing, double bpm)
{
    auto releaseAll = [this]
    {
        for (auto& a : stNotes)
            if (a.note >= 0) { const int nn = a.note; a.note = -1; genOff (nn, 0); }
    };

    const bool on = P.stOn->load() > 0.5f;
    if (on != stRunning)
    {
        stRunning = on;
        stLastStep = LLONG_MIN; stPos = 0.0;
        if (! on) { releaseAll(); displayStep.store (-1); }
    }
    if (! on) return;

    // count down running steps
    for (auto& a : stNotes)
        if (a.note >= 0 && (a.samplesLeft -= n) <= 0)
        {
            const int nn = a.note; a.note = -1;
            genOff (nn, 0);
        }

    const double spb = stRateToStepsPerBeat ((int) P.stRate->load());
    const double stepSec = 60.0 / jmax (20.0, bpm) / spb;
    if (playing) stPos = ppq * spb;
    else         stPos += (double) n / sr / stepSec;

    // swing delays every second step
    const double swing = P.stSwing->load() * 0.5;
    long long k = (long long) std::floor (stPos);
    if ((k & 1) && (stPos - (double) k) < swing) --k;

    if (k == stLastStep) return;
    stLastStep = k;

    const int len = (int) P.stSteps->load() + 1;
    const int idx = (int) (((k % len) + len) % len);
    displayStep.store (idx);

    if (stGateP[(size_t) idx]->load() < 0.5f) return;
    const float vol = stVolP[(size_t) idx]->load();
    if (vol <= 0.001f) return;

    const int note = jlimit (0, 127, 60 + (int) std::lround (stPitchP[(size_t) idx]->load()));
    const int samples = jmax (32, (int) (stDurP[(size_t) idx]->load() * stepSec * sr));

    // free the slot of an older step that would collide (same note or no room)
    GenNote* slot = nullptr;
    for (auto& a : stNotes) if (a.note == note) { a.note = -1; genOff (note, 0); slot = &a; }
    if (slot == nullptr) for (auto& a : stNotes) if (a.note < 0) { slot = &a; break; }
    if (slot == nullptr)
    {
        slot = &*std::min_element (stNotes.begin(), stNotes.end(),
                                   [] (const GenNote& x, const GenNote& y) { return x.samplesLeft < y.samplesLeft; });
        const int old = slot->note; slot->note = -1; genOff (old, 0);
    }
    slot->note = note;
    slot->samplesLeft = samples;
    genOn (note, vol, 0);
}

void ZujkaProcessor::randomisePattern()
{
    auto& r = msgRandom;
    static const int pitches[] = { -12, -7, -5, 0, 0, 0, 3, 5, 7, 12 };
    auto set01 = [this] (const String& id, float v01)
    {
        if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (v01); p->endChangeGesture(); }
    };
    auto set = [this, &set01] (const String& id, float v)
    {
        if (auto* p = apvts.getParameter (id)) set01 (id, p->convertTo0to1 (v));
    };
    const float density = 0.35f + 0.5f * r.nextFloat();
    for (int i = 0; i < 16; ++i)
    {
        set01 (ID::stGate (i), r.nextFloat() < density ? 1.0f : 0.0f);
        set (ID::stVol (i), 0.25f + 0.75f * r.nextFloat());
        set (ID::stPitch (i), (float) pitches[r.nextInt (10)]);
        set (ID::stDur (i), 0.08f + r.nextFloat() * r.nextFloat() * 2.5f);
    }
}

void ZujkaProcessor::clearPattern()
{
    for (int i = 0; i < 16; ++i)
        for (auto id : { ID::stGate (i), ID::stVol (i), ID::stPitch (i), ID::stDur (i) })
            if (auto* p = apvts.getParameter (id))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (id.startsWith ("stGate") ? 0.0f : p->getDefaultValue());
                p->endChangeGesture();
            }
}

void ZujkaProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("uiScale", uiScale.load(), nullptr);
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("presetName", getPresetName(), nullptr);
    state.setProperty ("presetModified", presetModified.load(), nullptr);

    ValueTree map ("MIDIMAP");
    for (int cc = 0; cc < 128; ++cc)
    {
        const int idx = ccMap[(size_t) cc].load();
        if (idx >= 0 && idx < paramList.size())
        {
            ValueTree m ("MAP");
            m.setProperty ("cc", cc, nullptr);
            m.setProperty ("param", paramList[idx]->getParameterID(), nullptr);
            map.appendChild (m, nullptr);
        }
    }
    state.removeChild (state.getChildWithName ("MIDIMAP"), nullptr);
    state.appendChild (map, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void ZujkaProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;

    auto state = ValueTree::fromXml (*xml);
    uiScale.store ((float) state.getProperty ("uiScale", 0.0f));
    currentProgram = (int) state.getProperty ("program", 0);

    auto map = state.getChildWithName ("MIDIMAP");
    if (map.isValid())
    {
        clearAllMidiMappings();
        for (auto m : map)
        {
            const int cc = (int) m.getProperty ("cc", -1);
            const int idx = paramIndex (paramList, m.getProperty ("param").toString());
            if (isPositiveAndBelow (cc, 128) && idx >= 0) ccMap[(size_t) cc].store (idx);
        }
    }
    state.removeChild (map, nullptr);
    loadingPreset = true;
    apvts.replaceState (state);
    loadingPreset = false;
    presetModified = (bool) state.getProperty ("presetModified", false);
    const ScopedLock sl (presetNameLock);
    presetName = state.getProperty ("presetName", factoryPresets()[(size_t) jlimit (0, getNumPrograms() - 1, currentProgram)].name).toString();
}

AudioProcessorEditor* ZujkaProcessor::createEditor() { return new ZujkaEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ZujkaProcessor(); }
