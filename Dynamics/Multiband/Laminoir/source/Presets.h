#pragma once
#include <ui/Presets.h>

namespace laminoir
{
// Les « output » ramènent chaque preset près du volume d'origine sur un signal à niveau courant.
inline const shared::PresetList presets
{
    { "Départ", "À fond", {} },
    { "Départ", "Moitié-moitié", { { "depth", 0.5f } } },
    { "Départ", "Une pincée", { { "depth", 0.2f } } },

    { "Synthés", "Supersaw en façade", { { "depth", 0.7f }, { "lowHz", 150 }, { "lowDown", 0.6f }, { "lowUp", 0.3f }, { "lowGain", -3 }, { "highGain", 1.5f } } },
    { "Synthés", "Pluck qui claque", { { "depth", 0.6f }, { "time", 1.8f }, { "midUp", 0.6f }, { "highUp", 0.7f }, { "highGain", 2 } } },
    { "Synthés", "Nappe dense", { { "depth", 0.55f }, { "time", 3 }, { "lowUp", 0.4f }, { "highUp", 0.8f }, { "lowGain", -2 } } },
    { "Synthés", "Lead devant", { { "depth", 0.5f }, { "lowHz", 200 }, { "lowUp", 0 }, { "midGain", 2 }, { "highHz", 3500 } } },

    { "Basses", "Growl agressif", { { "depth", 0.9f }, { "time", 0.6f }, { "lowHz", 110 }, { "lowUp", 0.2f }, { "lowGain", -2 }, { "midGain", 2 }, { "highHz", 2000 } } },
    { "Basses", "Reese épaisse", { { "depth", 0.6f }, { "time", 1.5f }, { "lowHz", 100 }, { "lowUp", 0.3f }, { "midGain", 1 }, { "highGain", -2 } } },
    { "Basses", "Sub intact", { { "depth", 0.6f }, { "lowHz", 120 }, { "lowUp", 0 }, { "lowDown", 0 } } },

    { "Batterie", "Boucle énergique", { { "depth", 0.4f }, { "time", 0.8f }, { "lowUp", 0.3f }, { "highGain", -1 } } },
    { "Batterie", "Pièce qui ressort", { { "depth", 0.5f }, { "time", 0.5f }, { "lowUp", 0.2f }, { "lowDown", 0.3f }, { "midDown", 0.5f }, { "highDown", 0.6f } } },
    { "Batterie", "Attaques en avant", { { "depth", 0.5f }, { "time", 3.5f }, { "lowUp", 0 }, { "midUp", 0.2f }, { "highUp", 0.2f } } },

    { "Voix", "Voix présente", { { "depth", 0.3f }, { "time", 1.4f }, { "lowHz", 160 }, { "lowUp", 0 }, { "highHz", 4500 }, { "highUp", 0.6f } } },
    { "Voix", "Souffle intime", { { "depth", 0.45f }, { "time", 1.2f }, { "lowHz", 180 }, { "lowUp", 0 }, { "lowGain", -3 }, { "highHz", 5000 }, { "highGain", 2 } } },

    { "Bus et mix", "Colle discrète", { { "depth", 0.15f }, { "time", 2.5f }, { "lowUp", 0.3f } } },
    { "Bus et mix", "Air et brillance", { { "depth", 0.3f }, { "lowUp", 0 }, { "lowDown", 0 }, { "midUp", 0 }, { "midDown", 0 }, { "highHz", 6000 } } },

    { "Effets", "Réverbe géante", { { "depth", 0.9f }, { "time", 0.4f }, { "lowHz", 200 }, { "lowUp", 0.2f }, { "lowGain", -2 }, { "output", 2 } } },
    { "Effets", "Respiration lente", { { "time", 8 }, { "lowUp", 0.5f } } },
    { "Effets", "Plaque de tôle", { { "time", 0.2f }, { "output", 2 }, { "lowGain", -2 }, { "highGain", 2 } } },
};
}
