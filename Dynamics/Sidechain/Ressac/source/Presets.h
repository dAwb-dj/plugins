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
        { "Start", "Default",       {} },

        { "Bass",   "Breathing Bass",        { { "curve", vague },    { "length", 0.80f }, { "mix", 0.85f } } },
        { "Bass",   "Room for the Kick",     { { "curve", houle },    { "length", 0.70f } } },
        { "Bass",   "Offbeat Bass",          { { "curve", lame } } },
        { "Bass",   "Sub Only",              { { "curve", vague },    { "length", 0.75f }, { "bandOn", 1 }, { "bandHz", 110 } } },
        { "Bass",   "Short Dip",             { { "curve", rebond },   { "length", 0.35f }, { "mix", 0.70f } } },

        { "Synths & Pads", "Classic Pump",       { { "curve", droite } } },
        { "Synths & Pads", "Big Pump",           { { "curve", creuse } } },
        { "Synths & Pads", "Floating Pad",       { { "curve", souple }, { "mix", 0.50f } } },
        { "Synths & Pads", "Slow Wave",          { { "curve", vague },  { "rate", r2 }, { "mix", 0.75f } } },
        { "Synths & Pads", "Bouncy Chords",      { { "curve", vive },   { "length", 0.60f }, { "mix", 0.80f } } },

        { "Subtle Mix", "Vocals & Leads",      { { "curve", rebond }, { "length", 0.40f }, { "mix", 0.25f } } },
        { "Subtle Mix", "Reverb Return",       { { "curve", souple }, { "length", 0.90f }, { "mix", 0.65f } } },
        { "Subtle Mix", "Music Bus",           { { "curve", vague },  { "length", 0.50f }, { "mix", 0.20f } } },
        { "Subtle Mix", "Bus Low End",         { { "curve", vague },  { "length", 0.50f }, { "mix", 0.45f }, { "bandOn", 1 }, { "bandHz", 140 } } },

        { "Rhythmic", "1/8 Pulse",           { { "curve", droite },   { "rate", r8 }, { "mix", 0.90f } } },
        { "Rhythmic", "Triplet Pulse",       { { "curve", droite },   { "rate", r4t }, { "mix", 0.90f } } },
        { "Rhythmic", "Dotted 1/8",          { { "curve", creuse },   { "rate", r8d } } },
        { "Rhythmic", "Chopper",             { { "curve", porte },    { "rate", r8 } } },
        { "Rhythmic", "Stairs",              { { "curve", escalier }, { "rate", r2 } } },
        { "Rhythmic", "Gallop",              { { "curve", doublee } } },
        { "Rhythmic", "One-Bar Swell",      { { "curve", profonde }, { "rate", r1 } } },
    };

    static const auto build = [] (bool midi)
    {
        auto list = common;
        const auto* category = midi ? "MIDI Triggered" : "Kick Sidechain";
        const std::vector<shared::Preset> triggered
        {
            { category, midi ? "Tight Note" : "Tight Kick",      { { "trigger", 1 }, { "curve", rebond }, { "rate", r8 } } },
            { category, midi ? "Loose Note" : "Loose Kick",       { { "trigger", 1 }, { "curve", vague } } },
            { category, midi ? "Long Note" : "Long Heavy Kick", { { "trigger", 1 }, { "curve", houle }, { "rate", r4d } } },
            { category, midi ? "Lows per Note" : "Lows Under Kick", { { "trigger", 1 }, { "curve", vague }, { "bandOn", 1 }, { "bandHz", 120 } } },
            { category, midi ? "Light Note Dip" : "Light Kick Dip",     { { "trigger", 1 }, { "curve", rebond }, { "rate", r8 }, { "mix", 0.35f } } },
        };
        list.insert (list.end(), triggered.begin(), triggered.end());
        return list;
    };
    static const auto audioList = build (false), midiList = build (true);
    return midiVariant ? midiList : audioList;
}
}
