#pragma once
#include <vector>
#include <utility>

// Factory presets: pure noise textures – nothing tonal, nothing that imitates an instrument.
// Only the values that differ from the defaults are listed.
struct FactoryPreset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

inline const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> p =
    {
        { "INIT", {} },

        // walks slowly through all the colours of noise
        { "BOJE SUMA", { { "bank", 0 }, { "seqOn", 1 }, { "seqRate", 0.35f }, { "seqGlide", 0.8f },
                         { "seqMode", 2 }, { "cutoff", 16000.0f }, { "warmth", 0.3f }, { "width", 0.8f },
                         { "release", 1.5f } } },

        // dense vinyl crackle, fire and clicks
        { "PUCKETANJE", { { "bank", 3 }, { "scan", 0.0f }, { "seqOn", 1 }, { "seqRate", 0.25f }, { "seqGlide", 0.9f },
                          { "seqMode", 3 }, { "mute3", 1 }, { "mute6", 1 }, { "mute7", 1 }, { "mute8", 1 },
                          { "fuzzy", 0.25f }, { "warmth", 0.55f }, { "width", 0.75f }, { "release", 2.0f } } },

        // noise into hard clipping: overloaded, gated, broken
        { "KLIPOVANJE", { { "bank", 2 }, { "scan", 6.0f }, { "clip", 0.75f }, { "fDrive", 0.9f }, { "warmth", 0.8f },
                          { "tripCut", 0.45f }, { "tripSpeed", 4.0f }, { "tripFuzzy", 0.7f }, { "tripMode", 1 },
                          { "cutoff", 7000.0f }, { "reso", 0.3f }, { "release", 0.3f } } },

        // digital clicks and single-sample spikes
        { "KLIKOVI", { { "bank", 3 }, { "scan", 1.0f }, { "fuzzy", 0.15f }, { "fType", 1 }, { "cutoff", 250.0f },
                       { "clip", 0.35f }, { "width", 0.9f }, { "release", 0.8f } } },

        // radiation counter with nervous resonance
        { "GEIGEROV BROJAC", { { "bank", 2 }, { "scan", 3.0f }, { "seqOn", 1 }, { "seqRate", 1.5f }, { "seqMode", 3 },
                               { "seqGlide", 0.05f }, { "mute1", 1 }, { "mute2", 1 }, { "mute3", 1 }, { "mute5", 1 },
                               { "mute7", 1 }, { "mute8", 1 }, { "fuzzy", 0.35f }, { "fType", 1 }, { "cutoff", 600.0f },
                               { "tripRes", 0.4f }, { "tripSpeed", 3.0f }, { "tripFuzzy", 0.6f } } },

        // shortwave static hopping between stations
        { "KRATKI TALAS", { { "bank", 1 }, { "scan", 0.0f }, { "seqOn", 1 }, { "seqRate", 0.4f }, { "seqGlide", 0.6f },
                            { "seqMode", 3 }, { "fuzzy", 0.2f }, { "fType", 2 }, { "cutoff", 1800.0f }, { "reso", 0.35f },
                            { "tripCut", 0.5f }, { "tripMode", 1 }, { "tripSpeed", 0.2f }, { "release", 2.5f } } },

        // LFSR digital noise crushed to bits
        { "DIGITALNI PRAH", { { "bank", 0 }, { "scan", 6.0f }, { "bits", 4.0f }, { "downs", 5.0f }, { "crushMix", 0.85f },
                              { "clip", 0.3f }, { "fuzzy", 0.4f }, { "cutoff", 9000.0f } } },

        // fast glitch machine
        { "GLITCH", { { "bank", 3 }, { "scan", 5.0f }, { "seqOn", 1 }, { "seqRate", 6.0f }, { "seqMode", 3 },
                      { "seqGlide", 0.0f }, { "fuzzy", 0.5f }, { "clip", 0.55f }, { "bits", 8.0f }, { "crushMix", 0.5f },
                      { "release", 0.15f } } },

        // old tape: hiss, rumble and transformer saturation
        { "MAGNETNA TRAKA", { { "bank", 2 }, { "scan", 4.0f }, { "warmth", 0.85f }, { "cutoff", 8000.0f },
                              { "tripCut", 0.2f }, { "tripSpeed", 0.15f }, { "drift", 0.6f }, { "release", 3.0f } } },

        // mains hum, coils and relays
        { "TRAFO", { { "bank", 2 }, { "scan", 0.0f }, { "seqOn", 1 }, { "seqRate", 0.8f }, { "seqMode", 0 },
                     { "seqGlide", 0.2f }, { "mute2", 1 }, { "mute4", 1 }, { "mute5", 1 }, { "mute7", 1 }, { "mute8", 1 },
                     { "fDrive", 0.6f }, { "clip", 0.25f }, { "warmth", 0.6f } } },

        // rain on tin with sparks
        { "KISA NA LIMU", { { "bank", 3 }, { "scan", 6.0f }, { "seqOn", 1 }, { "seqRate", 0.2f }, { "seqGlide", 0.9f },
                            { "seqMode", 2 }, { "mute1", 1 }, { "mute2", 1 }, { "mute3", 1 }, { "mute4", 1 }, { "mute6", 1 },
                            { "fType", 2 }, { "cutoff", 4500.0f }, { "reso", 0.25f }, { "width", 1.0f }, { "release", 2.0f } } },

        // wind and surf, slow and wide
        { "VJETAR", { { "bank", 1 }, { "scan", 2.0f }, { "tripCut", 0.6f }, { "tripSpeed", 0.08f }, { "tripMode", 0 },
                      { "cutoff", 2500.0f }, { "reso", 0.2f }, { "width", 1.0f }, { "attack", 1.5f }, { "release", 4.0f } } },
    };
    return p;
}
