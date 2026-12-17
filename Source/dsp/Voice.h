#pragma once
#include "Sources.h"
#include <vector>

namespace zdsp
{
// Values shared by all voices, computed once per control block.
struct VoiceControl
{
    float slotGain[8] {};      // crossfade gains from the scanner
    int   bank = 0;
    float pitchSemis = 0.0f;   // global pitch + bend
    float glideSec = 0.0f;
    float attack = 0.01f, decay = 0.3f, sustain = 1.0f, release = 0.5f;
    float cutoffHz = 12000.0f;
    float reso = 0.1f;
    float drive = 0.2f;
    int   filterType = 0;      // LP HP BP NOTCH
    float tone = 0.0f;
    float tripCutOct = 0.0f;   // trip modulation already scaled to octaves
    float tripRes = 0.0f;
    float velSens = 0.5f;
    float drift = 0.25f;
    bool  midiPitch = true;
    bool  midiCut = false;
    float pressureOct = 0.0f;  // channel aftertouch -> cutoff
};

// Nonlinear state-variable filter: warm, self-oscillating-ish at max resonance.
struct WarmSvf
{
    float ic1 = 0, ic2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 2;
    void set (float hz, float res, float sr)
    {
        const float g = std::tan (pi * clampf (hz, 16.0f, 0.46f * sr) / sr);
        k  = 2.0f - 1.96f * clampf (res, 0.0f, 1.0f);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    inline float process (float x, int type)
    {
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = softClip (2.0f * v1 - ic1);       // saturating integrator = analogue warmth
        ic2 = 2.0f * v2 - ic2;
        const float low = v2, band = v1, high = x - k * v1 - v2;
        switch (type)
        {
            case 0:  return low;
            case 1:  return high;
            case 2:  return band * k;           // constant peak gain BP
            default: return low + high;
        }
    }
    void reset() { ic1 = ic2 = 0.0f; }
};

class Voice
{
public:
    void prepare (float sampleRate, int index)
    {
        sr = sampleRate;
        idx = index;
        for (int i = 0; i < 8; ++i)
            sources[(size_t) i].prepare (sr, 0xA511u + (uint32_t) (index * 977 + i * 131));
        comb.assign ((size_t) (sr / 15.0f) + 8, 0.0f);
        ctlRate = sr / (float) ctl;
        driftW.prepare (0.25f, ctlRate, 0x51u + (uint32_t) index * 17u);
        driftC.prepare (0.18f, ctlRate, 0x77u + (uint32_t) index * 29u);
        dcBlock.setCutoff (12.0f, sr);
        combDamp.setCutoff (6000.0f, sr);
        loadBank (0);
        reset();
    }

    void reset()
    {
        env = {};
        filt.reset();
        std::fill (comb.begin(), comb.end(), 0.0f);
        writePos = 0;
        active = false;
        note = -1;
    }

    void loadBank (int b)
    {
        if (b == loadedBank) return;
        loadedBank = b;
        for (int i = 0; i < 8; ++i) sources[(size_t) i].setSlot (slotDef (b, i));
    }

    // Start (or retrigger) a note. legato = keep envelope running, just glide.
    void noteOn (int midiNote, float velocity, bool legato, float fromSemis)
    {
        note = midiNote;
        vel = velocity;
        targetSemis = (float) midiNote - 60.0f;
        if (! active)
        {
            curSemis = fromSemis;
            for (auto& s : sources) s.reset();
            filt.reset();
        }
        active = true;
        env.noteOn (legato);
        age = 0;
    }

    void noteOff() { env.noteOff(); }
    void kill()    { env.kill(); active = false; note = -1; }

    bool isActive() const  { return active; }
    bool isGateOn() const  { return env.gate; }
    int  getNote() const   { return note; }
    float getLevel() const { return env.value; }
    float currentSemis() const { return curSemis; }
    int  age = 0;
    float pan = 0.0f;

    // Render n samples (oversampled rate) and ADD into outL/outR.
    void render (const VoiceControl& c, float* outL, float* outR, int n)
    {
        if (! active) return;
        loadBank (c.bank);
        env.setTimes (c.attack, c.decay, c.sustain, c.release, sr);

        const float glideCoef = c.glideSec <= 0.0005f ? 1.0f
                              : 1.0f - std::exp (-1.0f / (c.glideSec * sr * 0.3f));
        const float velGain = 1.0f - c.velSens * (1.0f - vel);
        const float pl = std::sqrt (0.5f * (1.0f - pan)), pr = std::sqrt (0.5f * (1.0f + pan));

        for (int start = 0; start < n; start += ctl)
        {
            const int len = std::min (ctl, n - start);

            // --- control rate -------------------------------------------------
            for (int k = 0; k < len; ++k) curSemis += glideCoef * (targetSemis - curSemis);   // glide
            const float dW = driftW.next (0.25f, ctlRate);   // slow analogue drift
            const float dC = driftC.next (0.18f, ctlRate);
            const float noteSemis = c.midiPitch ? curSemis : 0.0f;
            const float semis = noteSemis + c.pitchSemis + c.drift * 0.25f * dW;
            const float ratio = std::exp2 (semis / 12.0f);
            for (int i = 0; i < 8; ++i)
                if (c.slotGain[i] > 1.0e-4f) sources[(size_t) i].update (ratio);

            float cutOct = c.tripCutOct + c.pressureOct + c.drift * 0.35f * dC
                         + (vel - 0.7f) * c.velSens * 1.5f;
            if (c.midiCut) cutOct += curSemis / 12.0f;
            const float hz = c.cutoffHz * std::exp2 (cutOct);
            filt.set (hz, clampf (c.reso + c.tripRes, 0.0f, 1.0f), sr);

            const float combHz = 261.63f * ratio;
            const float period = clampf (sr / combHz, 2.0f, (float) comb.size() - 4.0f);
            const float fb = 0.55f + 0.444f * std::sqrt (c.tone);
            const float combNorm = std::sqrt (1.0f - fb * fb) * 1.6f;
            const float driveGain = 1.0f + c.drive * 5.0f;
            const float driveComp = 1.0f / (1.0f + c.drive * 1.6f);

            // --- audio rate ---------------------------------------------------
            for (int k = 0; k < len; ++k)
            {
                float x = 0.0f;
                for (int i = 0; i < 8; ++i)
                {
                    const float g = c.slotGain[i];
                    if (g > 1.0e-4f)
                        x += g * sources[(size_t) i].gain() * sources[(size_t) i].process();
                }

                // TONE: tuned comb resonator -> playable pitch from noise
                if (c.tone > 0.001f)
                {
                    float rp = (float) writePos - period;
                    const int sz = (int) comb.size();
                    if (rp < 0) rp += (float) sz;
                    const int i0 = (int) rp;
                    const float fr = rp - (float) i0;
                    const float ym1 = comb[(size_t) ((i0 - 1 + sz) % sz)], y0 = comb[(size_t) i0],
                                y1 = comb[(size_t) ((i0 + 1) % sz)],     y2 = comb[(size_t) ((i0 + 2) % sz)];
                    // 4-point Hermite interpolation
                    const float c1 = 0.5f * (y1 - ym1);
                    const float c2 = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
                    const float c3 = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
                    const float d = ((c3 * fr + c2) * fr + c1) * fr + y0;
                    const float y = x + fb * combDamp.lp (d);
                    comb[(size_t) writePos] = softClip (y * 0.5f) * 2.0f;
                    writePos = (writePos + 1) % sz;
                    x = x * (1.0f - c.tone) + y * combNorm * c.tone;
                }

                // filter with drive
                const float driven = softClip (x * driveGain * 0.5f) * 2.0f * driveComp;
                float y = filt.process (driven, c.filterType);
                y = dcBlock.hp (y);

                const float e = env.next();
                const float v = y * e * velGain;
                outL[start + k] += v * pl;
                outR[start + k] += v * pr;
            }
        }

        ++age;
        if (env.idle()) { active = false; note = -1; }
    }

private:
    static constexpr int ctl = 16;
    float sr = 48000.0f, ctlRate = 3000.0f;
    int idx = 0, loadedBank = -1;
    std::array<Source, 8> sources;
    ADSREnv env;
    WarmSvf filt;
    OnePole dcBlock, combDamp;
    std::vector<float> comb;
    int writePos = 0;
    Wander driftW, driftC;
    bool active = false;
    int note = -1;
    float vel = 1.0f, curSemis = 0.0f, targetSemis = 0.0f;
};
} // namespace zdsp
