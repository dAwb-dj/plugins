#pragma once
#include <ui/Presets.h>
#include "Spec.h"

namespace limaille
{
namespace table { enum { rawBar, slowRasp, brightRib, openMouth, struckBell, foldedSheet, thinBlade, wireComb, engineRoom, stoppedPipe, coarseGrit, dustCloud, gravel, hollowReed, ironCore, tornEdge, pixelStairs, pocketCircuit, sine, triangle, saw, square }; }

/** Petit assembleur : les liaisons remplissent la matrice dans l'ordre. */
class Sound
{
public:
    Sound (const char* category, const char* name) { made.category = category; made.name = name; }
    Sound& set (std::vector<std::pair<const char*, float>> v) { made.values.insert (made.values.end(), v.begin(), v.end()); return *this; }
    Sound& link (int from, const char* to, float amount, bool bipolar = false, int via = source::none)
    {
        const auto put = [this] (int k, float v) { made.values.emplace_back (specs()[(size_t) slotParam (next, k)].id.c_str(), v); };
        const auto index = indexOf (to); jassert (index >= 0 && specs()[(size_t) index].target > 0);
        put (slot::source, (float) from); put (slot::target, index < 0 ? 0.0f : (float) specs()[(size_t) index].target); put (slot::amount, amount);
        if (bipolar) put (slot::bipolar, 1);
        if (via > 0) put (slot::via, (float) via);
        ++next; return *this;
    }
    Sound& draw (int lfoNumber, const char* shape) { static constexpr const char* keys[] { "lfo1", "lfo2", "lfo3", "lfo4" }; made.texts.emplace_back (keys[lfoNumber - 1], shape); return *this; }
    /** Le son d'usine d'un oscillateur (0 à 2) et sa note d'origine. */
    Sound& sound (int o, Kind kind, const char* name, float root = 60)
    {
        static constexpr const char* keys[] { "sample1", "sample2", "sample3" }; made.texts.emplace_back (keys[o], name);
        made.values.emplace_back (specs()[(size_t) srcParam (o, src::kind)].id.c_str(), (float) (int) kind); made.values.emplace_back (specs()[(size_t) srcParam (o, src::root)].id.c_str(), root); return *this;
    }
    /** Courbe du filtre spectral, de 20 Hz à 20 kHz. */
    Sound& sieve (int o, const char* shape) { static constexpr const char* keys[] { "sieve1", "sieve2", "sieve3" }; made.texts.emplace_back (keys[o], shape); return *this; }
    /** Sans fichier de l'utilisateur : ces propriétés vides disent à la banque de les effacer en passant d'un preset à l'autre. */
    Sound& bare() { for (const auto* k : { "wave1", "wave2", "wave3", "sample1", "sample2", "sample3", "sieve1", "sieve2", "sieve3", "drawn1", "drawn2", "drawn3", "arp1", "arp2", "arp3", "arp4", "arp5", "arp6", "arp7", "arp8", "arp9", "arp10", "arp11", "arp12", "clip1", "clip2", "clip3", "clip4", "clip5", "clip6", "clip7", "clip8", "clip9", "clip10", "clip11", "clip12" }) made.texts.emplace_back (k, ""); return *this; }
    /** Un motif ou un clip, écrit comme dans un projet (Score.h). */
    Sound& arp (int number, const char* pattern) { static constexpr const char* keys[] { "arp1", "arp2", "arp3", "arp4", "arp5", "arp6", "arp7", "arp8", "arp9", "arp10", "arp11", "arp12" }; made.texts.emplace_back (keys[number - 1], pattern); return *this; }
    Sound& clip (int number, const char* notes) { static constexpr const char* keys[] { "clip1", "clip2", "clip3", "clip4", "clip5", "clip6", "clip7", "clip8", "clip9", "clip10", "clip11", "clip12" }; made.texts.emplace_back (keys[number - 1], notes); return *this; }
    /** Nomme une macro. Les quatre premières suffisent aux sons d'usine. */
    Sound& macro (int number, const char* title, float value = 0)
    {
        static constexpr const char* names[] { "macroName1", "macroName2", "macroName3", "macroName4" }; static constexpr const char* ids[] { "macro1", "macro2", "macro3", "macro4" };
        made.texts.emplace_back (names[number - 1], title); if (value > 0) made.values.emplace_back (ids[number - 1], value); return *this;
    }
    /** Pose un effet à la suite dans le rack en cours. Réglages en clair, par nom de bouton ; ceux qu'on ne donne pas gardent leur valeur d'origine. */
    Sound& fx (Fx kind, std::vector<std::pair<const char*, float>> knobs = {}, float mix = -1, int mode = -1, float level = 0, int lane = 0)
    {
        const auto& k = kindOf (kind); const auto put = [this] (int i, float v) { made.values.emplace_back (specs()[(size_t) fxParam (unit, i)].id.c_str(), v); }; jassert (unit < fxCount);
        put (limaille::fx::type, (float) (int) kind); put (limaille::fx::mode, (float) (mode < 0 ? k.mode : mode)); put (limaille::fx::mix, mix < 0 ? k.mix : mix); put (limaille::fx::level, level); put (limaille::fx::lane, (float) lane);
        for (size_t i = 0; i < k.knobs.size(); ++i) { auto v = k.knobs[i].def; for (const auto& [name, given] : knobs) if (k.knobs[i].name == name) v = given; put (limaille::fx::knob + (int) i, k.knobs[i].toNorm (v)); }
        for (const auto& [name, given] : knobs) { juce::ignoreUnused (given); jassert (k.find (name) >= 0); }
        ++unit; return *this;
    }
    /** La suite des effets se pose dans ce bus. */
    Sound& bus (int b) { unit = rackStart[1 + b]; return *this; }

    //==============================================================================
    // Raccourcis des familles récentes : un geste de réglage par mot.
    const char* words = "";                                // mots du navigateur
    Sound& tags (const char* w) { words = w; return *this; }
    /** Un oscillateur sur une table : place dans la table, octave, unisson, désaccord, niveau. */
    Sound& wave (int o, int tableOf, float pos, float oct = 0, float uni = 1, float detune = 0, float level = 0.7f)
    {
        const auto put = [&] (int k, float v) { made.values.emplace_back (specs()[(size_t) oscParam (o, k)].id.c_str(), v); };
        if (o > 0) put (osc::on, 1); put (osc::table, (float) tableOf); put (osc::pos, pos); put (osc::oct, oct); put (osc::unison, uni); if (uni > 1) put (osc::detune, detune); put (osc::level, level); return *this;
    }
    Sound& saw (int o, float oct = 0, float uni = 1, float detune = 0, float level = 0.7f) { return wave (o, table::rawBar, 0.667f, oct, uni, detune, level); }
    /** Créneau, largeur en pour cent. */
    Sound& pulse (int o, float width, float oct = 0, float level = 0.7f, float uni = 1, float detune = 0) { return wave (o, table::thinBlade, (50 - width) / 47, oct, uni, detune, level); }
    Sound& amp (float attack, float decay, float sustain, float release) { return set ({ { "e1_attack", attack }, { "e1_decay", decay }, { "e1_sustain", sustain }, { "e1_release", release } }); }
    /** Le filtre 1, qu'ouvre l'enveloppe 2 : « open » en part de toute la course, dix octaves. */
    Sound& snap (float type, float cut, float open, float decay, float res = 0.12f, float key = 0.4f, float sustain = 0)
    { set ({ { "f1_on", 1 }, { "f1_type", type }, { "f1_cut", cut }, { "f1_res", res }, { "f1_key", key }, { "e2_decay", decay }, { "e2_sustain", sustain }, { "e2_dcurve", 0.35f } }); return link (source::env1 + 1, "f1_cut", open); }
    /** Le grain de l'attaque : un souffle de quelques millisecondes, hors du filtre. */
    Sound& tick (float level, float decay = 0.012f, float colour = 0.5f) { set ({ { "noise_on", 1 }, { "noise_level", 0 }, { "noise_colour", colour }, { "noise_route", 3 }, { "e3_decay", decay } }); return link (source::env1 + 2, "noise_level", level, false, source::velocity); }
    /** L'attaque part de plus haut, comme une percussion. */
    Sound& fall (float semitones, float decay = 0.02f, bool alsoB = false) { set ({ { "e4_decay", decay }, { "e4_sustain", 0 } }); link (source::env1 + 3, "a_coarse", semitones / 96); if (alsoB) link (source::env1 + 3, "b_coarse", semitones / 96); return *this; }
    Sound& touch (float bright = 0.12f, float loud = 0.65f) { set ({ { "velocity", loud } }); return link (source::velocity, "f1_cut", bright); }
    /** Le creux que laisse une grosse caisse à chaque temps. */
    Sound& pump (float depth, float division = 6) { set ({ { "l1_div", division }, { "l1_mode", 1 } }); draw (1, "0,1,0.35;0.55,0.12,0.1;1,0,0"); for (const auto* id : { "a_level", "b_level", "c_level" }) link (source::lfo1, id, -depth); return *this; }
    Sound& lean (float hz) { return fx (Fx::utility, { { "Low Cut", hz } }); }
    Sound& firm (float below = 130) { return fx (Fx::utility, { { "Mono Below", below } }); }
    Sound& echo (float division, float mix, float feedback = 0.38f, int mode = 1, float lowCut = 350) { echoAt = unit; return fx (Fx::delay, { { "Left", division }, { "Right", division }, { "Feedback", feedback }, { "Low Cut", lowCut }, { "High Cut", 7500.0f } }, mix, mode); }
    Sound& hall (float decay, float mix, int mode = 0, float lowCut = 280, float size = 0.6f) { hallAt = unit; return fx (Fx::reverb, { { "Size", size }, { "Decay", decay }, { "Low Cut", lowCut } }, mix, mode); }
    Sound& glue (float threshold = -20, float ratio = 3, float attack = 0.012f, float gain = 0) { return fx (Fx::compressor, { { "Threshold", threshold }, { "Ratio", ratio }, { "Attack", attack }, { "Gain", gain } }, 1, 0); }
    /** Les macros d'un son bref : ouverture, longueur, écho, espace. À poser après les effets. */
    Sound& hands (float longer = 0.2f)
    {
        link (source::macro1, "f1_cut", 0.28f).macro (1, "Cutoff").link (source::macro1 + 1, "e1_decay", longer).link (source::macro1 + 1, "e2_decay", longer * 0.8f).macro (2, "Longer");
        if (echoAt >= 0) link (source::macro1 + 2, specs()[(size_t) fxParam (echoAt, limaille::fx::mix)].id.c_str(), 0.3f).macro (3, "Echo");
        if (hallAt >= 0) link (source::macro1 + 3, specs()[(size_t) fxParam (hallAt, limaille::fx::mix)].id.c_str(), 0.35f).macro (4, "Reverb"); return *this;
    }
    /** Un réglage donné deux fois garde sa dernière valeur. */
    operator shared::Preset() const
    {
        auto p = made; p.values.clear();
        for (const auto& [id, x] : made.values) { auto known = false; for (auto& v : p.values) if (std::strcmp (v.first, id) == 0) { v.second = x; known = true; } if (! known) p.values.emplace_back (id, x); }
        if (std::strcmp (p.category, "Init") != 0 || ! p.values.empty()) for (int o = 0; o < oscCount; ++o) plainly (p, o);
        return p;
    }
    // L'écran doit dire ce qu'on entend : une forme simple, que rien ne fait bouger, s'affiche sous son nom (« Saw ») et non comme un point d'une table qui en contient plusieurs.
    static void plainly (shared::Preset& p, int o)
    {
        const auto find = [&p] (int param) { const auto& id = specs()[(size_t) param].id; for (auto& v : p.values) if (id == v.first) return &v; return (std::pair<const char*, float>*) nullptr; };
        const auto value = [&find] (int param) { const auto* v = find (param); return v != nullptr ? v->second : specs()[(size_t) param].def; };
        const auto put = [&] (int param, float x) { if (auto* v = find (param)) v->second = x; else p.values.emplace_back (specs()[(size_t) param].id.c_str(), x); };
        const auto from = (int) value (oscParam (o, osc::table)); const auto at = value (oscParam (o, osc::pos));
        if (value (oscParam (o, osc::on)) < 0.5f || value (srcParam (o, src::kind)) > 0 || (from != table::rawBar && from != table::thinBlade) || value (oscParam (o, osc::posSpread)) > 0) return;
        for (int s = 0; s < slotCount; ++s) if ((int) value (slotParam (s, slot::target)) == specs()[(size_t) oscParam (o, osc::pos)].target) return;
        const auto near = [at] (float x) { return std::abs (at - x) < 0.004f; };
        const auto shape = from == table::thinBlade ? (near (0) ? table::square : -1) : near (0) ? table::sine : near (1 / 3.0f) ? table::triangle : near (2 / 3.0f) ? table::saw : near (1) ? table::square : -1;
        if (shape >= 0) { put (oscParam (o, osc::table), (float) shape); put (oscParam (o, osc::pos), 0); }
    }

private:
    shared::Preset made; int next = 0, unit = 0, echoAt = -1, hallAt = -1;
};
}
