#pragma once
#include <vector>
#include <utility>

// Factory presets: only the values that differ from the defaults are listed.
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
        { "LABORATORIJA", { { "bank", 0 }, { "scan", 3.0f }, { "tone", 0.25f }, { "cutoff", 6000.0f },
                            { "reso", 0.3f }, { "tripCut", 0.35f }, { "tripSpeed", 0.15f }, { "warmth", 0.45f } } },
        { "KRATKI TALAS", { { "bank", 1 }, { "scan", 0.0f }, { "seqOn", 1 }, { "seqRate", 0.4f }, { "seqGlide", 0.6f },
                            { "seqMode", 3 }, { "fuzzy", 0.2f }, { "fType", 2 }, { "cutoff", 1800.0f }, { "reso", 0.35f },
                            { "tripCut", 0.5f }, { "tripMode", 1 }, { "tripSpeed", 0.2f }, { "release", 2.5f } } },
        { "ZUJANJE", { { "bank", 2 }, { "scan", 0.0f }, { "tone", 0.6f }, { "cutoff", 3200.0f }, { "reso", 0.45f },
                       { "fDrive", 0.5f }, { "warmth", 0.6f }, { "attack", 0.05f }, { "release", 1.2f }, { "midiCut", 1 } } },
        { "PRASINA", { { "bank", 3 }, { "scan", 0.0f }, { "cutoff", 9000.0f }, { "warmth", 0.5f }, { "bits", 10.0f },
                       { "downs", 2.0f }, { "crushMix", 0.35f }, { "width", 0.8f }, { "release", 3.0f } } },
        { "ORGULJE OD SUMA", { { "bank", 3 }, { "scan", 7.0f }, { "tone", 0.35f }, { "cutoff", 2400.0f }, { "reso", 0.25f },
                               { "attack", 0.4f }, { "release", 2.0f }, { "tripCut", 0.25f }, { "tripSpeed", 0.12f },
                               { "drift", 0.5f }, { "warmth", 0.55f }, { "midiCut", 1 } } },
        { "GEIGEROV PUT", { { "bank", 2 }, { "scan", 3.0f }, { "seqOn", 1 }, { "seqRate", 1.5f }, { "seqMode", 2 },
                            { "seqGlide", 0.05f }, { "fuzzy", 0.35f }, { "fType", 1 }, { "cutoff", 400.0f },
                            { "tripRes", 0.4f }, { "tripSpeed", 3.0f }, { "tripFuzzy", 0.6f } } },
        { "ZICANI SUM", { { "bank", 0 }, { "scan", 1.0f }, { "tone", 0.9f }, { "cutoff", 5000.0f }, { "reso", 0.1f },
                          { "attack", 0.005f }, { "release", 1.6f }, { "velo", 0.8f }, { "warmth", 0.4f } } },
        { "MASINSKA SOBA", { { "bank", 2 }, { "scan", 1.0f }, { "polyMode", 0 }, { "glide", 0.25f }, { "fType", 0 },
                             { "cutoff", 900.0f }, { "reso", 0.6f }, { "fDrive", 0.7f }, { "tripCut", 0.6f },
                             { "tripSpeed", 0.5f }, { "warmth", 0.7f } } },
        { "8-BIT RADIO", { { "bank", 1 }, { "scan", 1.0f }, { "seqOn", 1 }, { "seqRate", 4.0f }, { "seqMode", 3 },
                           { "seqGlide", 0.0f }, { "bits", 5.0f }, { "downs", 6.0f }, { "crushMix", 0.8f },
                           { "fType", 2 }, { "cutoff", 2500.0f }, { "reso", 0.4f } } },
    };
    return p;
}
