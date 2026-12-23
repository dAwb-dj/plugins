#pragma once
#include "DanceBank.h"
#include "FirstBank.h"
#include "RetroBank.h"

namespace limaille
{
/** Toute la banque d'usine, rangée par famille ; dans chaque famille, les sons les plus récents viennent après.
    Un projet garde ses réglages complets : retirer un preset d'ici ne change le son d'aucun morceau. */
inline const shared::PresetList& factoryPresets()
{
    static const auto all = []
    {
        // L'ordre des familles dans le navigateur.
        static constexpr const char* order[] { "Init", "Pluck", "Lead", "Chords", "Piano", "Keys", "Bass", "Pad", "Arp", "8-Bit", "Layers", "Rhythm", "Sequence", "Drums", "FX", "Texture" };
        shared::PresetList found = firstPresets(), sorted; for (const auto& list : { danceSounds(), retroSounds() }) for (const auto& s : list) found.push_back (s);
        for (const auto* family : order) for (const auto& p : found) if (juce::String (p.category) == family) sorted.push_back (p);
        jassert (sorted.size() == found.size()); return sorted;
    }();
    return all;
}
}
