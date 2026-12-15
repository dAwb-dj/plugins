#pragma once
#include <ui/Presets.h>
#include "Parameters.h"

namespace luette
{
// Un preset donne un style. Ce qui dépend de la voix, du micro, de la pièce et du mix n'est jamais modifié par un preset.
inline const juce::StringArray keptByPresets { id::input, id::cleanOn, id::cut, id::gate, id::depth, id::denoise, id::sibHz, id::output };

// Réglés pour une voix entrant à -18 LUFS, ce que fait l'écoute de la voix. L'écho et la réverbération restent sur des bus.
inline const shared::PresetList presets
{
    { "Départ", "Voix équilibrée", {} },
    { "Départ", "Naturelle et discrète", { { "comp", 0.24f }, { "sib", 0.3f }, { "attack", 8 }, { "mudDb", -1 }, { "presenceDb", 0.5f }, { "warm", 0.06f }, { "impact", 0.07f }, { "bright", 0.07f }, { "air", 0.15f } } },
    { "Départ", "Tout devant", { { "comp", 0.49f }, { "sib", 0.6f }, { "attack", 2 }, { "mudDb", -3 }, { "presenceDb", 1.5f }, { "warm", 0.32f }, { "impact", 0.41f }, { "bright", 0.32f }, { "air", 0.55f } } },

    { "Pop", "Lead pop brillante", { { "comp", 0.43f }, { "sib", 0.6f }, { "attack", 3 }, { "lowDb", -1.5f }, { "mudDb", -3 }, { "presenceDb", 1.5f }, { "warm", 0.2f }, { "impact", 0.28f }, { "bright", 0.32f }, { "air", 0.64f }, { "twin", 0.15f } } },
    { "Pop", "Intime, tout près", { { "comp", 0.45f }, { "sib", 0.65f }, { "attack", 2 }, { "lowDb", 2 }, { "mudDb", -2.5f }, { "presenceDb", 0 }, { "warm", 0.16f }, { "impact", 0.33f }, { "bright", 0.14f }, { "air", 0.68f } } },
    { "Pop", "Ballade ample", { { "comp", 0.34f }, { "sib", 0.5f }, { "attack", 6 }, { "lowDb", 0.5f }, { "mudDb", -2 }, { "presenceDb", 1 }, { "warm", 0.16f }, { "impact", 0.19f }, { "bright", 0.17f }, { "air", 0.51f }, { "twin", 0.1f } } },

    { "Rap", "Rap devant", { { "comp", 0.52f }, { "sib", 0.6f }, { "attack", 3 }, { "lowDb", 1 }, { "mudDb", -4 }, { "presenceDb", 2 }, { "warm", 0.36f }, { "impact", 0.39f }, { "bright", 0.32f }, { "air", 0.34f } } },
    { "Rap", "Trap mélodique", { { "comp", 0.54f }, { "sib", 0.65f }, { "attack", 1.5f }, { "lowDb", -1.5f }, { "mudDb", -3.5f }, { "presenceDb", 1.5f }, { "warm", 0.28f }, { "impact", 0.39f }, { "bright", 0.35f }, { "air", 0.72f }, { "twin", 0.25f } } },
    { "Rap", "Sombre et lourd", { { "comp", 0.52f }, { "sib", 0.5f }, { "attack", 5 }, { "lowDb", 3.5f }, { "mudDb", -3 }, { "presenceDb", 1.5f }, { "airDb", -2 }, { "warm", 0.52f }, { "impact", 0.36f }, { "bright", 0.1f }, { "air", 0.09f } } },

    { "Électro", "Topline EDM", { { "comp", 0.54f }, { "sib", 0.7f }, { "attack", 2 }, { "lowDb", -4 }, { "mudDb", -3.5f }, { "presenceDb", 2 }, { "warm", 0.32f }, { "impact", 0.44f }, { "bright", 0.42f }, { "air", 0.77f }, { "twin", 0.35f } } },
    { "Électro", "House chaleureuse", { { "comp", 0.45f }, { "sib", 0.55f }, { "attack", 4 }, { "lowDb", -1 }, { "mudDb", -2.5f }, { "presenceDb", 1.5f }, { "warm", 0.44f }, { "impact", 0.28f }, { "bright", 0.21f }, { "air", 0.38f }, { "twin", 0.12f } } },
    { "Électro", "Techno hypnotique", { { "comp", 0.56f }, { "sib", 0.5f }, { "attack", 5 }, { "lowDb", -3 }, { "mudDb", -1 }, { "presenceDb", 2 }, { "airDb", -3 }, { "warm", 0.64f }, { "impact", 0.39f }, { "bright", 0.21f }, { "air", 0 } } },
    { "Électro", "Hyperpop", { { "comp", 0.67f }, { "sib", 0.75f }, { "attack", 1 }, { "lowDb", -6 }, { "mudDb", -4 }, { "presenceDb", 2 }, { "warm", 0.6f }, { "impact", 0.55f }, { "bright", 0.56f }, { "air", 0.85f }, { "twin", 0.5f } } },

    { "Chœurs et doublures", "Chœurs en retrait", { { "comp", 0.52f }, { "sib", 0.85f }, { "attack", 1.5f }, { "lowDb", -6 }, { "mudDb", -4 }, { "presenceDb", -2 }, { "warm", 0.12f }, { "impact", 0.17f }, { "bright", 0 }, { "air", 0.51f }, { "twin", 0.5f } } },
    { "Chœurs et doublures", "Doublure large", { { "comp", 0.49f }, { "sib", 0.85f }, { "attack", 2 }, { "lowDb", -4 }, { "mudDb", -3.5f }, { "presenceDb", 0 }, { "impact", 0.22f }, { "bright", 0.14f }, { "air", 0.51f }, { "twin", 1 } } },
    { "Chœurs et doublures", "Ad-libs", { { "comp", 0.56f }, { "sib", 0.65f }, { "attack", 1.5f }, { "lowDb", -9 }, { "mudDb", -4 }, { "presenceDb", 3 }, { "airDb", -1 }, { "warm", 0.48f }, { "impact", 0.39f }, { "bright", 0.28f }, { "air", 0.34f }, { "twin", 0.4f } } },

    { "Parlé", "Voix off et podcast", { { "comp", 0.45f }, { "sib", 0.55f }, { "attack", 4 }, { "lowDb", 2 }, { "mudDb", -3 }, { "presenceDb", 1.5f }, { "warm", 0.12f }, { "impact", 0.25f }, { "bright", 0.17f }, { "air", 0.26f } } },
    { "Parlé", "Parlé sur un morceau", { { "comp", 0.52f }, { "sib", 0.6f }, { "attack", 3 }, { "lowDb", -3 }, { "mudDb", -4 }, { "presenceDb", 2 }, { "warm", 0.32f }, { "impact", 0.39f }, { "bright", 0.32f }, { "air", 0.34f } } },

    { "Effets", "Vieille radio", { { "comp", 0.6f }, { "sib", 0.3f }, { "attack", 1 }, { "lowDb", -12 }, { "lowHz", 500 }, { "mudDb", -6 }, { "mudHz", 300 }, { "presenceDb", 9 }, { "presenceHz", 1800 }, { "airDb", -12 }, { "airHz", 5000 }, { "warm", 1 }, { "shineOn", 0 } } },
    { "Effets", "Chuchotement géant", { { "comp", 0.69f }, { "sib", 0.7f }, { "attack", 1 }, { "lowDb", 3 }, { "mudDb", -3 }, { "presenceDb", 0 }, { "warm", 0.24f }, { "impact", 0.55f }, { "bright", 0.21f }, { "air", 0.85f }, { "twin", 0.3f } } },

    { "Corriger", "Voix sourde à éclaircir", { { "sib", 0.55f }, { "lowDb", -3 }, { "mudDb", -5 }, { "presenceDb", 2 }, { "impact", 0.25f }, { "bright", 0.49f }, { "air", 0.77f } } },
    { "Corriger", "Voix agressive à adoucir", { { "sib", 0.8f }, { "lowDb", 2 }, { "mudDb", 0 }, { "presenceDb", -4 }, { "warm", 0.28f }, { "impact", 0.17f }, { "bright", 0 }, { "air", 0.21f } } },
    { "Corriger", "Voix maigre à épaissir", { { "comp", 0.41f }, { "lowDb", 5 }, { "mudDb", 0 }, { "presenceDb", 0 }, { "warm", 0.48f }, { "impact", 0.33f }, { "bright", 0.07f }, { "air", 0.21f } } },

    { "Un seul outil", "Nettoyer seulement", { { "sib", 0 }, { "compOn", 0 }, { "toneOn", 0 }, { "shineOn", 0 } } },
    { "Un seul outil", "Dé-esser seulement", { { "compOn", 0 }, { "toneOn", 0 }, { "shineOn", 0 }, { "sib", 0.6f } } },
    { "Un seul outil", "Compresser seulement", { { "sib", 0 }, { "toneOn", 0 }, { "shineOn", 0 } } },
    { "Un seul outil", "Éclat seulement", { { "sib", 0 }, { "compOn", 0 }, { "toneOn", 0 }, { "impact", 0.33f }, { "bright", 0.32f }, { "air", 0.59f } } },
};
}
