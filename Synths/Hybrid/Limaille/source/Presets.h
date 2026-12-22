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
    /** Nomme une macro. Les quatre premières suffisent aux sons d'usine. */
    Sound& macro (int number, const char* title, float value = 0)
    {
        static constexpr const char* names[] { "macroName1", "macroName2", "macroName3", "macroName4" }; static constexpr const char* ids[] { "macro1", "macro2", "macro3", "macro4" };
        made.texts.emplace_back (names[number - 1], title); if (value > 0) made.values.emplace_back (ids[number - 1], value); return *this;
    }
    operator shared::Preset() const { return made; }

private:
    shared::Preset made; int next = 0;
};

inline const shared::PresetList& factoryPresets()
{
    using namespace source;
    constexpr int env2 = env1 + 1, env3 = env1 + 2, lfo2 = lfo1 + 1, m1 = macro1, m2 = macro1 + 1, m3 = macro1 + 2;
    constexpr float low24 = 1, ladder = 2, high12 = 3, band12 = 5, comb = 9, vowel = 10;
    constexpr float sync = 1, bendIn = 3, squeeze = 5, fold = 9, fm = 10, pd = 11, ring = 13;
    static const shared::PresetList all
    {
        Sound ("Start", "Clean Slate"),
        Sound ("Start", "Four Macros").set ({ { "a_pos", 0.62f }, { "a_uni", 5 }, { "a_detune", 14 }, { "f1_on", 1 }, { "f1_cut", 900 }, { "f1_res", 0.15f }, { "e1_release", 0.25f } })
            .link (m1, "f1_cut", 0.4f).link (m2, "a_detune", 0.35f).link (m3, "a_pos", 0.3f).link (macro1 + 3, "f1_drive", 0.8f)
            .macro (1, "Open", 0.3f).macro (2, "Spread").macro (3, "Shape").macro (4, "Dirt"),

        Sound ("Bass", "Forge Sub").set ({ { "a_pos", 0.12f }, { "a_oct", -2 }, { "a_rand", 0 }, { "a_level", 0.75f }, { "a_warp1", fold }, { "a_amt1", 0.12f }, { "mode", 2 }, { "glide", 0.06f }, { "f1_on", 1 }, { "f1_type", ladder }, { "f1_cut", 420 }, { "f1_drive", 0.3f }, { "volume", -1 } })
            .link (m1, "a_amt1", 0.5f).link (m1, "f1_cut", 0.3f).macro (1, "Heat"),
        Sound ("Bass", "Twin Rails").set ({ { "a_pos", 0.667f }, { "a_oct", -2 }, { "a_uni", 3 }, { "a_detune", 22 }, { "a_width", 0.4f }, { "b_on", 1 }, { "b_pos", 0.667f }, { "b_oct", -2 }, { "b_fine", 11 }, { "b_level", 0.65f }, { "sub_on", 1 }, { "sub_oct", -2 }, { "sub_route", 3 }, { "sub_level", 0.55f }, { "mode", 1 }, { "f1_on", 1 }, { "f1_cut", 380 }, { "f1_res", 0.22f }, { "f1_drive", 0.45f }, { "l1_div", 3 }, { "volume", -4 } })
            .link (lfo1, "f1_cut", 0.16f).link (m1, "f1_cut", 0.4f).macro (1, "Open"),
        Sound ("Bass", "Struck Anvil").set ({ { "a_pos", 0 }, { "a_oct", -1 }, { "a_rand", 0 }, { "a_warp1", fm }, { "a_amt1", 0.1f }, { "b_on", 1 }, { "b_level", 0 }, { "b_rand", 0 }, { "b_oct", 0 }, { "e1_sustain", 0.55f }, { "e1_decay", 0.5f }, { "e2_decay", 0.22f }, { "e2_dcurve", 0.7f }, { "mode", 1 }, { "volume", 0 } })
            .link (env2, "a_amt1", 0.42f, false, velocity).link (m1, "a_amt1", 0.3f).macro (1, "Bite"),
        Sound ("Bass", "Grinding Wheel").set ({ { "a_table", table::engineRoom }, { "a_oct", -2 }, { "a_pos", 0.35f }, { "a_warp1", bendIn }, { "a_amt1", 0.2f }, { "sub_on", 1 }, { "sub_oct", -2 }, { "sub_route", 3 }, { "sub_level", 0.6f }, { "mode", 1 }, { "f1_on", 1 }, { "f1_type", vowel }, { "f1_cut", 900 }, { "f1_res", 0.45f }, { "f1_mix", 0.75f }, { "f1_drive", 0.5f }, { "l1_div", 9 }, { "volume", 2 } })
            .link (lfo1, "f1_shape", 0.8f).link (lfo1, "a_pos", 0.45f).link (m1, "a_amt1", 0.7f).draw (1, "0,0,0.3;0.4,1,-0.3;0.7,0.45,0.2;1,0,0").macro (1, "Teeth"),
        Sound ("Bass", "Pump Room").set ({ { "a_table", table::slowRasp }, { "a_pos", 0.8f }, { "a_oct", -2 }, { "a_uni", 5 }, { "a_detune", 16 }, { "a_width", 0.5f }, { "sub_on", 1 }, { "sub_oct", -2 }, { "sub_route", 3 }, { "mode", 1 }, { "f1_on", 1 }, { "f1_type", ladder }, { "f1_cut", 140 }, { "f1_res", 0.35f }, { "f1_drive", 0.4f }, { "l1_div", 10 }, { "l2_div", 6 }, { "volume", 1 } })
            .link (lfo1, "f1_cut", 0.55f).link (m1, "l1_smooth", 0.6f).draw (1, "0,1,0.45;1,0,0").macro (1, "Rounder"),

        Sound ("Lead", "Hundred Sparks").set ({ { "a_pos", 0.667f }, { "a_uni", 9 }, { "a_detune", 30 }, { "a_blend", 0.8f }, { "a_spread", 1 }, { "b_on", 1 }, { "b_pos", 0.667f }, { "b_oct", 1 }, { "b_uni", 7 }, { "b_detune", 24 }, { "b_level", 0.5f }, { "noise_on", 1 }, { "noise_level", 0.16f }, { "noise_colour", 0.6f }, { "f1_on", 1 }, { "f1_type", high12 }, { "f1_cut", 160 }, { "f1_res", 0 }, { "e1_release", 0.22f }, { "volume", -4 } })
            .link (m1, "a_detune", 0.3f).link (m1, "b_detune", 0.3f).link (m2, "f1_cut", 0.45f).macro (1, "Wider").macro (2, "Thinner"),
        Sound ("Lead", "Slipping Belt").set ({ { "a_pos", 0.667f }, { "a_warp1", sync }, { "a_amt1", 0.25f }, { "a_uni", 3 }, { "a_detune", 9 }, { "mode", 2 }, { "glide", 0.09f }, { "e2_decay", 0.9f }, { "f1_on", 1 }, { "f1_cut", 6500 }, { "l1_sync", 0 }, { "l1_rate", 5.4f }, { "l1_delay", 0.3f }, { "l1_rise", 0.5f }, { "volume", -1 } })
            .link (env2, "a_amt1", 0.4f).link (lfo1, "a_fine", 0.09f, true).link (m1, "a_amt1", 0.5f).macro (1, "Tear"),
        Sound ("Lead", "Copper Whistle").set ({ { "a_table", table::hollowReed }, { "a_pos", 0.15f }, { "a_oct", 1 }, { "noise_on", 1 }, { "noise_level", 0.22f }, { "noise_type", 1 }, { "noise_route", 1 }, { "f2_on", 1 }, { "f2_type", band12 }, { "f2_cut", 2200 }, { "f2_key", 1 }, { "f2_res", 0.6f }, { "mode", 2 }, { "glide", 0.07f }, { "e1_attack", 0.03f }, { "e1_release", 0.15f }, { "l1_sync", 0 }, { "l1_rate", 5 }, { "l1_delay", 0.35f }, { "l1_rise", 0.6f }, { "volume", 1 } })
            .link (lfo1, "a_fine", 0.11f, true).link (wheel, "a_pos", 0.5f).link (m1, "noise_level", 0.4f).macro (1, "Breath"),
        Sound ("Lead", "Factory Siren").set ({ { "a_table", table::thinBlade }, { "a_pos", 0.3f }, { "a_uni", 7 }, { "a_detune", 34 }, { "b_on", 1 }, { "b_pos", 0.667f }, { "b_oct", -1 }, { "b_uni", 5 }, { "b_detune", 28 }, { "c_on", 1 }, { "c_table", table::thinBlade }, { "c_pos", 0.1f }, { "c_oct", -2 }, { "c_level", 0.45f }, { "l1_div", 4 }, { "e2_decay", 0.12f }, { "mode", 2 }, { "glide", 0.1f }, { "volume", -5 } })
            .link (lfo1, "a_pos", 0.4f).link (env2, "a_coarse", 0.07f).link (env2, "b_coarse", 0.07f).link (m1, "a_detune", 0.4f).macro (1, "Swarm"),

        Sound ("Pluck", "Iron Drops").set ({ { "a_pos", 0.55f }, { "a_uni", 3 }, { "a_detune", 10 }, { "b_on", 1 }, { "b_table", table::struckBell }, { "b_pos", 0.2f }, { "b_oct", 1 }, { "b_level", 0.4f }, { "e1_decay", 0.45f }, { "e1_sustain", 0 }, { "e1_release", 0.3f }, { "e2_decay", 0.2f }, { "f1_on", 1 }, { "f1_cut", 350 }, { "f1_res", 0.2f }, { "f1_key", 0.5f }, { "volume", -1 } })
            .link (env2, "f1_cut", 0.5f).link (velocity, "f1_cut", 0.15f).link (m1, "e1_decay", 0.3f).link (m1, "e2_decay", 0.25f).macro (1, "Longer"),
        Sound ("Pluck", "Tight Wire").set ({ { "a_on", 0 }, { "noise_on", 1 }, { "noise_level", 0 }, { "noise_type", 1 }, { "f1_on", 1 }, { "f1_type", comb }, { "f1_cut", 261.6f }, { "f1_key", 1 }, { "f1_res", 0.985f }, { "f1_shape", 0.45f }, { "e1_decay", 1.6f }, { "e1_sustain", 0 }, { "e1_release", 0.5f }, { "e2_decay", 0.025f }, { "volume", 5 } })
            .link (env2, "noise_level", 1).link (m1, "f1_shape", 0.45f).macro (1, "Felt"),
        Sound ("Pluck", "Rail Yard Stab").set ({ { "a_pos", 0.667f }, { "a_uni", 7 }, { "a_detune", 26 }, { "a_stack", 2 }, { "b_on", 1 }, { "b_pos", 0.9f }, { "b_uni", 5 }, { "b_detune", 20 }, { "b_level", 0.5f }, { "e1_decay", 0.32f }, { "e1_sustain", 0 }, { "e1_release", 0.18f }, { "e2_decay", 0.24f }, { "f1_on", 1 }, { "f1_type", ladder }, { "f1_cut", 500 }, { "f1_drive", 0.25f }, { "volume", 2 } })
            .link (env2, "f1_cut", 0.5f).link (m1, "f1_cut", 0.3f).macro (1, "Open"),

        Sound ("Keys", "Tin Tines").set ({ { "a_pos", 0 }, { "a_rand", 0 }, { "a_warp1", pd }, { "a_from", 1 }, { "b_on", 1 }, { "b_level", 0 }, { "b_rand", 0 }, { "b_oct", 2 }, { "c_on", 1 }, { "c_pos", 0 }, { "c_fine", 5 }, { "c_rand", 0 }, { "c_level", 0.45f }, { "e1_decay", 2.6f }, { "e1_sustain", 0 }, { "e1_release", 0.35f }, { "e2_decay", 0.7f }, { "velocity", 0.8f }, { "volume", -3 } })
            .link (env2, "a_amt1", 0.42f, false, velocity).link (m1, "a_amt1", 0.35f).macro (1, "Bell"),
        Sound ("Keys", "Workshop Organ").set ({ { "a_table", table::stoppedPipe }, { "a_pos", 0.45f }, { "a_rand", 1 }, { "b_on", 1 }, { "b_table", table::stoppedPipe }, { "b_pos", 0.2f }, { "b_fine", 6 }, { "b_level", 0.5f }, { "noise_on", 1 }, { "noise_level", 0 }, { "e2_decay", 0.03f }, { "e1_release", 0.05f }, { "velocity", 0.1f }, { "l1_sync", 0 }, { "l1_rate", 6.2f }, { "volume", -2 } })
            .link (m1, "a_pos", 0.5f).link (env2, "noise_level", 0.35f).link (lfo1, "a_fine", 0.08f, true, wheel).macro (1, "Pipes"),
        Sound ("Keys", "Warm Filament").set ({ { "a_table", table::hollowReed }, { "a_pos", 0.4f }, { "a_uni", 3 }, { "a_detune", 8 }, { "sub_on", 1 }, { "sub_level", 0.45f }, { "e1_decay", 1.8f }, { "e1_sustain", 0.35f }, { "e1_release", 0.3f }, { "e2_decay", 0.9f }, { "f1_on", 1 }, { "f1_cut", 700 }, { "f1_key", 0.6f }, { "f1_drive", 0.35f }, { "volume", -1 } })
            .link (env2, "f1_cut", 0.22f).link (velocity, "f1_cut", 0.18f).link (m1, "f1_drive", 0.6f).macro (1, "Glow"),

        Sound ("Pad", "Magnetic North").set ({ { "a_table", table::dustCloud }, { "a_pos", 0.2f }, { "a_uni", 7 }, { "a_detune", 16 }, { "a_pos_spread", 0.35f }, { "b_on", 1 }, { "b_pos", 0.6f }, { "b_oct", -1 }, { "b_uni", 5 }, { "b_detune", 14 }, { "b_level", 0.55f }, { "e1_attack", 0.9f }, { "e1_release", 1.8f }, { "f1_on", 1 }, { "f1_cut", 1400 }, { "f1_split", 5 }, { "l1_type", 1 }, { "l1_sync", 0 }, { "l1_rate", 0.11f }, { "drift", 0.4f }, { "volume", 0 } })
            .link (lfo1, "a_pos", 0.5f).link (lfoY1, "f1_cut", 0.18f, true).link (m1, "f1_cut", 0.35f).macro (1, "Brighter"),
        Sound ("Pad", "Slow Rust").set ({ { "a_table", table::slowRasp }, { "a_pos", 0.45f }, { "a_uni", 5 }, { "a_detune", 20 }, { "b_on", 1 }, { "b_table", table::gravel }, { "b_pos", 0.1f }, { "b_uni", 4 }, { "b_level", 0.35f }, { "noise_on", 1 }, { "noise_type", 2 }, { "noise_level", 0.25f }, { "e1_attack", 1.4f }, { "e1_release", 2.4f }, { "l1_type", 2 }, { "l1_sync", 0 }, { "l1_rate", 0.3f }, { "f1_on", 1 }, { "f1_cut", 900 }, { "drift", 0.7f }, { "volume", 2 } })
            .link (lfo1, "a_pos", 0.3f, true).link (lfoY1, "b_pos", 0.7f).link (m1, "b_level", 0.5f).macro (1, "Corrode"),
        Sound ("Pad", "Choir of Steel").set ({ { "a_table", table::openMouth }, { "a_pos", 0.3f }, { "a_uni", 6 }, { "a_detune", 17 }, { "a_stack", 1 }, { "b_on", 1 }, { "b_table", table::openMouth }, { "b_pos", 0.5f }, { "b_oct", -1 }, { "b_uni", 4 }, { "b_level", 0.6f }, { "e1_attack", 0.5f }, { "e1_release", 1.2f }, { "l1_div", 1 }, { "volume", -2 } })
            .link (lfo1, "a_pos", 0.35f).link (m1, "b_pos", 0.45f, true).macro (1, "Vowel", 0.5f),

        Sound ("Rhythm", "Sixteen Hammers").set ({ { "a_pos", 0.667f }, { "a_uni", 7 }, { "a_detune", 22 }, { "f1_on", 1 }, { "f1_cut", 2200 }, { "l1_div", 3 }, { "l1_mode", 1 }, { "e1_release", 0.12f }, { "volume", 0 } })
            .link (lfo1, "a_level", -0.7f).link (m1, "f1_cut", 0.3f)
            .draw (1, "0,0,0;0.12,0,0;0.125,1,0;0.18,1,0;0.185,0,0;0.31,0,0;0.315,1,0;0.37,1,0;0.375,0,0;0.62,0,0;0.625,1,0;0.68,1,0;0.685,0,0;0.87,0,0;0.875,1,0;1,1,0").macro (1, "Open"),
        Sound ("Rhythm", "Random Welder").set ({ { "a_table", table::brightRib }, { "a_pos", 0.3f }, { "a_uni", 2 }, { "l1_type", 4 }, { "l1_div", 12 }, { "l2_div", 12 }, { "f1_on", 1 }, { "f1_type", band12 }, { "f1_cut", 1200 }, { "f1_res", 0.3f }, { "f1_mix", 0.7f }, { "e1_release", 0.1f }, { "volume", 3 } })
            .link (lfo1, "a_pos", 0.7f, true).link (lfoY1, "f1_cut", 0.4f, true).link (lfo2, "a_level", -0.5f).draw (2, "0,0,-0.5;1,1,0"),

        Sound ("FX", "Rising Furnace").set ({ { "a_pos", 0.667f }, { "a_uni", 9 }, { "a_detune", 45 }, { "noise_on", 1 }, { "noise_level", 0.5f }, { "l1_div", 2 }, { "l1_mode", 2 }, { "f1_on", 1 }, { "f1_cut", 200 }, { "f1_res", 0.3f }, { "e1_release", 0.4f }, { "volume", 0 } })
            .link (lfo1, "f1_cut", 0.62f).link (lfo1, "a_coarse", 0.25f).draw (1, "0,0,-0.25;1,1,0"),
        Sound ("FX", "Falling Girder").set ({ { "a_table", table::ironCore }, { "a_pos", 0.6f }, { "a_warp1", ring }, { "a_amt1", 0.7f }, { "a_from", 1 }, { "b_on", 1 }, { "b_level", 0 }, { "b_coarse", 6.3f }, { "e1_decay", 3.5f }, { "e1_sustain", 0 }, { "e1_release", 1.5f }, { "e2_decay", 2.5f }, { "e3_decay", 0.05f }, { "noise_on", 1 }, { "noise_level", 0 }, { "volume", 4 } })
            .link (env2, "a_coarse", 0.25f).link (env3, "noise_level", 0.7f).link (env2, "a_pos", 0.4f).link (m1, "b_coarse", 0.3f).macro (1, "Alloy"),
        Sound ("FX", "Stray Current").set ({ { "a_table", table::coarseGrit }, { "a_pos", 0.5f }, { "a_warp1", squeeze }, { "a_amt1", 0.3f }, { "noise_on", 1 }, { "noise_type", 3 }, { "noise_level", 0.7f }, { "l1_type", 3 }, { "l1_sync", 0 }, { "l1_rate", 2.2f }, { "f1_on", 1 }, { "f1_type", low24 }, { "f1_cut", 2400 }, { "f1_res", 0.5f }, { "volume", -2 } })
            .link (lfo1, "a_amt1", 0.8f, true).link (lfoY1, "f1_cut", 0.3f, true).link (m1, "a_coarse", 0.25f, true).macro (1, "Voltage", 0.5f),
    };
    return all;
}
}
