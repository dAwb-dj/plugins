#pragma once
#include <ui/Presets.h>
#include "Spec.h"

namespace limaille
{
namespace table { enum { rawBar, slowRasp, brightRib, openMouth, struckBell, foldedSheet, thinBlade, wireComb, engineRoom, stoppedPipe, coarseGrit, dustCloud, gravel, hollowReed, ironCore, tornEdge }; }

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
    operator shared::Preset() const { return made; }

private:
    shared::Preset made; int next = 0, unit = 0;
};

inline const shared::PresetList& factoryPresets()
{
    using namespace source;
    constexpr int env2 = env1 + 1, env3 = env1 + 2, lfo2 = lfo1 + 1, m1 = macro1, m2 = macro1 + 1, m3 = macro1 + 2;
    constexpr float low24 = 1, ladder = 2, high12 = 3, band12 = 5, comb = 9, vowel = 10;
    constexpr float d8 = 8 / 15.0f, n8 = 9 / 15.0f, n4 = 6 / 15.0f, d16 = 11 / 15.0f, n16 = 12 / 15.0f, bar = 3 / 15.0f; // divisions des délais
    constexpr float sync = 1, bendIn = 3, squeeze = 5, fold = 9, fm = 10, pd = 11, ring = 13;
    static const shared::PresetList all
    {
        Sound ("Start", "Clean Slate").bare(),
        Sound ("Start", "Four Macros").set ({ { "volume", -5 }, { "a_pos", 0.62f }, { "a_uni", 5 }, { "a_detune", 14 }, { "f1_on", 1 }, { "f1_cut", 900 }, { "f1_res", 0.15f }, { "e1_release", 0.25f } })
            .link (m1, "f1_cut", 0.4f).link (m2, "a_detune", 0.35f).link (m3, "a_pos", 0.3f).link (macro1 + 3, "f1_drive", 0.8f)
            .macro (1, "Open", 0.3f).macro (2, "Spread").macro (3, "Shape").macro (4, "Dirt")
            .fx (Fx::chorus, { { "Depth", 0.3f } }, 0.25f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.8f } }, 0.14f, 0, 0.0f, 0),

        Sound ("Bass", "Forge Sub").set ({ { "a_pos", 0.12f }, { "a_oct", -2 }, { "a_rand", 0 }, { "a_level", 0.75f }, { "a_warp1", fold }, { "a_amt1", 0.12f }, { "mode", 2 }, { "glide", 0.06f }, { "f1_on", 1 }, { "f1_type", ladder }, { "f1_cut", 420 }, { "f1_drive", 0.3f }, { "volume", 4 } })
            .link (m1, "a_amt1", 0.5f).link (m1, "f1_cut", 0.3f).macro (1, "Heat")
            .fx (Fx::compressor, { { "Threshold", -18.0f }, { "Ratio", 3.0f } }, -1.0f, -1, 0.0f, 0).fx (Fx::utility, { { "Mono Below", 160.0f } }, -1.0f, -1, 0.0f, 0),
        Sound ("Bass", "Twin Rails").set ({ { "a_pos", 0.667f }, { "a_oct", -2 }, { "a_uni", 3 }, { "a_detune", 22 }, { "a_width", 0.4f }, { "b_on", 1 }, { "b_pos", 0.667f }, { "b_oct", -2 }, { "b_fine", 11 }, { "b_level", 0.65f }, { "sub_on", 1 }, { "sub_oct", -2 }, { "sub_route", 3 }, { "sub_level", 0.55f }, { "mode", 1 }, { "f1_on", 1 }, { "f1_cut", 380 }, { "f1_res", 0.22f }, { "f1_drive", 0.45f }, { "l1_div", 3 }, { "volume", 1 } })
            .link (lfo1, "f1_cut", 0.16f).link (m1, "f1_cut", 0.4f).macro (1, "Open")
            .fx (Fx::distortion, { { "Drive", 10.0f }, { "Clean Low", 140.0f } }, 0.35f, 0, 0.0f, 0).fx (Fx::utility, { { "Mono Below", 130.0f } }, -1.0f, -1, 0.0f, 0),
        Sound ("Bass", "Struck Anvil").set ({ { "a_pos", 0 }, { "a_oct", -1 }, { "a_rand", 0 }, { "a_warp1", fm }, { "a_amt1", 0.1f }, { "b_on", 1 }, { "b_level", 0 }, { "b_rand", 0 }, { "b_oct", 0 }, { "e1_sustain", 0.55f }, { "e1_decay", 0.5f }, { "e2_decay", 0.22f }, { "e2_dcurve", 0.7f }, { "mode", 1 }, { "volume", 4 } })
            .link (env2, "a_amt1", 0.42f, false, velocity).link (m1, "a_amt1", 0.3f).macro (1, "Bite")
            .fx (Fx::compressor, { { "Threshold", -20.0f }, { "Ratio", 3.0f }, { "Attack", 0.015f } }, -1.0f, -1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 0.5f }, { "Low Cut", 250.0f } }, 0.08f, 2, 0.0f, 0),
        Sound ("Bass", "Grinding Wheel").set ({ { "a_table", table::engineRoom }, { "a_oct", -2 }, { "a_pos", 0.35f }, { "a_warp1", bendIn }, { "a_amt1", 0.2f }, { "sub_on", 1 }, { "sub_oct", -2 }, { "sub_route", 3 }, { "sub_level", 0.6f }, { "mode", 1 }, { "f1_on", 1 }, { "f1_type", vowel }, { "f1_cut", 900 }, { "f1_res", 0.45f }, { "f1_mix", 0.75f }, { "f1_drive", 0.5f }, { "l1_div", 9 }, { "volume", 8 } })
            .link (lfo1, "f1_shape", 0.8f).link (lfo1, "a_pos", 0.45f).link (m1, "a_amt1", 0.7f).draw (1, "0,0,0.3;0.4,1,-0.3;0.7,0.45,0.2;1,0,0").macro (1, "Teeth")
            .fx (Fx::compressor, { { "Threshold", -26.0f }, { "Ratio", 3.0f }, { "Lift", 0.4f } }, 0.6f, 1, 0.0f, 0).fx (Fx::utility, { { "Mono Below", 120.0f } }, -1.0f, -1, 0.0f, 0),
        Sound ("Bass", "Pump Room").set ({ { "a_table", table::slowRasp }, { "a_pos", 0.8f }, { "a_oct", -2 }, { "a_uni", 5 }, { "a_detune", 16 }, { "a_width", 0.5f }, { "sub_on", 1 }, { "sub_oct", -2 }, { "sub_route", 3 }, { "mode", 1 }, { "f1_on", 1 }, { "f1_type", ladder }, { "f1_cut", 140 }, { "f1_res", 0.35f }, { "f1_drive", 0.4f }, { "l1_div", 10 }, { "l2_div", 6 }, { "volume", 4.5f } })
            .link (lfo1, "f1_cut", 0.55f).link (m1, "l1_smooth", 0.6f).draw (1, "0,1,0.45;1,0,0").macro (1, "Rounder")
            .fx (Fx::chorus, { { "Low Cut", 250.0f } }, 0.25f, 0, 0.0f, 0).fx (Fx::utility, { { "Mono Below", 130.0f } }, -1.0f, -1, 0.0f, 0),
        Sound ("Bass", "Low Quarry").set ({ { "a_pos", 0.667f }, { "a_oct", -2 }, { "a_fine", -9 }, { "a_rand", 1 }, { "b_on", 1 }, { "b_pos", 0.667f }, { "b_oct", -2 }, { "b_fine", 9 }, { "b_level", 0.7f }, { "sub_on", 1 }, { "sub_oct", -2 }, { "sub_level", 0.4f }, { "sub_route", 3 }, { "mode", 2 }, { "glide", 0.08f }, { "f1_on", 1 }, { "f1_type", ladder }, { "f1_cut", 620 }, { "f1_res", 0.12f }, { "f1_drive", 0.3f }, { "l1_sync", 0 }, { "l1_rate", 0.17f }, { "l1_mode", 1 }, { "volume", 6 } })
            .link (lfo1, "f1_cut", 0.12f, true).link (m1, "f1_cut", 0.35f).link (m2, "x2_mix", 0.6f).macro (1, "Open").macro (2, "Smear")
            .fx (Fx::splitTwo, { { "Frequency", 140.0f } }, -1.0f, -1, 0.0f, 0).fx (Fx::phaser, { { "Depth", 0.4f }, { "Center", 900.0f } }, 0.3f, 1, 0.0f, 2).fx (Fx::distortion, { { "Drive", 12.0f } }, 0.35f, 1, 0.0f, 2).fx (Fx::compressor, { { "Threshold", -20.0f }, { "Ratio", 3.0f } }, -1.0f, -1, 0.0f, 0),
        Sound ("Bass", "Solid Core").set ({ { "a_pos", 0.08f }, { "a_oct", -2 }, { "a_rand", 0 }, { "a_level", 0.8f }, { "e1_decay", 0.9f }, { "e1_sustain", 0.6f }, { "e2_decay", 0.05f }, { "mode", 1 }, { "volume", 4.5f } })
            .link (env2, "a_coarse", 0.12f).link (m1, "x1_k1", 0.4f).macro (1, "Weight")
            .fx (Fx::distortion, { { "Drive", 12.0f }, { "High Cut", 3500.0f } }, 0.5f, 0, 0.0f, 0).fx (Fx::compressor, { { "Threshold", -16.0f }, { "Ratio", 4.0f }, { "Attack", 0.02f } }, -1.0f, -1, 0.0f, 0),
        Sound ("Bass", "Stamp Press").set ({ { "a_pos", 0 }, { "a_oct", -1 }, { "a_rand", 0 }, { "a_warp1", fm }, { "a_amt1", 0.12f }, { "b_on", 1 }, { "b_level", 0.35f }, { "b_oct", 0 }, { "b_rand", 0 }, { "e1_decay", 0.28f }, { "e1_sustain", 0.25f }, { "e1_release", 0.07f }, { "e2_decay", 0.09f }, { "mode", 1 }, { "volume", 2.5f } })
            .link (env2, "a_amt1", 0.35f).link (m1, "e1_decay", 0.25f).macro (1, "Length")
            .fx (Fx::distortion, { { "Drive", 8.0f } }, 0.4f, 1, 0.0f, 0).fx (Fx::eq, { { "Low", 90.0f }, { "Low Gain", 2.0f }, { "High", 5000.0f }, { "High Gain", 2.0f } }, -1.0f, -1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 0.5f }, { "Low Cut", 400.0f } }, 0.07f, 2, 0.0f, 0),

        Sound ("Lead", "Hundred Sparks").set ({ { "a_pos", 0.667f }, { "a_uni", 9 }, { "a_detune", 30 }, { "a_blend", 0.8f }, { "a_spread", 1 }, { "b_on", 1 }, { "b_pos", 0.667f }, { "b_oct", 1 }, { "b_uni", 7 }, { "b_detune", 24 }, { "b_level", 0.5f }, { "noise_on", 1 }, { "noise_level", 0.16f }, { "noise_colour", 0.6f }, { "f1_on", 1 }, { "f1_type", high12 }, { "f1_cut", 160 }, { "f1_res", 0 }, { "e1_release", 0.22f }, { "volume", -7.5f } })
            .link (m1, "a_detune", 0.3f).link (m1, "b_detune", 0.3f).link (m2, "f1_cut", 0.45f).macro (1, "Wider").macro (2, "Thinner")
            .fx (Fx::delay, { { "Left", n4 }, { "Feedback", 0.35f }, { "Low Cut", 300.0f } }, 0.16f, 1, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.7f }, { "Decay", 2.8f }, { "Low Cut", 250.0f } }, 0.22f, 0, 0.0f, 0),
        Sound ("Lead", "Slipping Belt").set ({ { "a_pos", 0.667f }, { "a_warp1", sync }, { "a_amt1", 0.25f }, { "a_uni", 3 }, { "a_detune", 9 }, { "mode", 2 }, { "glide", 0.09f }, { "e2_decay", 0.9f }, { "f1_on", 1 }, { "f1_cut", 6500 }, { "l1_sync", 0 }, { "l1_rate", 5.4f }, { "l1_delay", 0.3f }, { "l1_rise", 0.5f }, { "volume", -3.5f } })
            .link (env2, "a_amt1", 0.4f).link (lfo1, "a_fine", 0.09f, true).link (m1, "a_amt1", 0.5f).macro (1, "Tear")
            .fx (Fx::distortion, { { "Drive", 9.0f } }, 0.3f, 0, 0.0f, 0).fx (Fx::delay, { { "Left", d8 }, { "Right", n4 }, { "Low Cut", 300.0f } }, 0.18f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.6f } }, 0.12f, 1, 0.0f, 0),
        Sound ("Lead", "Copper Whistle").set ({ { "a_table", table::hollowReed }, { "a_pos", 0.15f }, { "a_oct", 1 }, { "noise_on", 1 }, { "noise_level", 0.22f }, { "noise_type", 1 }, { "noise_route", 1 }, { "f2_on", 1 }, { "f2_type", band12 }, { "f2_cut", 2200 }, { "f2_key", 1 }, { "f2_res", 0.6f }, { "mode", 2 }, { "glide", 0.07f }, { "e1_attack", 0.03f }, { "e1_release", 0.15f }, { "l1_sync", 0 }, { "l1_rate", 5 }, { "l1_delay", 0.35f }, { "l1_rise", 0.6f }, { "volume", -7.5f } })
            .link (lfo1, "a_fine", 0.11f, true).link (wheel, "a_pos", 0.5f).link (m1, "noise_level", 0.4f).macro (1, "Breath")
            .fx (Fx::delay, { { "Left", n8 }, { "Right", d8 } }, 0.14f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 2.4f } }, 0.22f, 0, 0.0f, 0),
        Sound ("Lead", "Factory Siren").set ({ { "a_table", table::thinBlade }, { "a_pos", 0.3f }, { "a_uni", 7 }, { "a_detune", 34 }, { "b_on", 1 }, { "b_pos", 0.667f }, { "b_oct", -1 }, { "b_uni", 5 }, { "b_detune", 28 }, { "c_on", 1 }, { "c_table", table::thinBlade }, { "c_pos", 0.1f }, { "c_oct", -2 }, { "c_level", 0.45f }, { "l1_div", 4 }, { "e2_decay", 0.12f }, { "mode", 2 }, { "glide", 0.1f }, { "volume", -3 } })
            .link (lfo1, "a_pos", 0.4f).link (env2, "a_coarse", 0.07f).link (env2, "b_coarse", 0.07f).link (m1, "a_detune", 0.4f).macro (1, "Swarm")
            .fx (Fx::phaser, { { "Depth", 0.5f } }, 0.35f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.2f }, { "Low Cut", 250.0f } }, 0.16f, 2, 0.0f, 0),
        Sound ("Lead", "Seven Arcs").set ({ { "a_pos", 0.667f }, { "a_uni", 7 }, { "a_detune", 20 }, { "a_spread", 1 }, { "a_blend", 0.8f }, { "b_on", 1 }, { "b_pos", 0.667f }, { "b_oct", -1 }, { "b_uni", 5 }, { "b_detune", 14 }, { "b_level", 0.45f }, { "f1_on", 1 }, { "f1_type", high12 }, { "f1_cut", 150 }, { "f1_res", 0 }, { "f2_on", 1 }, { "series", 1 }, { "f2_type", low24 }, { "f2_cut", 11000 }, { "e1_release", 0.2f }, { "volume", -2 } })
            .link (m1, "a_detune", 0.3f).link (m2, "f2_cut", -0.45f).link (m3, "x3_mix", 0.4f).macro (1, "Wider").macro (2, "Darker").macro (3, "Space")
            .fx (Fx::compressor, { { "Threshold", -24.0f }, { "Ratio", 3.0f }, { "Lift", 0.25f }, { "High", 2.0f } }, 0.5f, 1, 0.0f, 0).fx (Fx::delay, { { "Left", n4 }, { "Feedback", 0.35f }, { "Low Cut", 400.0f } }, 0.15f, 1, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.65f }, { "Decay", 2.6f }, { "Low Cut", 300.0f } }, 0.2f, 0, 0.0f, 0),
        Sound ("Lead", "Bright Filings").set ({ { "a_pos", 1 }, { "a_uni", 5 }, { "a_detune", 12 }, { "b_on", 1 }, { "b_pos", 0.667f }, { "b_uni", 7 }, { "b_detune", 24 }, { "b_level", 0.6f }, { "c_on", 1 }, { "c_pos", 0.667f }, { "c_oct", 1 }, { "c_uni", 3 }, { "c_level", 0.3f }, { "mode", 2 }, { "glide", 0.05f }, { "e2_decay", 0.05f }, { "volume", -7 } })
            .link (env2, "a_coarse", 0.06f).link (env2, "b_coarse", 0.06f).link (m1, "x1_k1", 0.35f).link (m2, "x3_mix", 0.4f).macro (1, "Push").macro (2, "Space")
            .fx (Fx::distortion, { { "Drive", 8.0f }, { "Clean Low", 200.0f } }, 0.25f, 1, 0.0f, 0).fx (Fx::delay, { { "Left", n8 }, { "Right", d8 }, { "Low Cut", 400.0f } }, 0.16f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 2.0f } }, 0.18f, 1, 0.0f, 0),
        Sound ("Lead", "Vocal Alloy").set ({ { "a_table", table::openMouth }, { "a_pos", 0.4f }, { "a_uni", 4 }, { "a_detune", 12 }, { "b_on", 1 }, { "b_pos", 0.6f }, { "b_oct", 1 }, { "b_level", 0.3f }, { "mode", 2 }, { "glide", 0.09f }, { "f1_on", 1 }, { "f1_type", vowel }, { "f1_cut", 1200 }, { "f1_res", 0.5f }, { "f1_mix", 0.7f }, { "l1_sync", 0 }, { "l1_rate", 5.3f }, { "l1_delay", 0.25f }, { "l1_rise", 0.4f }, { "e2_attack", 0.02f }, { "e2_decay", 0.35f }, { "volume", 5 } })
            .link (env2, "f1_shape", 0.6f).link (lfo1, "a_fine", 0.1f, true).link (m1, "f1_shape", 0.5f).macro (1, "Vowel")
            .fx (Fx::chorus, {  }, 0.3f, 1, 0.0f, 0).fx (Fx::delay, { { "Left", d8 }, { "Feedback", 0.4f } }, 0.18f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 2.4f } }, 0.24f, 1, 0.0f, 0),

        Sound ("Pluck", "Iron Drops").set ({ { "a_pos", 0.55f }, { "a_uni", 3 }, { "a_detune", 10 }, { "b_on", 1 }, { "b_table", table::struckBell }, { "b_pos", 0.2f }, { "b_oct", 1 }, { "b_level", 0.4f }, { "e1_decay", 0.45f }, { "e1_sustain", 0 }, { "e1_release", 0.3f }, { "e2_decay", 0.2f }, { "f1_on", 1 }, { "f1_cut", 350 }, { "f1_res", 0.2f }, { "f1_key", 0.5f }, { "volume", -1 } })
            .link (env2, "f1_cut", 0.5f).link (velocity, "f1_cut", 0.15f).link (m1, "e1_decay", 0.3f).link (m1, "e2_decay", 0.25f).macro (1, "Longer")
            .fx (Fx::delay, { { "Left", d8 }, { "Feedback", 0.42f } }, 0.2f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 2.2f } }, 0.2f, 1, 0.0f, 0),
        Sound ("Pluck", "Tight Wire").set ({ { "a_on", 0 }, { "noise_on", 1 }, { "noise_level", 0 }, { "noise_type", 1 }, { "f1_on", 1 }, { "f1_type", comb }, { "f1_cut", 261.6f }, { "f1_key", 1 }, { "f1_res", 0.985f }, { "f1_shape", 0.45f }, { "e1_decay", 1.6f }, { "e1_sustain", 0 }, { "e1_release", 0.5f }, { "e2_decay", 0.025f }, { "volume", 9.5f } })
            .link (env2, "noise_level", 1).link (m1, "f1_shape", 0.45f).macro (1, "Felt")
            .fx (Fx::eq, { { "Mid", 2400.0f }, { "Mid Gain", 2.0f } }, -1.0f, -1, 0.0f, 0).fx (Fx::convolver, {  }, 0.12f, 3, 0.0f, 0),
        Sound ("Pluck", "Rail Yard Stab").set ({ { "a_pos", 0.667f }, { "a_uni", 7 }, { "a_detune", 26 }, { "a_stack", 2 }, { "b_on", 1 }, { "b_pos", 0.9f }, { "b_uni", 5 }, { "b_detune", 20 }, { "b_level", 0.5f }, { "e1_decay", 0.32f }, { "e1_sustain", 0 }, { "e1_release", 0.18f }, { "e2_decay", 0.24f }, { "f1_on", 1 }, { "f1_type", ladder }, { "f1_cut", 500 }, { "f1_drive", 0.25f }, { "volume", 5.5f } })
            .link (env2, "f1_cut", 0.5f).link (m1, "f1_cut", 0.3f).macro (1, "Open")
            .fx (Fx::compressor, { { "Threshold", -22.0f }, { "Ratio", 4.0f }, { "Attack", 0.02f } }, -1.0f, -1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 0.9f }, { "Low Cut", 250.0f } }, 0.16f, 2, 0.0f, 0),
        Sound ("Pluck", "Dotted Spark").set ({ { "a_pos", 0.667f }, { "a_uni", 3 }, { "a_detune", 9 }, { "b_on", 1 }, { "b_pos", 1 }, { "b_level", 0.35f }, { "b_oct", 1 }, { "e1_decay", 0.3f }, { "e1_sustain", 0 }, { "e1_release", 0.2f }, { "e2_decay", 0.13f }, { "e2_dcurve", 0.7f }, { "f1_on", 1 }, { "f1_cut", 420 }, { "f1_res", 0.2f }, { "f1_key", 0.4f }, { "volume", 3.5f } })
            .link (env2, "f1_cut", 0.48f).link (velocity, "f1_cut", 0.12f).link (m1, "e2_decay", 0.2f).link (m1, "e1_decay", 0.2f).link (m2, "x1_mix", 0.3f).macro (1, "Longer").macro (2, "Echo")
            .fx (Fx::delay, { { "Left", d8 }, { "Feedback", 0.45f }, { "Low Cut", 350.0f }, { "High Cut", 6000.0f } }, 0.24f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 2.0f }, { "Low Cut", 300.0f } }, 0.18f, 1, 0.0f, 0),
        Sound ("Pluck", "Glass Rivet").set ({ { "a_pos", 0 }, { "a_rand", 0 }, { "a_warp1", fm }, { "a_amt1", 0.05f }, { "b_on", 1 }, { "b_level", 0 }, { "b_rand", 0 }, { "b_oct", 1 }, { "b_semi", 7 }, { "c_on", 1 }, { "c_table", table::struckBell }, { "c_pos", 0.4f }, { "c_oct", 1 }, { "c_level", 0.25f }, { "e1_decay", 0.55f }, { "e1_sustain", 0 }, { "e1_release", 0.35f }, { "e2_decay", 0.1f }, { "volume", 0.5f } })
            .link (env2, "a_amt1", 0.3f, false, velocity).link (m1, "a_amt1", 0.25f).macro (1, "Glass")
            .fx (Fx::chorus, { { "Depth", 0.25f } }, 0.3f, 1, 0.0f, 0).fx (Fx::delay, { { "Left", d8 }, { "Right", n4 }, { "Feedback", 0.4f } }, 0.24f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 3.0f } }, 0.24f, 0, 0.0f, 0),
        Sound ("Pluck", "Copper Pizzicato").set ({ { "a_pos", 0.4f }, { "a_uni", 4 }, { "a_detune", 14 }, { "noise_on", 1 }, { "noise_level", 0 }, { "e1_decay", 0.2f }, { "e1_sustain", 0 }, { "e1_release", 0.15f }, { "e2_decay", 0.02f }, { "e3_decay", 0.1f }, { "f1_on", 1 }, { "f1_type", low24 }, { "f1_cut", 700 }, { "f1_key", 0.5f }, { "volume", 10 } })
            .link (env2, "noise_level", 0.5f).link (env1 + 2, "f1_cut", 0.35f).link (m1, "f1_cut", 0.3f).macro (1, "Open")
            .fx (Fx::compressor, { { "Threshold", -24.0f }, { "Ratio", 3.0f }, { "Attack", 0.02f } }, -1.0f, -1, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.8f }, { "Decay", 1.3f } }, 0.24f, 2, 0.0f, 0),
        Sound ("Pluck", "Wire Harp").set ({ { "a_uni", 2 }, { "a_detune", 6 }, { "b_on", 1 }, { "b_oct", 1 }, { "b_level", 0.3f }, { "e1_release", 1.4f }, { "f1_on", 1 }, { "f1_cut", 2600 }, { "f1_key", 0.6f }, { "volume", 9.5f } })
            .sound (0, Kind::sample, "factory:Plucked Wire", 48).sound (1, Kind::sample, "factory:Struck Tin").link (velocity, "f1_cut", 0.2f).link (m1, "b_level", 0.6f).macro (1, "Tin")
            .fx (Fx::delay, { { "Left", d8 }, { "Feedback", 0.35f }, { "Low Cut", 300.0f } }, 0.16f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 2.4f } }, 0.2f, 1, 0.0f, 0),

        Sound ("Chords", "Wide Weld").set ({ { "a_pos", 0.667f }, { "a_uni", 7 }, { "a_detune", 24 }, { "a_spread", 1 }, { "b_on", 1 }, { "b_pos", 1 }, { "b_level", 0.25f }, { "b_uni", 2 }, { "c_on", 1 }, { "c_pos", 0.667f }, { "c_oct", 1 }, { "c_uni", 5 }, { "c_level", 0.3f }, { "f1_on", 1 }, { "f1_cut", 7000 }, { "f1_res", 0.05f }, { "e1_release", 0.25f }, { "volume", -2 } })
            .link (m1, "f1_cut", -0.45f).link (m2, "x1_mix", 0.4f).macro (1, "Close").macro (2, "Crush")
            .fx (Fx::compressor, { { "Threshold", -28.0f }, { "Ratio", 4.0f }, { "Lift", 0.45f }, { "High", 2.0f } }, 0.55f, 1, 0.0f, 0).fx (Fx::utility, { { "Low Cut", 110.0f }, { "Width", 1.15f } }, -1.0f, -1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 2.2f }, { "Low Cut", 300.0f } }, 0.2f, 0, 0.0f, 0),
        Sound ("Chords", "Pressed Sheets").set ({ { "a_pos", 0.667f }, { "a_uni", 5 }, { "a_detune", 18 }, { "a_stack", 1 }, { "b_on", 1 }, { "b_pos", 1 }, { "b_oct", -1 }, { "b_level", 0.22f }, { "noise_on", 1 }, { "noise_level", 0.08f }, { "e1_attack", 0.02f }, { "e1_release", 0.35f }, { "l1_div", 6 }, { "f1_on", 1 }, { "f1_cut", 5000 }, { "volume", -2 } })
            .link (lfo1, "a_level", 0.35f).link (lfo1, "f1_cut", 0.2f).link (m1, "f1_cut", 0.25f).draw (1, "0,0,-0.4;0.45,1,0.2;1,1,0").macro (1, "Open")
            .fx (Fx::compressor, { { "Threshold", -26.0f }, { "Ratio", 4.0f }, { "Lift", 0.4f } }, 0.6f, 1, 0.0f, 0).fx (Fx::widener, { { "Voices", 4.0f }, { "Detune", 12.0f } }, 0.3f, -1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 2.4f }, { "Low Cut", 300.0f } }, 0.22f, 1, 0.0f, 0),
        Sound ("Chords", "Velvet Clamp").set ({ { "a_table", table::hollowReed }, { "a_pos", 0.3f }, { "a_uni", 3 }, { "a_detune", 10 }, { "b_on", 1 }, { "b_pos", 0.33f }, { "b_level", 0.4f }, { "e1_attack", 0.01f }, { "e1_decay", 1.2f }, { "e1_sustain", 0.4f }, { "e1_release", 0.3f }, { "e2_decay", 0.4f }, { "f1_on", 1 }, { "f1_cut", 900 }, { "f1_key", 0.4f }, { "volume", -2 } })
            .link (env2, "f1_cut", 0.2f).link (velocity, "f1_cut", 0.15f).link (m1, "x2_k7", 0.6f).macro (1, "Worn")
            .fx (Fx::chorus, { { "Depth", 0.45f } }, 0.4f, 1, 0.0f, 0).fx (Fx::delay, { { "Left", n8 }, { "Right", d8 }, { "Wobble", 0.2f }, { "High Cut", 3500.0f } }, 0.16f, 2, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.8f } }, 0.18f, 1, 0.0f, 0),

        Sound ("Keys", "Tin Tines").set ({ { "a_pos", 0 }, { "a_rand", 0 }, { "a_warp1", pd }, { "a_from", 1 }, { "b_on", 1 }, { "b_level", 0 }, { "b_rand", 0 }, { "b_oct", 2 }, { "c_on", 1 }, { "c_pos", 0 }, { "c_fine", 5 }, { "c_rand", 0 }, { "c_level", 0.45f }, { "e1_decay", 2.6f }, { "e1_sustain", 0 }, { "e1_release", 0.35f }, { "e2_decay", 0.7f }, { "velocity", 0.8f }, { "volume", -2.5f } })
            .link (env2, "a_amt1", 0.42f, false, velocity).link (m1, "a_amt1", 0.35f).macro (1, "Bell")
            .fx (Fx::chorus, { { "Depth", 0.35f } }, 0.35f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.8f } }, 0.16f, 1, 0.0f, 0),
        Sound ("Keys", "Workshop Organ").set ({ { "a_table", table::stoppedPipe }, { "a_pos", 0.45f }, { "a_rand", 1 }, { "b_on", 1 }, { "b_table", table::stoppedPipe }, { "b_pos", 0.2f }, { "b_fine", 6 }, { "b_level", 0.5f }, { "noise_on", 1 }, { "noise_level", 0 }, { "e2_decay", 0.03f }, { "e1_release", 0.05f }, { "velocity", 0.1f }, { "l1_sync", 0 }, { "l1_rate", 6.2f }, { "volume", -5 } })
            .link (m1, "a_pos", 0.5f).link (env2, "noise_level", 0.35f).link (lfo1, "a_fine", 0.08f, true, wheel).macro (1, "Pipes")
            .fx (Fx::chorus, { { "Rate", 0.62f }, { "Depth", 0.3f } }, 0.4f, 1, 0.0f, 0).fx (Fx::convolver, {  }, 0.1f, 1, 0.0f, 0),
        Sound ("Keys", "Warm Filament").set ({ { "a_table", table::hollowReed }, { "a_pos", 0.4f }, { "a_uni", 3 }, { "a_detune", 8 }, { "sub_on", 1 }, { "sub_level", 0.45f }, { "e1_decay", 1.8f }, { "e1_sustain", 0.35f }, { "e1_release", 0.3f }, { "e2_decay", 0.9f }, { "f1_on", 1 }, { "f1_cut", 700 }, { "f1_key", 0.6f }, { "f1_drive", 0.35f }, { "volume", -3.5f } })
            .link (env2, "f1_cut", 0.22f).link (velocity, "f1_cut", 0.18f).link (m1, "f1_drive", 0.6f).macro (1, "Glow")
            .fx (Fx::distortion, { { "Drive", 6.0f } }, 0.25f, 0, 0.0f, 0).fx (Fx::chorus, {  }, 0.25f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.4f } }, 0.12f, 1, 0.0f, 0),
        Sound ("Keys", "Radio Ore").set ({ { "a_pos", 0.2f }, { "a_uni", 2 }, { "a_detune", 7 }, { "b_on", 1 }, { "b_pos", 0 }, { "b_oct", 1 }, { "b_level", 0.3f }, { "noise_on", 1 }, { "noise_type", 3 }, { "noise_level", 0.05f }, { "e1_decay", 1.5f }, { "e1_sustain", 0.2f }, { "e1_release", 0.25f }, { "drift", 0.6f }, { "l1_sync", 0 }, { "l1_rate", 0.7f }, { "volume", -5.5f } })
            .link (lfo1, "a_fine", 0.05f, true).link (lfo1, "b_fine", 0.05f, true).link (m1, "x1_mix", 0.5f).macro (1, "Broken")
            .fx (Fx::distortion, { { "Drive", 6.0f }, { "Grain", 0.55f } }, 0.25f, 7, 0.0f, 0).fx (Fx::filter, { { "Cutoff", 3200.0f }, { "Reso", 0.1f } }, -1.0f, -1, 0.0f, 0).fx (Fx::delay, { { "Left", n8 }, { "Right", n8 }, { "Wobble", 0.4f } }, 0.16f, 2, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.1f } }, 0.14f, 2, 0.0f, 0),
        Sound ("Keys", "Rod Piano").set ({ { "e1_release", 0.5f }, { "velocity", 0.8f }, { "f1_on", 1 }, { "f1_cut", 7000 }, { "f1_key", 0.4f }, { "volume", 7 } })
            .sound (0, Kind::multisample, "factory:Hammered Rods").link (velocity, "f1_cut", 0.15f).link (m1, "f1_cut", -0.4f).macro (1, "Felt")
            .fx (Fx::chorus, { { "Depth", 0.25f } }, 0.18f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.8f }, { "Low Cut", 200.0f } }, 0.16f, 0, 0.0f, 0),
        Sound ("Keys", "Pipe Breath").set ({ { "b_on", 1 }, { "b_oct", 1 }, { "b_level", 0.3f }, { "e1_attack", 0.05f }, { "e1_release", 0.35f }, { "l1_sync", 0 }, { "l1_rate", 5.2f }, { "volume", 0.5f } })
            .sound (0, Kind::multisample, "factory:Breathing Pipes").sound (1, Kind::multisample, "factory:Breathing Pipes").link (lfo1, "a_level", -0.25f, false, wheel).link (m1, "b_level", 0.5f).macro (1, "Upper Rank")
            .fx (Fx::reverb, { { "Size", 0.7f }, { "Decay", 3.2f }, { "Low Cut", 180.0f } }, 0.26f, 0, 0.0f, 0),
        Sound ("Keys", "Tin Carillon").set ({ { "a_uni", 2 }, { "a_detune", 5 }, { "b_on", 1 }, { "b_semi", 7 }, { "b_oct", 1 }, { "b_level", 0.18f }, { "b_warp1", ring }, { "b_amt1", 0.3f }, { "b_from", 0 }, { "e1_release", 2.5f }, { "volume", 1.5f } })
            .sound (0, Kind::sample, "factory:Struck Tin").sound (1, Kind::sample, "factory:Struck Tin").link (velocity, "b_level", 0.2f).link (m1, "b_amt1", 0.7f).macro (1, "Alloy")
            .fx (Fx::reverb, { { "Size", 0.8f }, { "Decay", 4.5f }, { "Low Cut", 250.0f } }, 0.3f, 1, 0.0f, 0),

        Sound ("Pad", "Magnetic North").set ({ { "a_table", table::dustCloud }, { "a_pos", 0.2f }, { "a_uni", 7 }, { "a_detune", 16 }, { "a_pos_spread", 0.35f }, { "b_on", 1 }, { "b_pos", 0.6f }, { "b_oct", -1 }, { "b_uni", 5 }, { "b_detune", 14 }, { "b_level", 0.55f }, { "e1_attack", 0.9f }, { "e1_release", 1.8f }, { "f1_on", 1 }, { "f1_cut", 1400 }, { "f1_split", 5 }, { "l1_type", 1 }, { "l1_sync", 0 }, { "l1_rate", 0.11f }, { "drift", 0.4f }, { "volume", -1 } })
            .link (lfo1, "a_pos", 0.5f).link (lfoY1, "f1_cut", 0.18f, true).link (m1, "f1_cut", 0.35f).macro (1, "Brighter")
            .fx (Fx::widener, { { "Voices", 4.0f }, { "Detune", 10.0f } }, 0.3f, -1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 6.0f }, { "Low Cut", 200.0f } }, 0.36f, 3, 0.0f, 0),
        Sound ("Pad", "Slow Rust").set ({ { "a_table", table::slowRasp }, { "a_pos", 0.45f }, { "a_uni", 5 }, { "a_detune", 20 }, { "b_on", 1 }, { "b_table", table::gravel }, { "b_pos", 0.1f }, { "b_uni", 4 }, { "b_level", 0.35f }, { "noise_on", 1 }, { "noise_type", 2 }, { "noise_level", 0.25f }, { "e1_attack", 1.4f }, { "e1_release", 2.4f }, { "l1_type", 2 }, { "l1_sync", 0 }, { "l1_rate", 0.3f }, { "f1_on", 1 }, { "f1_cut", 900 }, { "drift", 0.7f }, { "volume", -5 } })
            .link (lfo1, "a_pos", 0.3f, true).link (lfoY1, "b_pos", 0.7f).link (m1, "b_level", 0.5f).macro (1, "Corrode")
            .fx (Fx::delay, { { "Left", n4 }, { "Right", d8 }, { "Wobble", 0.5f }, { "High Cut", 3500.0f } }, 0.18f, 2, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.8f }, { "Decay", 5.0f } }, 0.34f, 0, 0.0f, 0),
        Sound ("Pad", "Choir of Steel").set ({ { "a_table", table::openMouth }, { "a_pos", 0.3f }, { "a_uni", 6 }, { "a_detune", 17 }, { "a_stack", 1 }, { "b_on", 1 }, { "b_table", table::openMouth }, { "b_pos", 0.5f }, { "b_oct", -1 }, { "b_uni", 4 }, { "b_level", 0.6f }, { "e1_attack", 0.5f }, { "e1_release", 1.2f }, { "l1_div", 1 }, { "volume", -6.5f } })
            .link (lfo1, "a_pos", 0.35f).link (m1, "b_pos", 0.45f, true).macro (1, "Vowel", 0.5f)
            .fx (Fx::chorus, { { "Depth", 0.4f } }, 0.35f, 2, 0.0f, 0).fx (Fx::convolver, { { "Low Cut", 180.0f } }, 0.24f, 1, 0.0f, 0),
        Sound ("Pad", "Drifting Poles").set ({ { "a_table", table::slowRasp }, { "a_pos", 0.4f }, { "a_uni", 6 }, { "a_detune", 16 }, { "b_on", 1 }, { "b_table", table::hollowReed }, { "b_pos", 0.5f }, { "b_oct", 1 }, { "b_uni", 3 }, { "b_level", 0.35f }, { "f1_on", 1 }, { "f1_cut", 1600 }, { "f1_split", 4 }, { "e1_attack", 1.1f }, { "e1_release", 2.2f }, { "l1_sync", 0 }, { "l1_rate", 0.07f }, { "l1_mode", 1 }, { "l2_sync", 0 }, { "l2_rate", 0.113f }, { "l2_mode", 1 }, { "l3_sync", 0 }, { "l3_rate", 0.19f }, { "l3_mode", 1 }, { "volume", -4 } })
            .link (lfo1, "a_pos", 0.35f, true).link (lfo2, "f1_cut", 0.16f, true).link (lfo1 + 2, "b_level", 0.25f, true).link (m1, "f1_cut", 0.3f).macro (1, "Brighter")
            .fx (Fx::chorus, { { "Rate", 0.2f } }, 0.35f, 2, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.8f }, { "Decay", 6.0f }, { "Low Cut", 220.0f } }, 0.38f, 0, 0.0f, 0),
        Sound ("Pad", "Cold Aurora").set ({ { "a_table", table::dustCloud }, { "a_pos", 0.6f }, { "a_oct", 1 }, { "a_uni", 5 }, { "a_detune", 12 }, { "b_on", 1 }, { "b_pos", 0.15f }, { "b_uni", 2 }, { "b_level", 0.6f }, { "noise_on", 1 }, { "noise_type", 1 }, { "noise_level", 0.12f }, { "e1_attack", 1.6f }, { "e1_release", 3 }, { "l1_type", 1 }, { "l1_sync", 0 }, { "l1_rate", 0.05f }, { "f1_on", 1 }, { "f1_cut", 3000 }, { "volume", -2.5f } })
            .link (lfo1, "a_pos", 0.4f, true).link (lfoY1, "x1_mix", 0.3f).link (m1, "x3_mix", 0.4f).macro (1, "Distance")
            .fx (Fx::shifter, { { "Shift", 3.0f }, { "Fine", 0.0f } }, 0.15f, 1, 0.0f, 0).fx (Fx::delay, { { "Left", bar }, { "Feedback", 0.5f }, { "Low Cut", 400.0f }, { "High Cut", 5000.0f } }, 0.2f, 1, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.8f }, { "Decay", 9.0f }, { "Low Cut", 250.0f } }, 0.45f, 3, 0.0f, 0),
        Sound ("Pad", "Frosted Choir").set ({ { "a_loop", 1 }, { "a_speed", 0.25f }, { "a_grains", 40 }, { "a_size", 0.22f }, { "a_spray", 0.35f }, { "a_pitch_spray", 7 }, { "a_pan_spray", 0.8f }, { "b_on", 1 }, { "b_loop", 1 }, { "b_oct", 1 }, { "b_grains", 16 }, { "b_size", 0.3f }, { "b_spray", 0.5f }, { "b_window", 3 }, { "b_level", 0.35f }, { "f1_on", 1 }, { "f1_cut", 5000 }, { "e1_attack", 0.9f }, { "e1_release", 2.4f }, { "volume", 2 } })
            .sound (0, Kind::granular, "factory:Glass Choir").sound (1, Kind::granular, "factory:Glass Choir").link (m1, "f1_cut", -0.35f).link (m2, "b_level", 0.5f).macro (1, "Thaw").macro (2, "Halo")
            .fx (Fx::chorus, { { "Rate", 0.2f } }, 0.25f, 2, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.85f }, { "Decay", 6.0f }, { "Low Cut", 220.0f } }, 0.36f, 3, 0.0f, 0),
        Sound ("Pad", "Long Girder").set ({ { "a_loop", 2 }, { "a_speed", 0.3f }, { "a_uni", 3 }, { "a_detune", 12 }, { "a_sieve", 0.6f }, { "l1_sync", 0 }, { "l1_rate", 0.08f }, { "l1_mode", 1 }, { "sub_on", 1 }, { "sub_level", 0.3f }, { "e1_attack", 0.7f }, { "e1_release", 1.6f }, { "volume", -8.5f } })
            .sound (0, Kind::spectral, "factory:Bowed Girder", 48).sieve (0, "0,1,0;0.5,0.9,0;0.62,0.2,0;0.72,0.9,0;0.85,0.3,0;1,0.1,0").link (lfo1, "a_sieve_shift", 0.12f, true).link (m1, "a_timbre", 0.4f, true).macro (1, "Body", 0.5f)
            .fx (Fx::reverb, { { "Size", 0.7f }, { "Decay", 4.0f }, { "Low Cut", 150.0f } }, 0.28f, 1, 0.0f, 0),
        Sound ("Pad", "Ember Field").set ({ { "a_loop", 1 }, { "a_speed", 0.4f }, { "a_uni", 2 }, { "a_detune", 9 }, { "b_on", 1 }, { "b_loop", 1 }, { "b_grains", 9 }, { "b_size", 0.35f }, { "b_spray", 1.2f }, { "b_pan_spray", 1 }, { "b_level", 0.4f }, { "e1_attack", 1.2f }, { "e1_release", 3 }, { "f1_on", 1 }, { "f1_cut", 6000 }, { "volume", 12 } })
            .sound (0, Kind::spectral, "factory:Slow Furnace", 36).sound (1, Kind::granular, "factory:Tuned Rain").link (m1, "b_level", 0.5f).link (m2, "a_timbre", 0.35f).macro (1, "Sparks").macro (2, "Heat")
            .fx (Fx::delay, { { "Left", bar }, { "Feedback", 0.45f }, { "Low Cut", 400.0f } }, 0.18f, 1, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.9f }, { "Decay", 7.0f }, { "Low Cut", 180.0f } }, 0.34f, 0, 0.0f, 0),
        Sound ("Pad", "Frozen Vowel").set ({ { "a_loop", 1 }, { "a_speed", 0 }, { "a_uni", 3 }, { "a_detune", 14 }, { "l1_sync", 0 }, { "l1_rate", 0.06f }, { "l1_mode", 1 }, { "e1_attack", 0.4f }, { "e1_release", 1.5f }, { "volume", 2 } })
            .sound (0, Kind::spectral, "factory:Glass Choir").link (lfo1, "a_pos", 0.6f).link (m1, "a_timbre", 0.35f, true).macro (1, "Mouth", 0.5f)
            .fx (Fx::chorus, { { "Depth", 0.35f } }, 0.3f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 4.0f }, { "Low Cut", 200.0f } }, 0.28f, 0, 0.0f, 0),

        Sound ("Rhythm", "Sixteen Hammers").set ({ { "a_pos", 0.667f }, { "a_uni", 7 }, { "a_detune", 22 }, { "f1_on", 1 }, { "f1_cut", 2200 }, { "l1_div", 3 }, { "l1_mode", 1 }, { "e1_release", 0.12f }, { "volume", -5.5f } })
            .link (lfo1, "a_level", -0.7f).link (m1, "f1_cut", 0.3f)
            .draw (1, "0,0,0;0.12,0,0;0.125,1,0;0.18,1,0;0.185,0,0;0.31,0,0;0.315,1,0;0.37,1,0;0.375,0,0;0.62,0,0;0.625,1,0;0.68,1,0;0.685,0,0;0.87,0,0;0.875,1,0;1,1,0").macro (1, "Open")
            .fx (Fx::delay, { { "Left", d16 }, { "Feedback", 0.4f } }, 0.16f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.0f } }, 0.14f, 2, 0.0f, 0),
        Sound ("Rhythm", "Random Welder").set ({ { "a_table", table::brightRib }, { "a_pos", 0.3f }, { "a_uni", 2 }, { "l1_type", 4 }, { "l1_div", 12 }, { "l2_div", 12 }, { "f1_on", 1 }, { "f1_type", band12 }, { "f1_cut", 1200 }, { "f1_res", 0.3f }, { "f1_mix", 0.7f }, { "e1_release", 0.1f }, { "volume", 1.5f } })
            .link (lfo1, "a_pos", 0.7f, true).link (lfoY1, "f1_cut", 0.4f, true).link (lfo2, "a_level", -0.5f).draw (2, "0,0,-0.5;1,1,0")
            .fx (Fx::flanger, { { "Feedback", 0.6f } }, 0.3f, 0, 0.0f, 0).fx (Fx::delay, { { "Left", d8 }, { "Feedback", 0.5f } }, 0.22f, 1, 0.0f, 0).fx (Fx::reverb, {  }, 0.14f, 1, 0.0f, 0),
        Sound ("Rhythm", "Breathing Bellows").set ({ { "a_pos", 0.667f }, { "a_uni", 7 }, { "a_detune", 22 }, { "b_on", 1 }, { "b_pos", 1 }, { "b_oct", -1 }, { "b_level", 0.3f }, { "f1_on", 1 }, { "f1_cut", 4500 }, { "l1_div", 6 }, { "l1_mode", 1 }, { "e1_release", 0.3f }, { "volume", -1.5f } })
            .link (lfo1, "x3_level", -0.9f).link (m1, "f1_cut", 0.25f).draw (1, "0,1,0.3;0.7,0,0;1,0,0").macro (1, "Open")
            .fx (Fx::compressor, { { "Threshold", -26.0f }, { "Lift", 0.3f } }, 0.4f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 2.5f }, { "Low Cut", 250.0f } }, 0.28f, 0, 0.0f, 0).fx (Fx::utility, {  }, -1.0f, -1, 0.0f, 0),
        Sound ("Rhythm", "Rolling Bearings").set ({ { "a_pos", 0.55f }, { "a_uni", 3 }, { "a_detune", 10 }, { "b_on", 1 }, { "b_table", table::brightRib }, { "b_pos", 0.3f }, { "b_oct", 1 }, { "b_level", 0.3f }, { "f1_on", 1 }, { "f1_type", low24 }, { "f1_cut", 500 }, { "f1_res", 0.3f }, { "l1_div", 12 }, { "l1_mode", 1 }, { "l2_div", 2 }, { "l2_mode", 1 }, { "e1_release", 0.15f }, { "volume", 1 } })
            .link (lfo1, "a_level", -0.6f).link (lfo1, "f1_cut", -0.2f).link (lfo2, "f1_cut", 0.4f).link (m1, "f1_cut", 0.25f).draw (1, "0,0,0.4;1,1,0").macro (1, "Open")
            .fx (Fx::delay, { { "Left", d8 }, { "Feedback", 0.5f }, { "Low Cut", 400.0f } }, 0.24f, 1, 0.0f, 0).fx (Fx::phaser, {  }, 0.25f, 0, 0.0f, 0).fx (Fx::reverb, {  }, 0.14f, 1, 0.0f, 0),

        Sound ("FX", "Rising Furnace").set ({ { "a_pos", 0.667f }, { "a_uni", 9 }, { "a_detune", 45 }, { "noise_on", 1 }, { "noise_level", 0.5f }, { "l1_div", 2 }, { "l1_mode", 2 }, { "f1_on", 1 }, { "f1_cut", 200 }, { "f1_res", 0.3f }, { "e1_release", 0.4f }, { "volume", -6.5f } })
            .link (lfo1, "f1_cut", 0.62f).link (lfo1, "a_coarse", 0.25f).draw (1, "0,0,-0.25;1,1,0")
            .fx (Fx::widener, { { "Detune", 20.0f } }, 0.35f, -1, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.8f }, { "Decay", 4.0f } }, 0.3f, 0, 0.0f, 0),
        Sound ("FX", "Falling Girder").set ({ { "a_table", table::ironCore }, { "a_pos", 0.6f }, { "a_warp1", ring }, { "a_amt1", 0.7f }, { "a_from", 1 }, { "b_on", 1 }, { "b_level", 0 }, { "b_coarse", 6.3f }, { "e1_decay", 3.5f }, { "e1_sustain", 0 }, { "e1_release", 1.5f }, { "e2_decay", 2.5f }, { "e3_decay", 0.05f }, { "noise_on", 1 }, { "noise_level", 0 }, { "volume", -3.5f } })
            .link (env2, "a_coarse", 0.25f).link (env3, "noise_level", 0.7f).link (env2, "a_pos", 0.4f).link (m1, "b_coarse", 0.3f).macro (1, "Alloy")
            .fx (Fx::convolver, {  }, 0.35f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 4.0f } }, 0.2f, 0, 0.0f, 0),
        Sound ("FX", "Stray Current").set ({ { "a_table", table::coarseGrit }, { "a_pos", 0.5f }, { "a_warp1", squeeze }, { "a_amt1", 0.3f }, { "noise_on", 1 }, { "noise_type", 3 }, { "noise_level", 0.7f }, { "l1_type", 3 }, { "l1_sync", 0 }, { "l1_rate", 2.2f }, { "f1_on", 1 }, { "f1_type", low24 }, { "f1_cut", 2400 }, { "f1_res", 0.5f }, { "volume", -9 } })
            .link (lfo1, "a_amt1", 0.8f, true).link (lfoY1, "f1_cut", 0.3f, true).link (m1, "a_coarse", 0.25f, true).macro (1, "Voltage", 0.5f)
            .fx (Fx::shifter, { { "Shift", 35.0f } }, 0.4f, 1, 0.0f, 0).fx (Fx::delay, { { "Left", d16 }, { "Feedback", 0.55f } }, 0.25f, 1, 0.0f, 0).fx (Fx::reverb, {  }, 0.2f, 2, 0.0f, 0),
        Sound ("FX", "Liftoff Grinder").set ({ { "a_on", 0 }, { "noise_on", 1 }, { "noise_level", 0.8f }, { "b_on", 1 }, { "b_pos", 0.667f }, { "b_uni", 7 }, { "b_detune", 40 }, { "b_level", 0.3f }, { "l1_div", 1 }, { "l1_mode", 2 }, { "f1_on", 1 }, { "f1_type", band12 }, { "f1_cut", 300 }, { "f1_res", 0.35f }, { "e1_release", 0.5f }, { "volume", -1 } })
            .link (lfo1, "f1_cut", 0.55f).link (lfo1, "b_coarse", 0.25f).link (lfo1, "x1_mix", 0.5f).draw (1, "0,0,-0.3;1,1,0")
            .fx (Fx::flanger, { { "Rate", 0.35f }, { "Feedback", 0.7f } }, 0.1f, 0, 0.0f, 0).fx (Fx::delay, { { "Left", n16 }, { "Feedback", 0.5f } }, 0.2f, 1, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.8f }, { "Decay", 4.0f } }, 0.3f, 0, 0.0f, 0),
        Sound ("FX", "Impact Yard").set ({ { "a_pos", 0 }, { "a_oct", -2 }, { "a_rand", 0 }, { "noise_on", 1 }, { "noise_type", 2 }, { "noise_level", 0 }, { "e1_decay", 2.2f }, { "e1_sustain", 0 }, { "e1_release", 2 }, { "e2_decay", 0.35f }, { "e3_decay", 0.18f }, { "voices", 4 }, { "volume", -17.5f } })
            .link (env2, "a_coarse", 0.4f).link (env1 + 2, "noise_level", 0.9f).link (m1, "x2_mix", 0.4f).macro (1, "Yard")
            .fx (Fx::distortion, { { "Drive", 14.0f }, { "High Cut", 6000.0f } }, 0.5f, 1, 0.0f, 0).fx (Fx::convolver, {  }, 0.3f, 0, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.9f }, { "Decay", 6.0f } }, 0.3f, 0, 0.0f, 0),

        Sound ("Texture", "Paper Weather").set ({ { "a_loop", 1 }, { "a_track", 0 }, { "a_grains", 48 }, { "a_size", 0.12f }, { "a_spray", 1.5f }, { "a_pitch_spray", 300 }, { "a_reverse", 0.4f }, { "a_pan_spray", 1 }, { "l1_sync", 0 }, { "l1_type", 2 }, { "l1_rate", 0.4f }, { "f1_on", 1 }, { "f1_type", band12 }, { "f1_cut", 2200 }, { "f1_mix", 0.7f }, { "f1_key", 1 }, { "e1_attack", 0.6f }, { "e1_release", 1.5f }, { "volume", 10.5f } })
            .sound (0, Kind::granular, "factory:Paper Storm").link (lfo1, "f1_cut", 0.25f, true).link (m1, "a_size", -0.5f).macro (1, "Crumble")
            .fx (Fx::convolver, {  }, 0.2f, 5, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.8f }, { "Decay", 4.0f } }, 0.25f, 3, 0.0f, 0),
        Sound ("Texture", "Rain On Iron").set ({ { "a_loop", 1 }, { "a_grains", 14 }, { "a_size", 0.18f }, { "a_spray", 1.8f }, { "a_window", 2 }, { "a_pan_spray", 1 }, { "b_on", 1 }, { "b_loop", 1 }, { "b_track", 0 }, { "b_level", 0.25f }, { "b_speed", 0.7f }, { "e1_attack", 0.2f }, { "e1_release", 2 }, { "volume", 2 } })
            .sound (0, Kind::granular, "factory:Tuned Rain").sound (1, Kind::sample, "factory:Paper Storm").link (m1, "a_grains", 0.4f).link (m2, "b_level", 0.5f).macro (1, "Downpour").macro (2, "Wind")
            .fx (Fx::delay, { { "Left", d8 }, { "Feedback", 0.5f }, { "Low Cut", 500.0f } }, 0.25f, 1, 0.0f, 0).fx (Fx::convolver, {  }, 0.25f, 0, 0.0f, 0),
        Sound ("Texture", "Rust Preacher").set ({ { "a_loop", 1 }, { "a_speed", 0.6f }, { "a_uni", 2 }, { "a_detune", 10 }, { "b_on", 1 }, { "b_loop", 1 }, { "b_oct", -1 }, { "b_speed", 0.6f }, { "b_level", 0.4f }, { "e1_attack", 0.02f }, { "e1_release", 0.5f }, { "volume", 5.5f } })
            .sound (0, Kind::spectral, "factory:Rust Talk", 48).sound (1, Kind::spectral, "factory:Rust Talk", 48).link (m1, "a_timbre", 0.4f, true).link (m2, "a_speed", -0.3f).macro (1, "Throat", 0.5f).macro (2, "Slur")
            .fx (Fx::distortion, { { "Drive", 6.0f } }, 0.25f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 3.0f }, { "Low Cut", 200.0f } }, 0.25f, 0, 0.0f, 0),
        Sound ("Texture", "Magnet Swarm").set ({ { "a_loop", 1 }, { "a_grains", 90 }, { "a_size", 0.06f }, { "a_spray", 0.8f }, { "a_pitch_spray", 25 }, { "a_window", 4 }, { "a_uni", 4 }, { "a_stack", 1 }, { "l1_div", 9 }, { "l1_mode", 1 }, { "f1_on", 1 }, { "f1_cut", 1800 }, { "f1_res", 0.3f }, { "e1_attack", 0.3f }, { "e1_release", 1.2f }, { "volume", 2.5f } })
            .sound (0, Kind::granular, "factory:Magnet Hum", 36).link (lfo1, "f1_cut", 0.2f).link (lfo1, "a_size", 0.15f).link (m1, "a_pitch_spray", 0.6f).macro (1, "Repel")
            .fx (Fx::phaser, {  }, 0.3f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 3.5f }, { "Low Cut", 180.0f } }, 0.25f, 0, 0.0f, 0),

        Sound ("Drums", "Yard Slices").set ({ { "a_slices", 5 }, { "velocity", 0.8f }, { "e1_release", 0.15f }, { "volume", 12 } })
            .sound (0, Kind::sample, "factory:Yard Kit").link (m1, "x1_mix", 0.6f).link (m2, "a_coarse", -0.25f).macro (1, "Dirt").macro (2, "Down")
            .fx (Fx::distortion, { { "Drive", 12.0f } }, 0.1f, 1, 0.0f, 0).fx (Fx::compressor, { { "Threshold", -18.0f }, { "Attack", 0.012f } }, 0.7f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 0.7f }, { "Low Cut", 300.0f } }, 0.1f, 2, 0.0f, 0),
        Sound ("Drums", "Log Toms").set ({ { "a_oct", -1 }, { "e2_decay", 0.08f }, { "noise_on", 1 }, { "noise_level", 0 }, { "e3_decay", 0.03f }, { "e1_release", 0.4f }, { "velocity", 0.8f }, { "volume", 9.5f } })
            .sound (0, Kind::sample, "factory:Hollow Log").link (env2, "a_coarse", 0.08f).link (env3, "noise_level", 0.4f).link (m1, "a_coarse", -0.15f).macro (1, "Bigger")
            .fx (Fx::compressor, { { "Threshold", -20.0f }, { "Attack", 0.01f } }, 0.7f, 0, 0.0f, 0).fx (Fx::convolver, { { "Length", 0.5f } }, 0.2f, 1, 0.0f, 0),
        Sound ("Drums", "Clock Repair").set ({ { "a_slices", 3 }, { "a_warp1", fold }, { "a_amt1", 0.1f }, { "e1_release", 0.2f }, { "velocity", 0.7f }, { "volume", 11 } })
            .sound (0, Kind::sample, "factory:Broken Clock").link (source::random, "a_pan", 0.5f, true).link (source::random, "a_coarse", 0.04f, true).link (m1, "a_amt1", 0.7f).macro (1, "Overwind")
            .fx (Fx::delay, { { "Left", d16 }, { "Feedback", 0.4f }, { "Low Cut", 500.0f } }, 0.2f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 0.9f } }, 0.12f, 1, 0.0f, 0),

        Sound ("Arp", "Sparks Flying").set ({ { "play_mode", 1 }, { "a_table", table::brightRib }, { "a_pos", 0.35f }, { "a_uni", 2 }, { "a_detune", 8 }, { "b_on", 1 }, { "b_pos", 0.4f }, { "b_level", 0.45f }, { "e1_decay", 0.35f }, { "e1_sustain", 0.1f }, { "e1_release", 0.25f }, { "e2_decay", 0.12f }, { "f1_on", 1 }, { "f1_cut", 700 }, { "f1_res", 0.18f }, { "f1_key", 0.5f }, { "volume", 5 } })
            .arp (1, "shape=2;rate=12;oct=2;gate=0.7;steps=x|0,0,0.5|0,0,0.7|0,12,0.9|0,0,0.5|0,0,0.8|-x|0,0,0.6").arp (2, "shape=4;rate=12;oct=3;gate=0.5;steps=x|0,0,0.6|0,0,0.8,0.5,1,2|0,0,0.5|0,0,0.9").arp (3, "shape=7;rate=12;oct=2;gate=0.6;chance=0.8;steps=x|0,0,0.5|0,12,0.7|0,0,0.6|0,0,1,0.4,1,3|0,0,0.5").arp (4, "shape=0;rate=10;oct=2;gate=0.9;steps=x|0,0,0.6|0,7,0.7")
            .link (env2, "f1_cut", 0.45f).link (velocity, "f1_cut", 0.15f).link (m1, "e1_decay", 0.3f).link (m2, "x1_mix", 0.35f).macro (1, "Afterglow").macro (2, "Echo")
            .fx (Fx::delay, { { "Left", d8 }, { "Feedback", 0.4f }, { "Low Cut", 300.0f } }, 0.2f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.8f }, { "Low Cut", 250.0f } }, 0.18f, 1, 0.0f, 0),
        Sound ("Arp", "Rolling Mill").set ({ { "play_mode", 1 }, { "a_pos", 0.667f }, { "a_oct", -2 }, { "a_rand", 0 }, { "b_on", 1 }, { "b_table", table::engineRoom }, { "b_pos", 0.25f }, { "b_oct", -1 }, { "b_level", 0.35f }, { "sub_on", 1 }, { "sub_oct", -2 }, { "sub_route", 3 }, { "sub_level", 0.4f }, { "mode", 1 }, { "e1_decay", 0.3f }, { "e1_sustain", 0.5f }, { "e1_release", 0.06f }, { "e2_decay", 0.1f }, { "f1_on", 1 }, { "f1_type", ladder }, { "f1_cut", 220 }, { "f1_res", 0.3f }, { "f1_drive", 0.35f }, { "volume", 9 } })
            .arp (1, "rate=12;gate=0.6;steps=1|1,0,0.5|1,12,0.8|1,0,0.5|1,0,1|-x|1,12,0.7,0.5,1,2|1,0,0.6|1,0,0.9|1,0,0.5|1,10,0.7|1,12,0.9|-x|1,0,0.8|1,7,0.6|1,0,0.5").arp (2, "rate=12;gate=0.5;steps=1|-x|1,0,0.6|1,12|-x|1,0,0.7|1,0,0.5|1,12,0.9,0.5,1,3").arp (3, "rate=13;gate=0.55;steps=1|1,0,0.5|1,12,0.7|1,0,0.9|1,12,0.6|1,0,0.5").arp (4, "rate=9;gate=0.8;steps=1|2,0,0.8|1,12,0.7|3,0,0.9")
            .link (env2, "f1_cut", 0.4f, false, velocity).link (m1, "f1_cut", 0.35f).link (m2, "e1_decay", 0.3f).macro (1, "Open").macro (2, "Looser")
            .fx (Fx::distortion, { { "Drive", 9.0f }, { "Clean Low", 130.0f } }, 0.35f, 0, 0.0f, 0).fx (Fx::utility, { { "Mono Below", 140.0f } }, -1.0f, -1, 0.0f, 0),
        Sound ("Arp", "Crossed Threads").set ({ { "play_mode", 1 }, { "a_table", table::wireComb }, { "a_pos", 0.3f }, { "b_on", 1 }, { "b_table", table::struckBell }, { "b_pos", 0.3f }, { "b_oct", 1 }, { "b_level", 0.35f }, { "b_vel_low", 90 }, { "e1_decay", 0.5f }, { "e1_sustain", 0 }, { "e1_release", 0.4f }, { "f1_on", 1 }, { "f1_cut", 2600 }, { "l1_div", 2 }, { "l1_mode", 1 }, { "volume", 8.5f } })
            .arp (1, "shape=4;rate=13;oct=2;gate=1.1;steps=x|0,0,0.5|0,0,0.6|0,0,0.9|0,0,0.5|0,12,0.6|0,0,1|0,0,0.5|0,-12,0.7").arp (2, "shape=5;rate=13;oct=2;gate=1.1;steps=x|0,0,0.5|-x|0,0,0.8|0,0,0.6|0,0,0.5").arp (3, "shape=3;rate=10;oct=3;gate=1.4;steps=x|0,0,0.6|0,0,0.8|0,0,0.5|0,0,0.7")
            .link (lfo1, "a_pos", 0.4f).link (source::alternate, "a_pan", 0.35f, true).link (m1, "f1_cut", -0.4f).macro (1, "Muffle")
            .fx (Fx::chorus, {  }, 0.25f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 3.0f }, { "Low Cut", 220.0f } }, 0.25f, 3, 0.0f, 0),
        Sound ("Arp", "Loose Rivets").set ({ { "play_mode", 1 }, { "e1_release", 0.3f }, { "velocity", 0.7f }, { "b_on", 1 }, { "b_pos", 0 }, { "b_oct", -1 }, { "b_level", 0.35f }, { "e1_decay", 0.6f }, { "e1_sustain", 0.2f }, { "key_scale", 11 }, { "volume", 3.5f } })
            .sound (0, Kind::sample, "factory:Struck Tin")
            .arp (1, "shape=7;rate=12;oct=2;gate=0.8;chance=0.7;swing=0.25;steps=x|0,0,0.5|0,0,0.7,0.5,1,2|0,12,0.6|0,0,0.9|0,0,0.4,1,0.5|0,0,0.8|0,0,0.5,0.4,0.6,4").arp (2, "shape=7;rate=10;oct=3;gate=1;chance=0.6;steps=x|0,0,0.6|0,12,0.5").arp (3, "shape=6;rate=12;gate=0.6;swing=0.35;steps=x|0,0,0.4|-x|0,0,0.8|0,0,0.5,0.5,0.7,3|-x|0,0,0.9")
            .link (source::random, "a_pan", 0.4f, true).link (m1, "a_coarse", 0.12f).link (m2, "x1_mix", 0.4f).macro (1, "Tighten").macro (2, "Rattle")
            .fx (Fx::delay, { { "Left", d16 }, { "Feedback", 0.45f }, { "Low Cut", 400.0f } }, 0.2f, 1, 0.0f, 0).fx (Fx::convolver, { { "Length", 0.6f } }, 0.2f, 3, 0.0f, 0),
        Sound ("Arp", "Night Shift").set ({ { "play_mode", 1 }, { "a_pos", 0.667f }, { "a_uni", 5 }, { "a_detune", 18 }, { "b_on", 1 }, { "b_table", table::slowRasp }, { "b_pos", 0.6f }, { "b_oct", -1 }, { "b_uni", 3 }, { "b_detune", 14 }, { "b_level", 0.5f }, { "e1_attack", 0.004f }, { "e1_decay", 0.5f }, { "e1_sustain", 0.6f }, { "e1_release", 0.18f }, { "e2_decay", 0.3f }, { "f1_on", 1 }, { "f1_cut", 600 }, { "f1_res", 0.12f }, { "volume", 2 } })
            .arp (1, "shape=8;rate=12;gate=0.8;steps=x|-x|-x|0,0,0.8|-x|-x|0,0,0.9,1.6|-x|-x|0,0,0.6|-x|0,0,0.9|-x|-x|0,0,0.7,0.6|-x").arp (2, "shape=8;rate=12;gate=0.6;swing=0.2;steps=x|-x|0,0,0.6|-x|-x|0,0,0.9|-x|0,0,0.5").arp (3, "shape=8;rate=9;gate=0.5;oct=2;steps=x|0,0,0.7|-x|0,0,0.9|0,0,0.6|-x|0,0,0.8,1.8|-x").arp (4, "shape=8;rate=13;gate=0.7;steps=x|0,0,0.4|0,0,0.6|-x|0,0,0.9|0,0,0.5")
            .link (env2, "f1_cut", 0.35f, false, velocity).link (m1, "f1_cut", 0.35f).link (m2, "e1_release", 0.4f).macro (1, "Lights").macro (2, "Tail")
            .fx (Fx::chorus, { { "Low Cut", 200.0f } }, 0.3f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.6f }, { "Low Cut", 220.0f } }, 0.18f, 1, 0.0f, 0),
        Sound ("Arp", "Slow Escalator").set ({ { "play_mode", 1 }, { "a_table", table::hollowReed }, { "a_pos", 0.3f }, { "a_uni", 2 }, { "a_detune", 9 }, { "b_on", 1 }, { "b_table", table::stoppedPipe }, { "b_pos", 0.35f }, { "b_level", 0.4f }, { "e1_attack", 0.03f }, { "e1_decay", 0.8f }, { "e1_sustain", 0.5f }, { "e1_release", 0.9f }, { "f1_on", 1 }, { "f1_cut", 1800 }, { "l1_div", 1 }, { "l1_mode", 1 }, { "volume", -3 } })
            .arp (1, "shape=0;rate=9;oct=3;gate=1.6;steps=x|0,0,0.7|0,0,0.8|0,0,0.6|0,0,0.9").arp (2, "shape=2;rate=8;oct=3;gate=1.4;steps=x|0,0,0.7|0,12,0.6").arp (3, "shape=1;rate=9;oct=3;gate=1.6;steps=x|0,0,0.6|0,0,0.8,1.5,0.6")
            .link (lfo1, "f1_cut", 0.2f, true).link (m1, "a_pos", 0.5f).link (m2, "x2_mix", 0.4f).macro (1, "Breath").macro (2, "Distance")
            .fx (Fx::delay, { { "Left", n4 }, { "Feedback", 0.4f }, { "Low Cut", 300.0f } }, 0.2f, 1, 0.0f, 0).fx (Fx::reverb, { { "Size", 0.8f }, { "Decay", 4.5f }, { "Low Cut", 200.0f } }, 0.28f, 3, 0.0f, 0),

        Sound ("Sequence", "Foundry Line").set ({ { "play_mode", 2 }, { "a_pos", 0.667f }, { "a_oct", 0 }, { "a_rand", 0 }, { "b_on", 1 }, { "b_pos", 0.95f }, { "b_fine", 8 }, { "b_level", 0.5f }, { "sub_on", 1 }, { "sub_oct", -1 }, { "sub_route", 3 }, { "sub_level", 0.35f }, { "mode", 1 }, { "glide", 0.04f }, { "e1_decay", 0.4f }, { "e1_sustain", 0.6f }, { "e1_release", 0.07f }, { "e2_decay", 0.16f }, { "f1_on", 1 }, { "f1_type", ladder }, { "f1_cut", 240 }, { "f1_res", 0.35f }, { "f1_drive", 0.4f }, { "volume", 5.5f } })
            .clip (1, "len=8;loop=1;launch=2;notes=0,0.7,36,0.95|0.75,0.2,36,0.5|1.25,0.4,43,0.8|1.75,0.2,41,0.6|2.25,0.6,37,0.9|3,0.2,36,0.5|3.5,0.4,48,0.8|4,0.7,36,0.95|5,0.2,36,0.5|5.25,0.45,39,0.8|6,0.2,41,0.7|6.5,0.7,34,0.9|7.5,0.4,35,0.8;m1=0,0.1|3.5,0.55|4,0.15|7,0.8|8,0.3")
            .clip (2, "len=4;loop=1;launch=2;notes=0,0.4,36,0.95|0.5,0.2,36,0.5|1.5,0.4,46,0.8|2,0.2,36,0.6|2.75,0.7,42,0.9|3.5,0.4,41,0.7;m1=0,0.3|2.75,0.7|4,0.3")
            .link (env2, "f1_cut", 0.3f, false, velocity).link (m1, "f1_cut", 0.45f).link (m2, "x1_mix", 0.5f).macro (1, "Furnace Door").macro (2, "Soot")
            .fx (Fx::distortion, { { "Drive", 14.0f }, { "Clean Low", 120.0f } }, 0.3f, 1, 0.0f, 0).fx (Fx::compressor, { { "Threshold", -20.0f }, { "Ratio", 3.0f } }, -1.0f, -1, 0.0f, 0).fx (Fx::utility, { { "Mono Below", 140.0f } }, -1.0f, -1, 0.0f, 0),
        Sound ("Sequence", "Two Benches").set ({ { "play_mode", 2 }, { "a_pos", 0.3f }, { "a_oct", 0 }, { "a_rand", 0 }, { "a_key_high", 59 }, { "a_level", 0.9f }, { "b_on", 1 }, { "b_key_low", 60 }, { "b_table", table::openMouth }, { "b_pos", 0.35f }, { "b_uni", 2 }, { "b_detune", 10 }, { "b_level", 0.45f }, { "b_route", 1 }, { "e1_decay", 0.5f }, { "e1_sustain", 0.5f }, { "e1_release", 0.2f }, { "f1_on", 1 }, { "f1_cut", 700 }, { "f2_on", 1 }, { "f2_cut", 3200 }, { "l1_div", 3 }, { "l1_mode", 1 }, { "volume", -1.5f } })
            .clip (1, "len=8;loop=1;launch=2;notes=0,1.8,38,0.9|0.5,0.4,69,0.7|1,0.4,72,0.6|1.75,0.7,76,0.9|2,0.9,38,0.6|3,0.4,74,0.6|3,0.9,45,0.7|3.5,0.4,69,0.7|4,1.8,40,0.9|4.5,0.4,71,0.7|5,0.4,74,0.6|5.75,1.1,78,0.9|6,0.9,40,0.6|7,0.9,33,0.8|7.25,0.6,76,0.6").clip (2, "len=8;loop=1;launch=2;notes=0,0.9,64,0.8|0,1.8,38,0.9|1.5,0.4,69,0.6|2,0.9,38,0.6|2,1.2,71,0.8|3,0.9,45,0.7|3.5,0.4,67,0.5|4,0.9,66,0.8|4,1.8,40,0.9|5.5,0.4,71,0.6|6,0.9,40,0.6|6,1.6,76,0.9|7,0.9,33,0.8")
            .link (lfo1, "b_pos", 0.3f).link (m1, "f2_cut", -0.35f).link (m2, "f1_cut", 0.4f).macro (1, "Far Bench").macro (2, "Near Bench")
            .fx (Fx::delay, { { "Left", d8 }, { "Feedback", 0.3f }, { "Low Cut", 500.0f } }, 0.15f, 1, 0.0f, 0).fx (Fx::reverb, { { "Decay", 1.4f }, { "Low Cut", 300.0f } }, 0.15f, 1, 0.0f, 0),
        Sound ("Sequence", "Paper Lantern").set ({ { "play_mode", 2 }, { "a_track", 1 }, { "b_on", 1 }, { "b_pos", 0.1f }, { "b_level", 0.4f }, { "e1_decay", 0.9f }, { "e1_sustain", 0.15f }, { "e1_release", 0.9f }, { "velocity", 0.6f }, { "volume", -1.5f } })
            .sound (0, Kind::multisample, "factory:Hammered Rods")
            .clip (1, "len=16;loop=1;launch=2;notes=0,2.8,53,0.7|0.5,0.5,60,0.6|1,0.5,65,0.7|2,1,67,0.8|3.5,0.5,64,0.5|4,2.8,50,0.7|4.5,0.5,59,0.6|5.25,0.6,66,0.7|6,1.2,69,0.8|7.5,0.5,64,0.5|8,2.8,55,0.7|8.5,0.5,62,0.6|9,0.5,66,0.7|10,1.5,71,0.85|12,3.6,48,0.7|12.5,0.5,62,0.6|13.25,0.6,64,0.6|14,1.8,67,0.7;m1=0,0.1|8,0.7|16,0.1").clip (2, "len=8;loop=1;launch=2;notes=0,1.8,53,0.7|1,0.5,69,0.6|1.75,0.5,67,0.7|3,0.8,60,0.6|4,1.8,50,0.7|5,0.5,66,0.7|5.75,0.5,64,0.6|7,0.8,59,0.6;m1=0,0.5|4,0.2|8,0.5")
            .link (m1, "b_level", 0.4f).link (m1, "x2_mix", 0.25f).link (source::random, "a_pan", 0.25f, true).macro (1, "Lantern")
            .fx (Fx::delay, { { "Left", d8 }, { "Feedback", 0.35f }, { "Low Cut", 400.0f } }, 0.16f, 2, 0.0f, 0).fx (Fx::reverb, { { "Decay", 3.2f }, { "Low Cut", 200.0f } }, 0.22f, 0, 0.0f, 0),
        Sound ("Sequence", "Punch Card").set ({ { "play_mode", 2 }, { "a_slices", 5 }, { "velocity", 0.8f }, { "e1_release", 0.12f }, { "volume", 11.5f } })
            .sound (0, Kind::sample, "factory:Yard Kit")
            .clip (1, "len=8;loop=1;launch=2;notes=0,0.2,48,1|0,0.2,49,0.5|0.5,0.2,49,0.85|0.75,0.2,49,0.3|1,0.2,49,0.5|1,0.2,50,0.85|1.5,0.2,49,0.85|1.5,0.2,52,0.85|1.75,0.2,49,0.3|2,0.2,49,0.5|2.5,0.2,48,0.85|2.5,0.2,49,0.85|2.75,0.2,49,0.3|3,0.2,49,0.5|3,0.2,50,0.85|3.5,0.2,49,0.85|3.5,0.2,55,0.85|3.75,0.2,49,0.85|3.75,0.2,50,0.5|4,0.2,48,1|4,0.2,49,0.5|4.5,0.2,49,0.85|4.75,0.2,49,0.3|5,0.2,49,0.5|5,0.2,50,0.85|5.5,0.2,48,0.85|5.5,0.2,49,0.85|5.5,0.2,52,0.85|5.75,0.2,49,0.3|6,0.2,49,0.5|6.5,0.2,48,0.85|6.5,0.2,49,0.85|6.75,0.2,49,0.3|6.75,0.2,52,0.85|7,0.2,49,0.5|7,0.2,50,0.85|7.5,0.2,49,0.85|7.5,0.2,50,0.5").clip (2, "len=4;loop=1;launch=2;notes=0,0.2,48,1|0,0.2,51,0.85|0.25,0.2,51,0.3|0.5,0.2,51,0.85|0.75,0.2,48,0.85|0.75,0.2,51,0.3|1,0.2,51,0.85|1,0.2,54,0.85|1.25,0.2,51,0.3|1.5,0.2,48,0.85|1.5,0.2,51,0.85|1.75,0.2,51,0.3|1.75,0.2,52,0.85|2,0.2,51,0.85|2.25,0.2,51,0.3|2.5,0.2,48,0.85|2.5,0.2,51,0.85|2.5,0.2,52,0.85|2.75,0.2,51,0.3|3,0.2,51,0.85|3,0.2,54,0.85|3.25,0.2,51,0.85|3.5,0.2,48,0.85|3.5,0.2,51,0.85|3.75,0.2,51,0.3").clip (3, "len=4;loop=1;launch=2;notes=0,0.2,48,1|0,0.2,49,0.85|0.3333,0.2,49,0.5|0.6667,0.2,49,0.85|1,0.2,49,0.5|1,0.2,50,0.85|1.3333,0.2,49,0.85|1.6667,0.2,49,0.5|2,0.2,48,0.85|2,0.2,49,0.85|2.3333,0.2,49,0.5|2.6667,0.2,48,1|2.6667,0.2,49,0.85|3,0.2,49,0.5|3,0.2,50,0.85|3.3333,0.2,49,0.85|3.6667,0.2,49,0.5|3.6667,0.2,55,0.85")
            .link (m1, "x1_mix", 0.6f).link (m2, "a_coarse", -0.2f).link (m3, "x3_mix", 0.4f).macro (1, "Dirt").macro (2, "Down").macro (3, "Hall")
            .fx (Fx::distortion, { { "Drive", 12.0f } }, 0.1f, 1, 0.0f, 0).fx (Fx::compressor, { { "Threshold", -18.0f }, { "Attack", 0.012f } }, 0.7f, 0, 0.0f, 0).fx (Fx::reverb, { { "Decay", 0.8f }, { "Low Cut", 300.0f } }, 0.1f, 2, 0.0f, 0),
    };
    return all;
}
}
