#pragma once
#include "DspUtil.h"
#include <vector>

namespace zdsp
{
// ---------------------------------------------------------------------------
// TRIP – slow modulation source. Pendulum = swinging sine, Random = smooth S&H.
// "Fuzzy" adds jitter to both the speed and the value.
// ---------------------------------------------------------------------------
class Trip
{
public:
    void prepare (uint32_t seed, float controlRate) { rng.seed (seed); ctlRate = controlRate; fuzzW.prepare (5.0f, ctlRate, seed + 3u); }

    // call per block; returns value in [-1, 1]
    float advance (float speedHz, float fuzzy, int mode, float blockSec)
    {
        const float jitter = fuzzW.next (5.0f, ctlRate);
        const float sp = speedHz * (1.0f + fuzzy * 0.9f * jitter);
        phase += sp * blockSec;
        if (phase >= 1.0f)
        {
            phase -= std::floor (phase);
            prevTarget = target;
            target = rng.bi();
        }
        float v;
        if (mode == 0)          // pendulum: sine with a slight "hanging" at the turning points
        {
            const float s = std::sin (twoPi * phase);
            v = s * (1.15f - 0.15f * s * s);
        }
        else                    // random: cosine-interpolated sample & hold
        {
            const float t = 0.5f - 0.5f * std::cos (pi * phase);
            v = prevTarget + (target - prevTarget) * t;
        }
        value = clampf (v + fuzzy * 0.35f * jitter, -1.0f, 1.0f);
        return value;
    }

    float value = 0.0f;
private:
    Rng rng; Wander fuzzW;
    float phase = 0.0f, target = 0.0f, prevTarget = 0.0f, ctlRate = 1500.0f;
};

// ---------------------------------------------------------------------------
// CRUSHER – bit reduction + sample-rate reduction, with dry/wet.
// ---------------------------------------------------------------------------
class Crusher
{
public:
    void reset() { holdL = holdR = 0.0f; counter = 1.0e9f; }
    void process (float* L, float* R, int n, float bits, float downs, float mix)
    {
        if (mix <= 0.0005f) return;
        const float levels = std::exp2 (bits - 1.0f);
        const float inv = 1.0f / levels;
        for (int i = 0; i < n; ++i)
        {
            counter += 1.0f;
            if (counter >= downs)
            {
                counter -= downs;
                if (counter >= downs) counter = 0.0f;
                holdL = std::round (clampf (L[i], -1.0f, 1.0f) * levels) * inv;
                holdR = std::round (clampf (R[i], -1.0f, 1.0f) * levels) * inv;
            }
            L[i] += mix * (holdL - L[i]);
            R[i] += mix * (holdR - R[i]);
        }
    }
private:
    float holdL = 0.0f, holdR = 0.0f, counter = 1.0e9f;
};

// ---------------------------------------------------------------------------
// WARMTH – tape/transformer style: low bump, asymmetric soft saturation,
// gentle top roll-off. Runs at the oversampled rate.
// ---------------------------------------------------------------------------
class Warmth
{
public:
    void prepare (float sr)
    {
        fs = sr;
        for (auto* f : { &bumpL, &bumpR }) f->setCutoff (110.0f, sr);
        for (auto* f : { &dcL, &dcR })     f->setCutoff (8.0f, sr);
    }
    void reset() { bumpL.reset(); bumpR.reset(); topL.reset(); topR.reset(); dcL.reset(); dcR.reset(); }

    void process (float* L, float* R, int n, float amount)
    {
        const float top = 20000.0f - 12000.0f * amount;
        topL.setCutoff (top, fs); topR.setCutoff (top, fs);
        const float drive = 1.0f + amount * 3.5f;
        const float comp = 1.0f / (1.0f + amount * 1.2f);
        const float bias = 0.12f * amount;
        auto proc = [&] (float x, OnePole& bump, OnePole& tp, OnePole& dc)
        {
            x += bump.lp (x) * 0.35f * amount;                       // head bump
            float y = softClip ((x + bias) * drive) - softClip (bias * drive);
            y = tp.lp (y) * comp;
            return dc.hp (y);
        };
        for (int i = 0; i < n; ++i)
        {
            L[i] = proc (L[i], bumpL, topL, dcL);
            R[i] = proc (R[i], bumpR, topR, dcR);
        }
    }
private:
    float fs = 96000.0f;
    OnePole bumpL, bumpR, topL, topR, dcL, dcR;
};

// ---------------------------------------------------------------------------
// SELF-OSCILLATION LOOP (AUTOPILOT)
// A real feedback circuit, like a no-input mixer or a patched test oscillator:
// delay line -> resonant band-pass -> saturating amplifier -> back into the
// delay. Above a loop gain of ~1 it starts to oscillate by itself (a tiny
// noise floor kicks it off, like thermal noise in hardware). Amplitude is held
// by the saturator and an AGC, so it can never run away or go numerically
// unstable. Two loops with slightly different delays give stereo.
// Runs at the oversampled rate; costs nothing when amount == 0.
// ---------------------------------------------------------------------------
class SelfOsc
{
public:
    void prepare (float sampleRate, uint32_t seed)
    {
        sr = sampleRate;
        const size_t len = (size_t) (sr * 0.06f) + 8;
        for (auto& c : ch)
        {
            c.buf.assign (len, 0.0f);
            c.pos = 0; c.agc = 1.0f; c.env = 0.0f;
            c.bp.reset();
            c.dc.setCutoff (15.0f, sr); c.dc.reset();
            c.delaySm = 0.005f * sr;
        }
        rng.seed (seed);
        amountSm = 0.0f;
    }

    bool isActive() const { return amountSm > 1.0e-5f; }

    // amount: 0..1 crossfade (0 = loop off), feedback: 0..1 (> ~0.45 = self-oscillation)
    // pos: 0..1 dial position (tunes the loop), motion: -1..1 slow modulation
    void process (float* L, float* R, int n, float amount, float feedback, float pos, float motion)
    {
        if (amount <= 0.0f && amountSm < 1.0e-5f) { amountSm = 0.0f; return; }

        const float loopGain = 0.45f + 1.9f * feedback;                    // starts to oscillate at feedback ~0.4
        const float bpHz     = 90.0f * std::exp2 (6.2f * clampf (pos + 0.12f * motion, 0.0f, 1.0f));   // 90 Hz .. 6.6 kHz
        const float q        = 0.9f + 2.6f * feedback;
        const float baseDel  = (0.0012f + 0.022f * (0.5f + 0.5f * motion) * (0.3f + 0.7f * (1.0f - pos))) * sr;
        const float ampTarget = 0.30f;
        const float smallGain = loopGain * 1.4f * 0.72f;                    // loop gain for small signals
        const float minAgc = smallGain > 1.0f ? std::min (1.0f, 1.08f / smallGain) : 1.0f;
        const float agcSm = 1.0f - std::exp (-1.0f / (0.05f * sr));
        const float aSm = 1.0f - std::exp (-1.0f / (0.015f * sr));         // 15 ms on/off ramp
        const float dSm = 1.0f - std::exp (-1.0f / (0.080f * sr));         // delay glide
        const float envA = 1.0f - std::exp (-1.0f / (0.005f * sr));
        const float envR = 1.0f - std::exp (-1.0f / (0.120f * sr));

        for (int c = 0; c < 2; ++c)
            ch[c].bp.set (bpHz * (c == 0 ? 1.0f : 1.013f), q, sr);

        for (int i = 0; i < n; ++i)
        {
            amountSm += aSm * (amount - amountSm);
            const float floorNoise = rng.bi() * 2.0e-4f;                  // "thermal" noise starts the loop
            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch[c];
                float* io = c == 0 ? L : R;
                s.delaySm += dSm * ((baseDel * (c == 0 ? 1.0f : 1.07f)) - s.delaySm);
                const int sz = (int) s.buf.size();
                float rp = (float) s.pos - clampf (s.delaySm, 2.0f, (float) sz - 3.0f);
                if (rp < 0.0f) rp += (float) sz;
                const int i0 = (int) rp;
                const float fr = rp - (float) i0;
                const float d = s.buf[(size_t) i0] + fr * (s.buf[(size_t) ((i0 + 1) % sz)] - s.buf[(size_t) i0]);

                s.bp.tick (d);
                const float band = s.bp.band * s.bp.k;                      // unity-peak band-pass
                const float y = softClip (band * loopGain * s.agc * 1.4f) * 0.72f;

                // AGC: holds the oscillation at a steady, safe level. It never pulls the
                // loop below unity gain, so the oscillation cannot die and restart (no pumping).
                const float a = std::abs (y);
                s.env += (a > s.env ? envA : envR) * (a - s.env);
                const float want = clampf (ampTarget / std::max (1.0e-4f, s.env), minAgc, 1.0f);
                s.agc += agcSm * (want - s.agc);

                // the instrument's own sound is injected into the loop as well
                const float in = y + io[i] * 0.35f * amountSm + floorNoise;
                s.buf[(size_t) s.pos] = s.dc.hp (in);
                s.pos = (s.pos + 1) % sz;

                io[i] += y * amountSm * 0.9f;
            }
        }
    }

private:
    struct Chan { std::vector<float> buf; int pos = 0; Svf bp; OnePole dc; float agc = 1.0f, env = 0.0f, delaySm = 100.0f; };
    Chan ch[2];
    Rng rng;
    float sr = 96000.0f, amountSm = 0.0f;
};

// ---------------------------------------------------------------------------
// WIDTH – mono-compatible stereo widener: side signal built from decorrelating
// all-pass chains of the mid signal.
// ---------------------------------------------------------------------------
class Width
{
public:
    void reset() { for (auto& a : ap) a = {}; }
    void process (float* L, float* R, int n, float width)
    {
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (L[i] + R[i]);
            float s = 0.5f * (L[i] - R[i]);
            float d = m;
            for (int k = 0; k < 4; ++k) d = ap[k].process (d, coefs[k]);
            s += d * width * 0.7f;
            s *= 0.6f + 0.8f * width;
            L[i] = m + s;
            R[i] = m - s;
        }
    }
private:
    struct AP1 { float x1 = 0, y1 = 0; float process (float x, float a) { const float y = -a * x + x1 + a * y1; x1 = x; y1 = y; return y; } };
    AP1 ap[4];
    const float coefs[4] = { 0.62f, -0.35f, 0.81f, -0.54f };
};
} // namespace zdsp
