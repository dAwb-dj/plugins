#pragma once
#include "ui/Presets.h"

namespace ressac
{
/** Presets d'usine. Index des courbes : voir Curves.h. Index des cycles : voir Processor.cpp. */
inline const std::vector<shared::Preset>& factoryPresets (bool midiVariant)
{
    enum { droite, souple, creuse, profonde, vive, eclair, vague, houle, lame, rebond, ressort, pause, apnee, porte, escalier, doublee };
    enum { r1, r2, r2t, r4d, r4, r4t, r8d, r8, r8t, r16, r16t };

    static const auto common = std::vector<shared::Preset>
    {
        { "Départ", "Point de départ",       {} },

        { "Basse",  "Basse qui respire",     { { "curve", vague },    { "length", 0.80f }, { "mix", 0.85f } } },
        { "Basse",  "Place nette au kick",   { { "curve", houle },    { "length", 0.70f } } },
        { "Basse",  "Contretemps",           { { "curve", lame } } },
        { "Basse",  "Sub seul",              { { "curve", vague },    { "length", 0.75f }, { "bandOn", 1 }, { "bandHz", 110 } } },
        { "Basse",  "Retouche courte",       { { "curve", rebond },   { "length", 0.35f }, { "mix", 0.70f } } },

        { "Synthés et nappes", "Pompe classique",    { { "curve", droite } } },
        { "Synthés et nappes", "Grande pompe",       { { "curve", creuse } } },
        { "Synthés et nappes", "Nappe flottante",    { { "curve", souple }, { "mix", 0.50f } } },
        { "Synthés et nappes", "Vague lente",        { { "curve", vague },  { "rate", r2 }, { "mix", 0.75f } } },
        { "Synthés et nappes", "Accords au vol",     { { "curve", vive },   { "length", 0.60f }, { "mix", 0.80f } } },

        { "Mix discret", "Voix et leads",        { { "curve", rebond }, { "length", 0.40f }, { "mix", 0.25f } } },
        { "Mix discret", "Retour de reverb",     { { "curve", souple }, { "length", 0.90f }, { "mix", 0.65f } } },
        { "Mix discret", "Bus musique",          { { "curve", vague },  { "length", 0.50f }, { "mix", 0.20f } } },
        { "Mix discret", "Graves du bus",        { { "curve", vague },  { "length", 0.50f }, { "mix", 0.45f }, { "bandOn", 1 }, { "bandHz", 140 } } },

        { "Rythmes", "Croches",              { { "curve", droite },   { "rate", r8 }, { "mix", 0.90f } } },
        { "Rythmes", "Triolets",             { { "curve", droite },   { "rate", r4t }, { "mix", 0.90f } } },
        { "Rythmes", "Croche pointée",       { { "curve", creuse },   { "rate", r8d } } },
        { "Rythmes", "Hachoir",              { { "curve", porte },    { "rate", r8 } } },
        { "Rythmes", "Marches",              { { "curve", escalier }, { "rate", r2 } } },
        { "Rythmes", "Galop",                { { "curve", doublee } } },
        { "Rythmes", "Montée sur une mesure", { { "curve", profonde }, { "rate", r1 } } },
    };

    static const auto build = [] (bool midi)
    {
        auto list = common;
        const auto* category = midi ? "Joué en MIDI" : "Suivre le kick (Side Chain)";
        const std::vector<shared::Preset> triggered
        {
            { category, midi ? "Note serrée" : "Kick serré",      { { "trigger", 1 }, { "curve", rebond }, { "rate", r8 } } },
            { category, midi ? "Note ample" : "Kick ample",       { { "trigger", 1 }, { "curve", vague } } },
            { category, midi ? "Note longue" : "Kick long et lourd", { { "trigger", 1 }, { "curve", houle }, { "rate", r4d } } },
            { category, midi ? "Graves à la note" : "Graves sous le kick", { { "trigger", 1 }, { "curve", vague }, { "bandOn", 1 }, { "bandHz", 120 } } },
            { category, midi ? "Creux léger" : "Suivi léger",     { { "trigger", 1 }, { "curve", rebond }, { "rate", r8 }, { "mix", 0.35f } } },
        };
        list.insert (list.end(), triggered.begin(), triggered.end());
        return list;
    };
    static const auto audioList = build (false), midiList = build (true);
    return midiVariant ? midiList : audioList;
}
}
