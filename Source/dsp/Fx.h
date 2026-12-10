#pragma once
#include "DspUtil.h"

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
