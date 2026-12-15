#pragma once
#include <ui/Presets.h>
#include "Parameters.h"

namespace luette
{
// Un preset donne un style. Ce qui dépend de la voix, du micro, de la pièce et du mix n'est jamais modifié par un preset.
inline const juce::StringArray keptByPresets { id::input, id::cleanOn, id::cut, id::gate, id::depth, id::denoise, id::sibHz, id::output,
                                               id::gateLook, id::gateAttack, id::gateHold, id::gateRelease, id::gateHyst, id::ceiling };

// Réglés pour une voix entrant à -18 LUFS, ce que fait l'écoute de la voix. L'écho et la réverbération restent sur des bus.
inline const shared::PresetList presets
{
    { "Start", "Balanced Vocal", {} },
    { "Start", "Natural & Light", { { "compStyle", 0 }, { "comp", 0.24f }, { "sib", 0.3f }, { "attack", 8 }, { "mudDb", -1 }, { "presenceDb", 0.5f }, { "warm", 0.06f }, { "impact", 0.07f }, { "bright", 0.07f }, { "air", 0.15f } } },
    { "Start", "Upfront", { { "comp", 0.49f }, { "sib", 0.6f }, { "attack", 2 }, { "mudDb", -3 }, { "presenceDb", 1.5f }, { "warm", 0.32f }, { "impact", 0.41f }, { "bright", 0.32f }, { "air", 0.55f } } },

    { "Pop", "Bright Pop Lead", { { "comp", 0.43f }, { "sib", 0.6f }, { "attack", 3 }, { "lowDb", -1.5f }, { "mudDb", -3 }, { "presenceDb", 1.5f }, { "warm", 0.2f }, { "impact", 0.28f }, { "bright", 0.32f }, { "air", 0.64f }, { "twin", 0.15f } } },
    { "Pop", "Close & Intimate", { { "warmType", 1 }, { "comp", 0.45f }, { "sib", 0.65f }, { "attack", 2 }, { "lowDb", 2 }, { "mudDb", -2.5f }, { "presenceDb", 0 }, { "warm", 0.16f }, { "impact", 0.33f }, { "bright", 0.14f }, { "air", 0.68f } } },
    { "Pop", "Big Ballad", { { "warmType", 1 }, { "comp", 0.34f }, { "sib", 0.5f }, { "attack", 6 }, { "lowDb", 0.5f }, { "mudDb", -2 }, { "presenceDb", 1 }, { "warm", 0.16f }, { "impact", 0.19f }, { "bright", 0.17f }, { "air", 0.51f }, { "twin", 0.1f } } },

    { "Rap", "Upfront Rap", { { "warmType", 2 }, { "comp", 0.52f }, { "sib", 0.6f }, { "attack", 3 }, { "lowDb", 1 }, { "mudDb", -4 }, { "presenceDb", 2 }, { "warm", 0.36f }, { "impact", 0.39f }, { "bright", 0.32f }, { "air", 0.34f } } },
    { "Rap", "Melodic Trap", { { "comp", 0.54f }, { "sib", 0.65f }, { "attack", 1.5f }, { "lowDb", -1.5f }, { "mudDb", -3.5f }, { "presenceDb", 1.5f }, { "warm", 0.28f }, { "impact", 0.39f }, { "bright", 0.35f }, { "air", 0.72f }, { "twin", 0.25f } } },
    { "Rap", "Dark & Heavy", { { "warmType", 1 }, { "comp", 0.52f }, { "sib", 0.5f }, { "attack", 5 }, { "lowDb", 3.5f }, { "mudDb", -3 }, { "presenceDb", 1.5f }, { "airDb", -2 }, { "warm", 0.52f }, { "impact", 0.36f }, { "bright", 0.1f }, { "air", 0.09f } } },

    { "Electronic", "EDM Topline", { { "comp", 0.54f }, { "sib", 0.7f }, { "attack", 2 }, { "lowDb", -4 }, { "mudDb", -3.5f }, { "presenceDb", 2 }, { "warm", 0.32f }, { "impact", 0.44f }, { "bright", 0.42f }, { "air", 0.77f }, { "twin", 0.35f } } },
    { "Electronic", "Warm House", { { "warmType", 1 }, { "comp", 0.45f }, { "sib", 0.55f }, { "attack", 4 }, { "lowDb", -1 }, { "mudDb", -2.5f }, { "presenceDb", 1.5f }, { "warm", 0.44f }, { "impact", 0.28f }, { "bright", 0.21f }, { "air", 0.38f }, { "twin", 0.12f } } },
    { "Electronic", "Hypnotic Techno", { { "warmType", 2 }, { "comp", 0.56f }, { "sib", 0.5f }, { "attack", 5 }, { "lowDb", -3 }, { "mudDb", -1 }, { "presenceDb", 2 }, { "airDb", -3 }, { "warm", 0.64f }, { "impact", 0.39f }, { "bright", 0.21f }, { "air", 0 } } },
    { "Electronic", "Hyperpop", { { "comp", 0.67f }, { "sib", 0.75f }, { "attack", 1 }, { "lowDb", -6 }, { "mudDb", -4 }, { "presenceDb", 2 }, { "warm", 0.6f }, { "impact", 0.55f }, { "bright", 0.56f }, { "air", 0.85f }, { "twin", 0.5f } } },

    { "Backing & Doubles", "Backing Vocals", { { "comp", 0.52f }, { "sib", 0.85f }, { "attack", 1.5f }, { "lowDb", -6 }, { "mudDb", -4 }, { "presenceDb", -2 }, { "warm", 0.12f }, { "impact", 0.17f }, { "bright", 0 }, { "air", 0.51f }, { "twin", 0.5f } } },
    { "Backing & Doubles", "Wide Double", { { "comp", 0.49f }, { "sib", 0.85f }, { "attack", 2 }, { "lowDb", -4 }, { "mudDb", -3.5f }, { "presenceDb", 0 }, { "impact", 0.22f }, { "bright", 0.14f }, { "air", 0.51f }, { "twin", 1 } } },
    { "Backing & Doubles", "Ad-libs", { { "warmType", 2 }, { "comp", 0.56f }, { "sib", 0.65f }, { "attack", 1.5f }, { "lowDb", -9 }, { "mudDb", -4 }, { "presenceDb", 3 }, { "airDb", -1 }, { "warm", 0.48f }, { "impact", 0.39f }, { "bright", 0.28f }, { "air", 0.34f }, { "twin", 0.4f } } },

    { "Spoken", "Voice-over & Podcast", { { "compStyle", 0 }, { "comp", 0.45f }, { "sib", 0.55f }, { "attack", 4 }, { "lowDb", 2 }, { "mudDb", -3 }, { "presenceDb", 1.5f }, { "warm", 0.12f }, { "impact", 0.25f }, { "bright", 0.17f }, { "air", 0.26f } } },
    { "Spoken", "Spoken over Music", { { "comp", 0.52f }, { "sib", 0.6f }, { "attack", 3 }, { "lowDb", -3 }, { "mudDb", -4 }, { "presenceDb", 2 }, { "warm", 0.32f }, { "impact", 0.39f }, { "bright", 0.32f }, { "air", 0.34f } } },

    { "FX", "Old Radio", { { "warmType", 2 }, { "comp", 0.6f }, { "sib", 0.3f }, { "attack", 1 }, { "lowDb", -12 }, { "lowHz", 500 }, { "mudDb", -6 }, { "mudHz", 300 }, { "presenceDb", 9 }, { "presenceHz", 1800 }, { "airDb", -12 }, { "airHz", 5000 }, { "warm", 1 }, { "shineOn", 0 } } },
    { "FX", "Giant Whisper", { { "comp", 0.69f }, { "sib", 0.7f }, { "attack", 1 }, { "lowDb", 3 }, { "mudDb", -3 }, { "presenceDb", 0 }, { "warm", 0.24f }, { "impact", 0.55f }, { "bright", 0.21f }, { "air", 0.85f }, { "twin", 0.3f } } },

    { "Fix", "Brighten Dull Vocal", { { "sib", 0.55f }, { "lowDb", -3 }, { "mudDb", -5 }, { "presenceDb", 2 }, { "impact", 0.25f }, { "bright", 0.49f }, { "air", 0.77f } } },
    { "Fix", "Soften Harsh Vocal", { { "sib", 0.8f }, { "lowDb", 2 }, { "mudDb", 0 }, { "presenceDb", -4 }, { "warm", 0.28f }, { "impact", 0.17f }, { "bright", 0 }, { "air", 0.21f } } },
    { "Fix", "Thicken Thin Vocal", { { "warmType", 2 }, { "comp", 0.41f }, { "lowDb", 5 }, { "mudDb", 0 }, { "presenceDb", 0 }, { "warm", 0.48f }, { "impact", 0.33f }, { "bright", 0.07f }, { "air", 0.21f } } },

    { "Single Tool", "Cleanup Only", { { "sib", 0 }, { "compOn", 0 }, { "toneOn", 0 }, { "shineOn", 0 } } },
    { "Single Tool", "De-ess Only", { { "compOn", 0 }, { "toneOn", 0 }, { "shineOn", 0 }, { "sib", 0.6f } } },
    { "Single Tool", "Compress Only", { { "sib", 0 }, { "toneOn", 0 }, { "shineOn", 0 } } },
    { "Single Tool", "Color Only", { { "sib", 0 }, { "compOn", 0 }, { "toneOn", 0 }, { "impact", 0.33f }, { "bright", 0.32f }, { "air", 0.59f } } },
};
}
