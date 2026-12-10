#pragma once
#include "DspUtil.h"
#include <array>

// ============================================================================
//  ZUJKA SINT sound sources.
//  Everything is synthesised in real time – no samples. Each source receives a
//  "ratio": the playback/pitch ratio relative to middle C, so tonal sources play
//  in tune and textural ones speed up / slow down like varispeed tape.
// ============================================================================
namespace zdsp
{
enum class Algo
{
    White, Pink, Brown, Hum, Crackle, Radio, Geiger, Wind,
    Beat, Sweep, Metal, Tape, Rain, Pulse, Squeal, Motor, Data, Drone,
    Blue, Violet, Velvet, Lfsr, Clip, Clicks, Glitch
};

struct SlotDef { Algo algo; float p1, p2, gain; const char* name; };

// 4 banks x 8 slots
inline const SlotDef& slotDef (int bank, int slot)
{
    static const SlotDef banks[4][8] =
    {
        { // LAB – the colours of noise from the generator bench
            { Algo::White,   0.50f, 0.0f, 0.55f, "WHITE"   },
            { Algo::Pink,    0.50f, 0.0f, 0.80f, "PINK"    },
            { Algo::Brown,   0.40f, 0.0f, 1.00f, "BROWN"   },
            { Algo::Blue,    0.50f, 0.0f, 0.90f, "BLUE"    },
            { Algo::Violet,  0.50f, 0.0f, 0.60f, "VIOLET"  },
            { Algo::Velvet,  0.50f, 0.0f, 0.80f, "VELVET"  },
            { Algo::Lfsr,    0.70f, 0.0f, 0.35f, "DIGITAL" },
            { Algo::Hum,     0.50f, 0.3f, 0.60f, "HUM"     } },
        { // ETHER – radio and air
            { Algo::Radio,   0.50f, 0.5f, 0.80f, "SHORTWAVE" },
            { Algo::Data,    0.40f, 0.3f, 0.75f, "MODEM"   },
            { Algo::Wind,    0.40f, 0.5f, 0.90f, "WIND"    },
            { Algo::Squeal,  0.20f, 0.9f, 1.20f, "FEEDBACK"},
            { Algo::Beat,    1.00f, 0.9f, 0.50f, "HETERO"  },
            { Algo::Radio,   0.90f, 0.1f, 0.80f, "NUMBERS" },
            { Algo::Metal,   0.30f, 0.6f, 2.00f, "ANTENNA" },
            { Algo::White,   0.15f, 1.0f, 0.70f, "STATIC"  } },
        { // MAGNET – coils, motors, fields, overloads
            { Algo::Hum,     0.10f, 0.9f, 0.60f, "MAINS"   },
            { Algo::Motor,   0.50f, 0.5f, 0.70f, "MOTOR"   },
            { Algo::Metal,   0.70f, 0.2f, 2.00f, "COIL"    },
            { Algo::Geiger,  0.40f, 0.5f, 0.80f, "GEIGER"  },
            { Algo::Tape,    0.50f, 0.6f, 0.90f, "TAPE"    },
            { Algo::Pulse,   0.90f, 0.8f, 1.30f, "RELAY"   },
            { Algo::Clip,    0.60f, 0.5f, 0.45f, "CLIP"    },
            { Algo::Brown,   0.10f, 0.0f, 1.00f, "RUMBLE"  } },
        { // DUST – crackle, clicks and dirt
            { Algo::Crackle, 0.40f, 0.4f, 1.60f, "VINYL"   },
            { Algo::Clicks,  0.50f, 0.5f, 0.70f, "CLICKS"  },
            { Algo::Tape,    0.20f, 0.2f, 0.90f, "HISS"    },
            { Algo::Crackle, 0.95f, 0.9f, 0.70f, "FIRE"    },
            { Algo::Geiger,  0.90f, 0.9f, 0.70f, "SPARKS"  },
            { Algo::Glitch,  0.50f, 0.5f, 0.55f, "GLITCH"  },
            { Algo::Rain,    0.50f, 0.5f, 0.70f, "RAIN"    },
            { Algo::Pink,    0.10f, 1.0f, 0.90f, "SURF"    } },
    };
    return banks[bank & 3][slot & 7];
}

inline const char* bankName (int b)
{
    static const char* n[] = { "LAB", "ETHER", "MAGNET", "DUST" };
    return n[b & 3];
}

class Source
{
public:
    void prepare (float sampleRate, uint32_t seed)
    {
        sr = sampleRate;
        rng.seed (seed);
        w1.prepare (0.4f, sr, seed * 3u + 1u);
        w2.prepare (2.0f, sr, seed * 7u + 5u);
        w3.prepare (0.07f, sr, seed * 11u + 9u);
        reset();
    }

    void reset()
    {
        b0 = b1 = b2 = b3 = b4 = b5 = b6 = 0.0f;
        lp1.reset(); lp2.reset(); hp1.reset();
        for (auto& f : bank) f.reset();
        f1.reset(); f2.reset();
        ph1 = rng.uni(); ph2 = rng.uni(); ph3 = rng.uni(); ph4 = rng.uni();
        env = 0.0f; hold = 0.0f; counter = 0.0f; bit = 0.0f;
        for (auto& s : saws) s.ph = rng.uni();
    }

    void setSlot (const SlotDef& d) { def = d; }

    // Must be called at "control rate" (every few samples) before process().
    void update (float ratio)
    {
        r = ratio;
        switch (def.algo)
        {
            case Algo::White:  lp1.setCutoff (2000.0f + 18000.0f * def.p1 * std::sqrt (r), sr); break;
            case Algo::Brown:  lp1.setCutoff (15.0f + 140.0f * def.p1 * r, sr); lp2.setCutoff (30.0f * r + 10.0f, sr); break;
            case Algo::Wind:   // filter coefficients at control rate only (CPU)
                f1.set (523.25f * r * (0.6f + 0.8f * (0.5f + 0.5f * w3.value)) * (0.6f + def.p1), 1.5f + 12.0f * def.p2, sr);
                break;
            case Algo::Radio:
                f1.set ((700.0f + 1600.0f * def.p1) * std::sqrt (r) * (1.0f + 0.35f * w3.value), 1.2f, sr);
                break;
            case Algo::Metal:
            {
                static const float ratios[4] = { 1.0f, 2.756f, 5.404f, 8.933f };
                const float f0 = 130.81f * r * (1.0f + def.p1);
                for (int i = 0; i < 4; ++i) bank[(size_t) i].set (f0 * ratios[i], 60.0f + 300.0f * (1.0f - def.p2), sr);
                break;
            }
            case Algo::Tape:   lp1.setCutoff (40.0f * r, sr); hp1.setCutoff (1500.0f + 3000.0f * def.p1, sr); break;
            case Algo::Motor:  lp1.setCutoff (300.0f + 1200.0f * def.p1 * std::sqrt (r), sr); break;
            case Algo::Drone:  lp1.setCutoff (std::min (900.0f + 4000.0f * def.p1, 0.4f * sr) * std::sqrt (r), sr); break;
            case Algo::Pulse:  f1.set (1500.0f * r * (0.5f + def.p2), 6.0f, sr); break;
            case Algo::Geiger: hp1.setCutoff (1200.0f, sr); break;
            case Algo::Crackle:hp1.setCutoff (300.0f, sr); lp1.setCutoff (60.0f * r, sr); break;
            case Algo::Pink: case Algo::Hum: case Algo::Beat: case Algo::Sweep:
            case Algo::Rain: case Algo::Squeal: case Algo::Data:
            case Algo::Blue: case Algo::Violet: case Algo::Velvet: case Algo::Lfsr:
            case Algo::Clicks: break;
            case Algo::Clip:   lp1.setCutoff (60.0f * r, sr); lp2.setCutoff (3000.0f + 9000.0f * def.p2, sr); break;
            case Algo::Glitch: lp1.setCutoff (300.0f * r, sr); break;
        }
    }

    inline float process()
    {
        switch (def.algo)
        {
            case Algo::White:   return white();
            case Algo::Pink:    return pink();
            case Algo::Brown:   return brown();
            case Algo::Hum:     return hum();
            case Algo::Crackle: return crackle();
            case Algo::Radio:   return radio();
            case Algo::Geiger:  return geiger();
            case Algo::Wind:    return wind();
            case Algo::Beat:    return beat();
            case Algo::Sweep:   return sweep();
            case Algo::Metal:   return metal();
            case Algo::Tape:    return tape();
            case Algo::Rain:    return rain();
            case Algo::Pulse:   return pulse();
            case Algo::Squeal:  return squeal();
            case Algo::Motor:   return motor();
            case Algo::Data:    return data();
            case Algo::Drone:   return drone();
            case Algo::Blue:    return blue();
            case Algo::Violet:  return violet();
            case Algo::Velvet:  return velvet();
            case Algo::Lfsr:    return lfsrNoise();
            case Algo::Clip:    return clip();
            case Algo::Clicks:  return clicks();
            case Algo::Glitch:  return glitch();
        }
        return 0.0f;
    }

    float gain() const { return def.gain; }

private:
    // ---- helpers ----------------------------------------------------------
    inline float osc (float& ph, float hz)
    {
        ph += hz / sr; ph -= std::floor (ph);
        return std::sin (twoPi * ph);
    }

    // ---- algorithms -------------------------------------------------------
    float white()
    {
        const float w = rng.bi();
        const float lp = lp1.lp (w);
        float out = lp * 1.2f;
        if (def.p2 > 0.5f)                              // "static": bursty crackle
            out *= 0.35f + 0.65f * std::abs (w2.next (6.0f * r, sr));
        return out;
    }

    float pink()
    {
        const float w = rng.bi();
        b0 = 0.99886f * b0 + w * 0.0555179f;
        b1 = 0.99332f * b1 + w * 0.0750759f;
        b2 = 0.96900f * b2 + w * 0.1538520f;
        b3 = 0.86650f * b3 + w * 0.3104856f;
        b4 = 0.55000f * b4 + w * 0.5329522f;
        b5 = -0.7616f * b5 - w * 0.0168980f;
        float p = (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f) * 0.11f;
        b6 = w * 0.115926f;
        if (def.p2 > 0.5f)                              // "surf": slow swelling waves
        {
            const float sw = 0.5f + 0.5f * w3.next (0.25f * r, sr);
            p *= 0.15f + 1.1f * sw * sw;
        }
        return p * 1.6f;
    }

    float brown()
    {
        const float w = rng.bi();
        const float a = lp1.lp (w);
        const float b = lp2.lp (a * 3.0f);
        return softClip ((a * 9.0f + b * 14.0f) * (0.7f + 0.3f * def.p1));
    }

    float hum()
    {
        // mains buzz tuned to the note (C2 at ratio 1), with jittery amplitude
        const float f0 = 65.406f * r * (1.0f + 0.002f * w2.next (3.0f, sr));
        const float s = osc (ph1, f0);
        const float rect = std::abs (s) - 0.63662f;                     // full wave rectified hum
        const float buzz = softClip (s * (1.5f + 4.0f * def.p2));
        const float amp = 0.75f + 0.25f * w1.next (1.3f, sr);
        const float hiss = rng.bi() * 0.04f * (0.5f + 0.5f * rect);
        return (buzz * 0.55f + rect * 0.6f * def.p1 + hiss) * amp;
    }

    float crackle()
    {
        const float density = (8.0f + 180.0f * def.p1 * def.p1) * r;
        if (rng.uni() < density / sr)
        {
            const float u = rng.uni();
            env += (rng.bi() > 0.0f ? 1.0f : -1.0f) * (0.2f + 0.8f * u * u * u);
        }
        env *= 0.92f - 0.2f * def.p2 * 0.3f;
        const float click = hp1.hp (env);
        const float rumble = lp1.lp (rng.bi()) * 3.0f * def.p2;         // fire / turntable rumble
        const float hiss = rng.bi() * 0.012f;
        return click * 1.6f + rumble + hiss;
    }

    float radio()
    {
        // band-limited static with fading + a drifting heterodyne whistle
        w3.next (0.15f, sr);
        f1.tick (rng.bi());
        const float fade = 0.5f + 0.5f * w1.next (0.7f, sr);
        const float stat = f1.band * (0.25f + 1.2f * fade * fade);
        const float whistleHz = 523.25f * r * (1.0f + 0.012f * w3.value + 0.004f * w2.next (1.5f, sr));
        const float whistle = osc (ph1, whistleHz) * (0.15f + 0.4f * def.p2) * (1.0f - fade * 0.6f);
        // "numbers station" style: AM keyed carrier
        float keyed = 0.0f;
        if (def.p1 > 0.8f)
        {
            counter += 2.5f * r / sr;
            if (counter >= 1.0f) { counter -= 1.0f; bit = rng.uni() > 0.4f ? 1.0f : 0.0f; }
            hold += 0.002f * (bit - hold);
            keyed = osc (ph2, 880.0f * r) * hold * 0.35f;
        }
        return stat * 1.4f + whistle + keyed;
    }

    float geiger()
    {
        const float density = (2.0f + 60.0f * def.p1 * def.p1) * r;
        if (rng.uni() < density / sr) env = 0.6f + 0.4f * rng.uni();
        env *= 0.9965f - 0.006f * def.p2;
        const float burst = hp1.hp (rng.bi() * env);
        return burst * 2.2f + rng.bi() * 0.004f;
    }

    float wind()
    {
        const float gust = 0.5f + 0.5f * w1.next (0.3f * r, sr);
        w3.next (0.2f, sr);
        f1.tick (rng.bi());
        return f1.band * (0.2f + gust * gust * 1.4f) * (1.0f + def.p2);
    }

    float beat()
    {
        // two test-tone generators slightly apart -> beating
        const float f0 = 261.63f * r * (def.p1 > 0.5f ? 2.0f : 1.0f);
        const float detune = 0.6f + 6.0f * def.p2 * def.p2;
        const float a = osc (ph1, f0);
        const float b = osc (ph2, f0 + detune * (1.0f + 0.3f * w3.next (0.1f, sr)));
        return (a + b) * 0.45f + rng.bi() * 0.01f;
    }

    float sweep()
    {
        // function generator in log sweep mode
        ph3 += (0.03f + 0.5f * def.p1) / sr;
        if (ph3 >= 1.0f) ph3 -= 1.0f;
        const float tri = ph3 < 0.5f ? ph3 * 2.0f : 2.0f - ph3 * 2.0f;
        const float hz = 130.81f * r * std::exp2 (tri * 4.0f);
        return osc (ph1, hz) * 0.6f;
    }

    float metal()
    {
        float exc = rng.bi() * 0.02f;
        if (rng.uni() < (3.0f + 25.0f * def.p2) * r / sr) exc += rng.bi() * 3.0f;
        float out = 0.0f;
        for (int i = 0; i < 4; ++i)
        {
            bank[(size_t) i].tick (exc);
            out += bank[(size_t) i].band * (i == 0 ? 1.0f : 0.6f / (float) i);
        }
        return softClip (out * 0.9f);
    }

    float tape()
    {
        const float flutter = 1.0f + 0.15f * w2.next (6.0f * r, sr) + 0.1f * w1.value;
        const float hiss = hp1.hp (rng.bi()) * 0.8f * flutter;
        const float rumble = lp1.lp (rng.bi()) * 6.0f * def.p2;
        return hiss + rumble;
    }

    float rain()
    {
        if (rng.uni() < (150.0f + 900.0f * def.p1) * r / sr)
        {
            f1.set ((1500.0f + 6000.0f * rng.uni()) * std::sqrt (r), 8.0f, sr);
            env = 1.0f;
        }
        env *= 0.995f;
        f1.tick (env * rng.bi() * 0.25f + (rng.uni() < 0.002f ? env : 0.0f));
        return f1.band * 3.0f + rng.bi() * 0.02f * def.p2;
    }

    float pulse()
    {
        const float rate = (2.0f + 14.0f * def.p1) * r;
        counter += rate * (1.0f + 0.25f * def.p2 * w2.next (1.0f, sr)) / sr;
        float imp = 0.0f;
        if (counter >= 1.0f) { counter -= 1.0f; imp = 1.0f; }
        f1.tick (imp * 4.0f);
        return softClip (f1.band * 3.0f);
    }

    float squeal()
    {
        const float hz = 1046.5f * r * (1.0f + 0.006f * w2.next (5.0f, sr) + 0.02f * def.p2 * w3.next (0.3f, sr));
        const float s = osc (ph1, hz + osc (ph2, hz * 1.5f) * hz * 0.3f * def.p1);
        const float a = 0.5f + 0.5f * w1.next (0.9f, sr);
        return softClip (s * 1.6f) * (0.15f + 0.85f * a * a) * 0.6f;
    }

    float motor()
    {
        const float hz = 32.703f * r * (1.0f + 0.01f * w1.next (0.5f, sr));
        float s = saws[0].next (std::min (0.45f, hz / sr));
        s += 0.5f * saws[1].next (std::min (0.45f, hz * 2.003f / sr));
        const float am = 0.6f + 0.4f * w2.next (4.0f * r, sr);
        const float grit = rng.bi() * 0.15f * (0.5f + 0.5f * s);
        return lp1.lp ((s * 0.6f + grit) * am) * 1.6f;
    }

    float data()
    {
        const float baud = (60.0f + 600.0f * def.p1) * r;
        counter += baud / sr;
        if (counter >= 1.0f) { counter -= 1.0f; bit = rng.uni() > 0.5f ? 1.0f : 0.0f; }
        const float hz = (bit > 0.5f ? 2093.0f : 1174.66f) * r;
        const float s = softClip (osc (ph1, hz) * 2.0f);
        return s * 0.35f + rng.bi() * 0.03f * (1.0f + def.p2);
    }

    float drone()
    {
        const float hz = 130.81f * r;
        float s = 0.0f;
        const float det[3] = { 1.0f, 1.0f + 0.0045f * (0.3f + def.p2), 1.0f - 0.0052f * (0.3f + def.p2) };
        for (int i = 0; i < 3; ++i)
            s += saws[(size_t) i].next (std::min (0.45f, hz * det[i] * (1.0f + 0.001f * w3.value) / sr));
        w3.next (0.2f, sr);
        return lp1.lp (s * 0.33f) * 1.2f;
    }

    // ---- extra noise colours and digital dirt -------------------------------
    float blue()                          // +3 dB/oct: differentiated pink
    {
        const float p = pink() * 0.6f;
        const float d = p - hold; hold = p;
        return d * 2.2f;
    }

    float violet()                        // +6 dB/oct: differentiated white
    {
        const float w = rng.bi();
        const float d = w - hold; hold = w;
        return d * 0.5f;
    }

    float velvet()                        // sparse random +/-1 impulses
    {
        const float density = (400.0f + 4000.0f * def.p1) * r;
        if (rng.uni() < density / sr) return rng.bi() > 0.0f ? 0.9f : -0.9f;
        return 0.0f;
    }

    float lfsrNoise()                     // 15-bit LFSR "8-bit console" noise
    {
        lfsrPhase += (500.0f + 12000.0f * def.p1 * def.p1) * r / sr;
        while (lfsrPhase >= 1.0f)
        {
            lfsrPhase -= 1.0f;
            const uint32_t bitv = ((lfsr >> 0) ^ (lfsr >> (def.p2 > 0.5f ? 6 : 1))) & 1u;
            lfsr = (lfsr >> 1) | (bitv << 14);
            bit = (lfsr & 1u) ? 1.0f : -1.0f;
        }
        return bit;
    }

    float clip()                          // noise slammed into a hard clipper, with bursts and drop-outs
    {
        const float gate = w1.next (1.8f * r, sr);
        const float src = rng.bi() * 0.5f + lp1.lp (rng.bi()) * 12.0f;
        const float gain = 4.0f + 40.0f * def.p1 * (0.5f + 0.5f * gate);
        float y = clampf (src * gain, -1.0f, 1.0f);
        if (gate < -0.55f) y *= 0.05f;                                   // drop-out
        return lp2.lp (y) * 0.9f;
    }

    float clicks()                        // digital clicks: DC steps and single-sample spikes
    {
        const float density = (3.0f + 90.0f * def.p1 * def.p1) * r;
        float spike = 0.0f;
        if (rng.uni() < density / sr)
        {
            if (rng.uni() < 0.5f) env = rng.bi() * 0.8f;                   // DC step
            else spike = rng.bi() > 0.0f ? 1.0f : -1.0f;                  // spike
        }
        env *= 0.9992f;                                                   // slow return
        return env + spike + rng.bi() * 0.003f * def.p2;
    }

    float glitch()                        // hard-cut segments of different dirt
    {
        counter -= 1.0f;
        if (counter <= 0.0f)
        {
            counter = sr * (0.004f + 0.09f * rng.uni() * (1.2f - def.p1)) / std::max (0.25f, r);
            mode = (int) (rng.uni() * 5.0f);
            hold = rng.bi();
        }
        switch (mode)
        {
            case 0:  return 0.0f;                                         // silence
            case 1:  return rng.bi() * 0.8f;                              // white burst
            case 2:  return clampf (lp1.lp (rng.bi()) * 30.0f, -0.8f, 0.8f); // clipped rumble
            case 3:  return lfsrNoise() * 0.5f;                           // digital
            default: return hold;                                         // frozen DC
        }
    }

    // ---- state ------------------------------------------------------------
    SlotDef def { Algo::White, 0.5f, 0.0f, 1.0f, "" };
    float sr = 48000.0f, r = 1.0f;
    Rng rng;
    Wander w1, w2, w3;
    OnePole lp1, lp2, hp1;
    Svf f1, f2;
    std::array<Svf, 4> bank;
    std::array<BlepSaw, 3> saws;
    float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    float ph1 = 0, ph2 = 0, ph3 = 0, ph4 = 0;
    float env = 0, hold = 0, counter = 0, bit = 0;
    uint32_t lfsr = 0x4001u;
    float lfsrPhase = 0.0f;
    int mode = 0;
};
} // namespace zdsp
