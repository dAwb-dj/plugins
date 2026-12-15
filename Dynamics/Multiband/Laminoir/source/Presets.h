#pragma once
#include <ui/Presets.h>

namespace laminoir
{
// Les « output » ramènent chaque preset près du volume d'origine sur un signal à niveau courant.
inline const shared::PresetList presets
{
    { "Start", "Full Depth", {} },
    { "Start", "Half Depth", { { "depth", 0.5f } } },
    { "Start", "Light Touch", { { "depth", 0.2f } } },

    { "Synths", "Supersaw Upfront", { { "drive", 0.2f }, { "depth", 0.7f }, { "lowHz", 150 }, { "lowDown", 0.6f }, { "lowUp", 0.3f }, { "lowGain", -3 }, { "highGain", 1.5f } } },
    { "Synths", "Snappy Pluck", { { "depth", 0.6f }, { "time", 1.8f }, { "midUp", 0.6f }, { "highUp", 0.7f }, { "highGain", 2 } } },
    { "Synths", "Dense Pad", { { "depth", 0.55f }, { "time", 3 }, { "lowUp", 0.4f }, { "highUp", 0.8f }, { "lowGain", -2 } } },
    { "Synths", "Lead Upfront", { { "depth", 0.5f }, { "lowHz", 200 }, { "lowUp", 0 }, { "midGain", 2 }, { "highHz", 3500 } } },

    { "Bass", "Aggressive Growl", { { "drive", 0.45f }, { "depth", 0.9f }, { "time", 0.6f }, { "lowHz", 110 }, { "lowUp", 0.2f }, { "lowGain", -2 }, { "midGain", 2 }, { "highHz", 2000 } } },
    { "Bass", "Thick Reese", { { "drive", 0.3f }, { "depth", 0.6f }, { "time", 1.5f }, { "lowHz", 100 }, { "lowUp", 0.3f }, { "midGain", 1 }, { "highGain", -2 } } },
    { "Bass", "Sub Untouched", { { "depth", 0.6f }, { "lowHz", 120 }, { "lowUp", 0 }, { "lowDown", 0 } } },

    { "Drums", "Energetic Loop", { { "drive", 0.25f }, { "depth", 0.4f }, { "time", 0.8f }, { "lowUp", 0.3f }, { "highGain", -1 } } },
    { "Drums", "Bring Out the Room", { { "depth", 0.5f }, { "time", 0.5f }, { "lowUp", 0.2f }, { "lowDown", 0.3f }, { "midDown", 0.5f }, { "highDown", 0.6f } } },
    { "Drums", "Punchy Transients", { { "depth", 0.5f }, { "time", 3.5f }, { "lowUp", 0 }, { "midUp", 0.2f }, { "highUp", 0.2f } } },

    { "Vocals", "Present Vocal", { { "depth", 0.3f }, { "time", 1.4f }, { "lowHz", 160 }, { "lowUp", 0 }, { "highHz", 4500 }, { "highUp", 0.6f } } },
    { "Vocals", "Breathy & Intimate", { { "depth", 0.45f }, { "time", 1.2f }, { "lowHz", 180 }, { "lowUp", 0 }, { "lowGain", -3 }, { "highHz", 5000 }, { "highGain", 2 } } },

    { "Bus & Mix", "Subtle Glue", { { "depth", 0.15f }, { "time", 2.5f }, { "lowUp", 0.3f } } },
    { "Bus & Mix", "Air & Sheen", { { "depth", 0.3f }, { "lowUp", 0 }, { "lowDown", 0 }, { "midUp", 0 }, { "midDown", 0 }, { "highHz", 6000 } } },

    { "FX", "Huge Reverb Tail", { { "depth", 0.9f }, { "time", 0.4f }, { "lowHz", 200 }, { "lowUp", 0.2f }, { "lowGain", -2 }, { "output", 2 } } },
    { "FX", "Slow Breathing", { { "time", 8 }, { "lowUp", 0.5f } } },
    { "FX", "Sheet Metal", { { "drive", 0.6f }, { "time", 0.2f }, { "output", 2 }, { "lowGain", -2 }, { "highGain", 2 } } },
};
}
