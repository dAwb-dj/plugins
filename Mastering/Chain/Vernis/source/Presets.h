#pragma once
#include <ui/Presets.h>
#include "Parameters.h"

namespace vernis
{
// Réglés pour un mix entrant à -18 LUFS, ce que fait « Caler le volume ». L'entrée n'est donc jamais modifiée par un preset.
inline const juce::StringArray keptByPresets { id::input, id::mode };

inline const shared::PresetList presets
{
    { "Start", "Balanced", { { "push", 10.8f }, { "target", -8.5f } } },
    { "Start", "Transparent", { { "glueOn", 0 }, { "warmOn", 0 }, { "clip", 0.3f }, { "push", 6 }, { "target", -12 } } },
    { "Start", "Tube Color", { { "glueStyle", 1 }, { "tape", 0.3f }, { "tubeDose", 1 }, { "weight", 5 }, { "weightHz", 40 }, { "dip", 1 }, { "forward", 1.5f }, { "forwardHz", 1600 }, { "tubeAir", 7 }, { "tubeAirHz", 16000 }, { "warm", 0.35f }, { "clip", 0.6f }, { "push", 11 }, { "target", -8.5f } } },
    { "Start", "Loud & Easy", { { "tape", 0.3f }, { "mudDb", -1 }, { "tubeDose", 0.8f }, { "weight", 5 }, { "weightHz", 45 }, { "dip", 1.5f }, { "forward", 2 }, { "tubeAir", 5 }, { "tubeAirHz", 14000 }, { "warm", 0.35f }, { "clip", 0.75f }, { "push", 13 }, { "target", -7.5f } } },

    { "Club", "House", { { "mudDb", -1 }, { "threshold", -13 }, { "attack", 30 }, { "release", 180 }, { "tubeDose", 0.8f }, { "weight", 5 }, { "weightHz", 45 }, { "dip", 1.5f }, { "forward", 1.5f }, { "tubeAir", 5 }, { "tubeAirHz", 14000 }, { "warm", 0.3f }, { "monoHz", 120 }, { "widthHigh", 1.15f }, { "clip", 0.65f }, { "push", 10.6f }, { "target", -8.5f } } },
    { "Club", "Techno", { { "mudDb", -1.5f }, { "threshold", -12 }, { "attack", 40 }, { "release", 120 }, { "tubeDose", 0.8f }, { "weight", 5 }, { "weightHz", 40 }, { "dip", 2.5f }, { "forward", 2 }, { "tubeAir", 3 }, { "tubeAirHz", 12000 }, { "warm", 0.5f }, { "monoHz", 150 }, { "widthHigh", 1.1f }, { "clip", 0.8f }, { "push", 11.2f }, { "target", -8 } } },
    { "Club", "Melodic House", { { "glueStyle", 1 }, { "mudDb", -1 }, { "threshold", -14 }, { "attack", 30 }, { "release", 250 }, { "tubeDose", 0.8f }, { "weight", 4 }, { "weightHz", 45 }, { "dip", 1.5f }, { "forward", 1.5f }, { "tubeAir", 6 }, { "tubeAirHz", 15000 }, { "warm", 0.25f }, { "monoHz", 110 }, { "widthMid", 1.1f }, { "widthHigh", 1.25f }, { "clip", 0.55f }, { "push", 9.4f }, { "target", -9.5f } } },
    { "Club", "Drum & bass", { { "mudDb", -1.5f }, { "threshold", -11 }, { "ratio", 1.8f }, { "attack", 20 }, { "release", 90 }, { "tubeDose", 0.75f }, { "weight", 5 }, { "weightHz", 45 }, { "dip", 2.5f }, { "forward", 2.5f }, { "tubeAir", 5 }, { "tubeAirHz", 14000 }, { "warm", 0.45f }, { "monoHz", 130 }, { "widthHigh", 1.2f }, { "clip", 0.9f }, { "limitRelease", 60 }, { "push", 12.9f }, { "target", -6.5f } } },
    { "Club", "Dubstep & Bass Music", { { "mudDb", -1 }, { "glueOn", 0 }, { "tubeDose", 0.75f }, { "weight", 5 }, { "weightHz", 40 }, { "dip", 2 }, { "forward", 2 }, { "tubeAir", 5 }, { "tubeAirHz", 14000 }, { "warm", 0.5f }, { "monoHz", 120 }, { "widthHigh", 1.2f }, { "clip", 0.95f }, { "limitRelease", 50 }, { "push", 12.4f }, { "target", -6.5f } } },

    { "Electronic & Pop", "Bright Electropop", { { "mudDb", -1 }, { "threshold", -14 }, { "attack", 25 }, { "release", 200 }, { "tubeDose", 0.85f }, { "weight", 3.5f }, { "weightHz", 50 }, { "dip", 2 }, { "forward", 2.5f }, { "tubeAir", 6.5f }, { "tubeAirHz", 15000 }, { "warm", 0.25f }, { "widthMid", 1.1f }, { "widthHigh", 1.3f }, { "clip", 0.6f }, { "push", 11.2f }, { "target", -8.5f } } },
    { "Electronic & Pop", "Hip-Hop & Trap", { { "tape", 0.3f }, { "mudDb", -1.5f }, { "threshold", -12 }, { "attack", 45 }, { "release", 150 }, { "tubeDose", 0.8f }, { "weight", 6 }, { "weightHz", 40 }, { "dip", 2.5f }, { "forward", 1.5f }, { "tubeAir", 4 }, { "tubeAirHz", 13000 }, { "warm", 0.4f }, { "monoHz", 120 }, { "clip", 0.8f }, { "push", 11 }, { "target", -8 } } },
    { "Electronic & Pop", "Synthwave", { { "glueStyle", 1 }, { "tape", 0.5f }, { "airDb", -0.5f }, { "threshold", -16 }, { "attack", 20 }, { "release", 300 }, { "tubeDose", 0.75f }, { "weight", 4 }, { "weightHz", 50 }, { "dip", 0.5f }, { "forward", 1 }, { "tubeAir", 2.5f }, { "tubeAirHz", 10000 }, { "warm", 0.5f }, { "widthMid", 1.15f }, { "widthHigh", 1.2f }, { "clip", 0.5f }, { "push", 9 }, { "target", -10 } } },

    { "Gentle", "Lo-fi", { { "glueStyle", 1 }, { "tape", 0.7f }, { "cutHz", 30 }, { "airDb", -3 }, { "airHz", 9000 }, { "threshold", -18 }, { "attack", 15 }, { "release", 350 }, { "tubeDose", 0.8f }, { "weight", 4 }, { "weightHz", 60 }, { "dip", 0 }, { "forward", 0 }, { "tubeAir", 0 }, { "tubeAirHz", 14000 }, { "warm", 0.7f }, { "widthHigh", 0.9f }, { "clip", 0.4f }, { "push", 8.5f }, { "target", -12 } } },
    { "Gentle", "Wide Ambient", { { "glueStyle", 1 }, { "mudDb", -0.8f }, { "threshold", -18 }, { "ratio", 1.4f }, { "attack", 60 }, { "release", 700 }, { "tubeDose", 0.6f }, { "weight", 2.5f }, { "weightHz", 45 }, { "dip", 1 }, { "forward", 0.5f }, { "tubeAir", 5 }, { "tubeAirHz", 15000 }, { "warm", 0.15f }, { "monoHz", 90 }, { "widthMid", 1.25f }, { "widthHigh", 1.4f }, { "open", 0.2f }, { "clip", 0 }, { "limitRelease", 250 }, { "push", 5.1f }, { "target", -14 } } },
    { "Gentle", "Acoustic & Vocal", { { "glueStyle", 1 }, { "tape", 0.25f }, { "mudDb", -1 }, { "threshold", -16 }, { "ratio", 1.5f }, { "attack", 30 }, { "release", 300 }, { "tubeDose", 0.6f }, { "weight", 2.5f }, { "weightHz", 60 }, { "dip", 1.5f }, { "forward", 1.5f }, { "tubeAir", 4 }, { "tubeAirHz", 14000 }, { "warm", 0.2f }, { "monoHz", 80 }, { "clip", 0.15f }, { "limitRelease", 200 }, { "push", 6.1f }, { "target", -13 } } },

    { "Fix", "Widen Narrow Mix", { { "widthMid", 1.2f }, { "widthHigh", 1.4f }, { "open", 0.35f }, { "monoHz", 120 }, { "push", 8.4f }, { "target", -10 } } },
    { "Fix", "Brighten Dull Mix", { { "mudDb", -2.5f }, { "presenceDb", 0.5f }, { "airDb", 1.5f }, { "tubeDose", 0.8f }, { "weight", 2 }, { "weightHz", 45 }, { "dip", 2 }, { "forward", 2.5f }, { "tubeAir", 6 }, { "tubeAirHz", 14000 }, { "warm", 0.2f }, { "push", 9 }, { "target", -10 } } },
    { "Fix", "Soften Harsh Mix", { { "tape", 0.4f }, { "presenceDb", -2 }, { "airDb", -1 }, { "attack", 12 }, { "tubeDose", 0.6f }, { "weight", 4 }, { "weightHz", 45 }, { "dip", 1 }, { "forward", 0 }, { "tubeAir", 0 }, { "tubeAirHz", 14000 }, { "warm", 0.6f }, { "push", 8.4f }, { "target", -10 } } },
    { "Fix", "Tame Boomy Lows", { { "cutHz", 32 }, { "lowDb", -2.5f }, { "lowHz", 110 }, { "mudDb", -1 }, { "tubeDose", 0.5f }, { "weight", 0 }, { "weightHz", 45 }, { "dip", 2 }, { "forward", 1.5f }, { "tubeAir", 4 }, { "tubeAirHz", 14000 }, { "warm", 0.25f }, { "monoHz", 160 }, { "push", 11.1f }, { "target", -10 } } },

    { "Single Tool", "Widen Only", { { "eqOn", 0 }, { "glueOn", 0 }, { "warmOn", 0 }, { "widthMid", 1.15f }, { "widthHigh", 1.4f }, { "open", 0.2f }, { "monoHz", 120 }, { "push", 0 }, { "target", -18 }, { "clip", 0 } } },
    { "Single Tool", "Glue Only", { { "eqOn", 0 }, { "imageOn", 0 }, { "warmOn", 0 }, { "push", 0 }, { "target", -18 }, { "clip", 0 } } },
    { "Single Tool", "Tube Only", { { "eqOn", 0 }, { "glueOn", 0 }, { "imageOn", 0 }, { "tubeDose", 0.8f }, { "push", 0 }, { "target", -18 }, { "clip", 0 } } },
    { "Single Tool", "Limit Only", { { "eqOn", 0 }, { "glueOn", 0 }, { "imageOn", 0 }, { "warmOn", 0 }, { "push", 7 }, { "target", -11 }, { "clip", 0 } } },
    { "Single Tool", "Meter Only", { { "eqOn", 0 }, { "glueOn", 0 }, { "imageOn", 0 }, { "warmOn", 0 }, { "push", 0 }, { "ceiling", 0 }, { "target", -18 }, { "clip", 0 } } },
};
}
