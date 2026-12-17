#pragma once
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace zdsp
{
constexpr float pi    = 3.14159265358979f;
constexpr float twoPi = 6.28318530717959f;

inline float clampf (float x, float lo, float hi) { return std::min (hi, std::max (lo, x)); }

// Smooth saturator, |out| < 1, tanh-like with cheap rational form.
inline float softClip (float x)
{
    x = clampf (x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

// Fast deterministic white-noise generator (xorshift32).
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    void seed (uint32_t v) { s = v ? v : 0x1234567u; }
    inline uint32_t nextU() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline float bi()  { return (float) (int32_t) nextU() * 4.6566129e-10f; }      // [-1, 1)
    inline float uni() { return (float) (nextU() >> 8) * (1.0f / 16777216.0f); }  // [0, 1)
};

// One-pole low-pass
struct OnePole
{
    float z = 0.0f, a = 1.0f;
    void setCutoff (float hz, float sr) { a = 1.0f - std::exp (-twoPi * std::min (hz, 0.49f * sr) / sr); }
    inline float lp (float x) { z += a * (x - z); return z; }
    inline float hp (float x) { return x - lp (x); }
    void reset (float v = 0.0f) { z = v; }
};

// Linear, cheap state-variable filter (Simper/Cytomic TPT form).
struct Svf
{
    float ic1 = 0.0f, ic2 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, k = 1.0f;
    float low = 0.0f, band = 0.0f, high = 0.0f;

    void set (float hz, float q, float sr)
    {
        const float g = std::tan (pi * clampf (hz, 5.0f, 0.47f * sr) / sr);
        k  = 1.0f / std::max (0.05f, q);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    inline void tick (float v0)
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        low = v2; band = v1; high = v0 - k * v1 - v2;
    }
    void reset() { ic1 = ic2 = 0.0f; }
};

// Smoothed random walk ("analog wander"), output roughly in [-1, 1].
struct Wander
{
    Rng rng; float target = 0.0f, value = 0.0f, phase = 1.0f;
    OnePole s1, s2;
    void prepare (float rateHz, float sr, uint32_t seed)
    {
        rng.seed (seed);
        s1.setCutoff (rateHz * 1.2f, sr);
        s2.setCutoff (rateHz * 1.2f, sr);
    }
    inline float next (float rateHz, float sr)
    {
        phase += rateHz / sr;
        if (phase >= 1.0f) { phase -= 1.0f; target = rng.bi(); }
        value = s2.lp (s1.lp (target)) * 1.4f;
        return value;
    }
};

// PolyBLEP correction for naive saw/square
inline float polyBlep (float t, float dt)
{
    if (t < dt)        { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

struct BlepSaw
{
    float ph = 0.0f;
    inline float next (float dt)
    {
        ph += dt; if (ph >= 1.0f) ph -= 1.0f;
        return 2.0f * ph - 1.0f - polyBlep (ph, dt);
    }
};

// ADSR-less analogue AR envelope with RC-style curves (gate driven).
struct AREnv
{
    float value = 0.0f, atkCoef = 0.0f, relCoef = 0.0f;
    bool gate = false;
    void setTimes (float attackS, float releaseS, float sr)
    {
        atkCoef = 1.0f - std::exp (-1.0f / (std::max (0.0005f, attackS) * sr * 0.6f));
        relCoef = 1.0f - std::exp (-1.0f / (std::max (0.001f, releaseS) * sr * 0.22f));
    }
    inline float next()
    {
        if (gate) { value += atkCoef * (1.25f - value); if (value > 1.0f) value = 1.0f; }
        else        value -= relCoef * value;
        return value;
    }
    bool idle() const { return ! gate && value < 1.0e-5f; }
};

// Analogue ADSR with RC-style curves. Every stage starts from the current value,
// so retriggers and parameter changes never jump (no clicks). With sustain = 1
// it behaves exactly like the old AR envelope (backward compatible presets).
struct ADSREnv
{
    enum Stage { Idle, Attack, Decay, Release };
    float value = 0.0f, atkCoef = 0.0f, decCoef = 0.0f, relCoef = 0.0f, sus = 1.0f;
    Stage stage = Idle;
    bool gate = false;

    void setTimes (float attackS, float decayS, float sustain, float releaseS, float sr)
    {
        atkCoef = 1.0f - std::exp (-1.0f / (std::max (0.0005f, attackS) * sr * 0.6f));
        decCoef = 1.0f - std::exp (-1.0f / (std::max (0.001f, decayS) * sr * 0.22f));
        relCoef = 1.0f - std::exp (-1.0f / (std::max (0.001f, releaseS) * sr * 0.22f));
        sus = clampf (sustain, 0.0f, 1.0f);
    }
    void noteOn (bool legato)
    {
        gate = true;
        if (! legato || stage == Idle || stage == Release) stage = Attack;
    }
    void noteOff() { gate = false; if (stage != Idle) stage = Release; }
    void kill()    { gate = false; stage = Idle; value = 0.0f; }

    inline float next()
    {
        switch (stage)
        {
            case Attack:
                value += atkCoef * (1.25f - value);
                if (value >= 1.0f) { value = 1.0f; stage = Decay; }
                break;
            case Decay:   value += decCoef * (sus - value); break;
            case Release: value -= relCoef * value; if (value < 1.0e-5f) { value = 0.0f; stage = Idle; } break;
            case Idle:    break;
        }
        return value;
    }
    bool idle() const { return stage == Idle; }
};
} // namespace zdsp
