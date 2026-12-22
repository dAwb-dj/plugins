#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

/** Description unique de tous les paramètres : le moteur, l'hôte, la matrice et les presets la partagent.
    Les listes locales (Osc, Filter...) ne font que s'allonger : leur position sert d'adresse de modulation sauvegardée. */
namespace limaille
{
constexpr int oscCount = 3, filterCount = 2, envCount = 4, lfoCount = 10, macroCount = 8, slotCount = 32;

namespace osc { enum { on, table, pos, oct, semi, fine, coarse, level, pan, phase, random, unison, detune, blend, width, warp1, amount1, warp2, amount2, from, route, spread, stack, posSpread, warpSpread, count }; }
namespace sub { enum { on, shape, oct, level, pan, route, count }; }
namespace noise { enum { on, type, colour, level, width, route, count }; }
namespace filter { enum { on, type, cut, res, drive, shape, mix, key, level, split, count }; }
namespace env { enum { delay, attack, hold, decay, sustain, release, attackCurve, decayCurve, releaseCurve, count }; }
namespace lfo { enum { rate, sync, division, mode, delay, rise, smooth, phase, type, mono, count }; }
namespace global { enum { volume, series, voices, mode, glide, glideAlways, bendUp, bendDown, drift, velocity, tune, count }; }
namespace slot { enum { source, target, amount, via, bipolar, curve, on, count }; }

// Position de chaque bloc dans la liste. La matrice est à la fin : le reste seul est copié par voix.
constexpr int oscAt = 0, subAt = oscAt + oscCount * osc::count, noiseAt = subAt + sub::count, filterAt = noiseAt + noise::count,
              envAt = filterAt + filterCount * filter::count, lfoAt = envAt + envCount * env::count, macroAt = lfoAt + lfoCount * lfo::count,
              globalAt = macroAt + macroCount, soundCount = globalAt + global::count, slotAt = soundCount, paramCount = slotAt + slotCount * slot::count;

constexpr int oscParam (int o, int k) { return oscAt + o * osc::count + k; }
constexpr int filterParam (int f, int k) { return filterAt + f * filter::count + k; }
constexpr int envParam (int e, int k) { return envAt + e * env::count + k; }
constexpr int lfoParam (int l, int k) { return lfoAt + l * lfo::count + k; }
constexpr int slotParam (int s, int k) { return slotAt + s * slot::count + k; }

namespace source
{
enum { none, env1, lfo1 = env1 + envCount, macro1 = lfo1 + lfoCount, velocity = macro1 + macroCount, note, wheel, bend, pressure, random, alternate, lfoY1, count = lfoY1 + lfoCount };
}
enum class Warp { off, sync, softSync, bendIn, bendOut, squeeze, skew, mirror, stairs, fold, fm, pd, am, rm };
enum class FilterType { low12, low24, ladder, high12, high24, band12, band24, notch, peak, comb, vowel };
enum class Route { filter1, filter2, both, direct };
enum class Play { poly, mono, legato };
enum class LfoMode { retrigger, free, once };
enum class LfoType { drawn, path, chaos1, chaos2, hold };
enum class Spread { linear, super, exponential, inverse, random };

struct Spec
{
    enum class Law { linear, log, square, choice, toggle };
    std::string id, name;
    float lo = 0, hi = 1, def = 0;
    Law law = Law::linear;
    std::string unit;            // "%", "dB", "Hz", "s", "st", "ct", "" (entier)
    float step = 0;
    int target = 0;              // adresse stable dans la matrice, 0 si le paramètre ne se module pas
    std::vector<std::string> choices;

    bool discrete() const { return law == Law::choice || law == Law::toggle; }
    float toPlain (float n) const
    {
        n = std::clamp (n, 0.0f, 1.0f);
        switch (law)
        {
            case Law::log: return lo * std::exp2 (n * std::log2 (hi / lo));
            case Law::square: return lo + (hi - lo) * n * n;
            default: return lo + (hi - lo) * n;
        }
    }
    float toNorm (float v) const
    {
        v = std::clamp (v, lo, hi);
        switch (law)
        {
            case Law::log: return std::log2 (v / lo) / std::log2 (hi / lo);
            case Law::square: return std::sqrt ((v - lo) / (hi - lo));
            default: return hi > lo ? (v - lo) / (hi - lo) : 0.0f;
        }
    }
};

inline const std::vector<std::string> tableNames { "Raw Bar", "Slow Rasp", "Bright Rib", "Open Mouth", "Struck Bell", "Folded Sheet", "Thin Blade", "Wire Comb",
                                                   "Engine Room", "Stopped Pipe", "Coarse Grit", "Dust Cloud", "Gravel", "Hollow Reed", "Iron Core", "Torn Edge" };
inline const std::vector<std::string> warpNames { "No Warp", "Sync", "Soft Sync", "Bend In", "Bend Out", "Squeeze", "Skew", "Mirror", "Stairs", "Fold", "FM", "Phase", "AM", "Ring" };
inline const std::vector<std::string> sourceNames { "None", "Env 1", "Env 2", "Env 3", "Env 4", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "LFO 7", "LFO 8", "LFO 9", "LFO 10",
                                                    "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Macro 5", "Macro 6", "Macro 7", "Macro 8",
                                                    "Velocity", "Note", "Mod Wheel", "Pitch Bend", "Aftertouch", "Random", "Alternate",
                                                    "LFO 1 Y", "LFO 2 Y", "LFO 3 Y", "LFO 4 Y", "LFO 5 Y", "LFO 6 Y", "LFO 7 Y", "LFO 8 Y", "LFO 9 Y", "LFO 10 Y" };
struct Division { const char* name; float beats; };
inline constexpr Division divisions[] { { "8 bars", 32 }, { "4 bars", 16 }, { "2 bars", 8 }, { "1 bar", 4 }, { "1/2", 2 }, { "1/4 D", 1.5f }, { "1/4", 1 }, { "1/4 T", 2.0f / 3 }, { "1/8 D", 0.75f },
                                        { "1/8", 0.5f }, { "1/8 T", 1.0f / 3 }, { "1/16 D", 0.375f }, { "1/16", 0.25f }, { "1/16 T", 1.0f / 6 }, { "1/32", 0.125f }, { "1/64", 0.0625f } };

inline std::vector<Spec> buildSpecs()
{
    using Law = Spec::Law;
    std::vector<Spec> all ((size_t) paramCount);
    const auto put = [&] (int index, std::string id, std::string name, float lo, float hi, float def, Law law, std::string unit, float step, int target, std::vector<std::string> choices = {})
    { all[(size_t) index] = { std::move (id), std::move (name), lo, hi, def, law, std::move (unit), step, target, std::move (choices) }; };
    const auto pick = [&] (int index, std::string id, std::string name, std::vector<std::string> choices, int def)
    { const auto last = (float) choices.size() - 1; put (index, std::move (id), std::move (name), 0, last, (float) def, Law::choice, "", 1, 0, std::move (choices)); };
    const auto toggle = [&] (int index, std::string id, std::string name, bool def) { put (index, std::move (id), std::move (name), 0, 1, def ? 1.0f : 0.0f, Law::toggle, "", 1, 0); };
    const std::vector<std::string> routes { "Filter 1", "Filter 2", "Both", "Direct" };

    for (int o = 0; o < oscCount; ++o)
    {
        const std::string p { (char) ('a' + o), '_' }, n = std::string ("Osc ") + (char) ('A' + o) + " ";
        const auto at = [&] (int k) { return oscParam (o, k); };
        const auto to = [&] (int k) { return 1 + o * 32 + k; };
        toggle (at (osc::on), p + "on", n + "on", o == 0);
        pick (at (osc::table), p + "table", n + "table", tableNames, 0);
        put (at (osc::pos), p + "pos", n + "position", 0, 1, 0, Law::linear, "%", 0, to (osc::pos));
        put (at (osc::oct), p + "oct", n + "octave", -4, 4, 0, Law::linear, "", 1, 0);
        put (at (osc::semi), p + "semi", n + "semitones", -12, 12, 0, Law::linear, "", 1, 0);
        put (at (osc::fine), p + "fine", n + "fine", -100, 100, 0, Law::linear, "ct", 0, to (osc::fine));
        put (at (osc::coarse), p + "coarse", n + "pitch", -48, 48, 0, Law::linear, "st", 0, to (osc::coarse));
        put (at (osc::level), p + "level", n + "level", 0, 1, 0.7f, Law::linear, "%", 0, to (osc::level));
        put (at (osc::pan), p + "pan", n + "pan", -1, 1, 0, Law::linear, "pan", 0, to (osc::pan));
        put (at (osc::phase), p + "phase", n + "start phase", 0, 1, 0, Law::linear, "%", 0, to (osc::phase));
        put (at (osc::random), p + "rand", n + "phase random", 0, 1, 1, Law::linear, "%", 0, to (osc::random));
        put (at (osc::unison), p + "uni", n + "unison", 1, 16, 1, Law::linear, "", 1, 0);
        put (at (osc::detune), p + "detune", n + "detune", 0, 100, 18, Law::square, "ct", 0, to (osc::detune));
        put (at (osc::blend), p + "blend", n + "blend", 0, 1, 0.75f, Law::linear, "%", 0, to (osc::blend));
        put (at (osc::width), p + "width", n + "width", 0, 1, 1, Law::linear, "%", 0, to (osc::width));
        pick (at (osc::warp1), p + "warp1", n + "warp 1", warpNames, 0);
        put (at (osc::amount1), p + "amt1", n + "warp 1 amount", 0, 1, 0, Law::linear, "%", 0, to (osc::amount1));
        pick (at (osc::warp2), p + "warp2", n + "warp 2", warpNames, 0);
        put (at (osc::amount2), p + "amt2", n + "warp 2 amount", 0, 1, 0, Law::linear, "%", 0, to (osc::amount2));
        pick (at (osc::from), p + "from", n + "warp source", { "Osc A", "Osc B", "Osc C", "Sub", "Noise" }, (o + 1) % oscCount);
        pick (at (osc::route), p + "route", n + "route", routes, 0);
        pick (at (osc::spread), p + "spread", n + "detune law", { "Linear", "Super", "Exponential", "Inverse", "Random" }, 0);
        pick (at (osc::stack), p + "stack", n + "stack", { "Unison", "Octave", "Fifth", "Octave + Fifth" }, 0);
        put (at (osc::posSpread), p + "pos_spread", n + "position spread", 0, 1, 0, Law::linear, "%", 0, to (osc::posSpread));
        put (at (osc::warpSpread), p + "warp_spread", n + "warp spread", 0, 1, 0, Law::linear, "%", 0, to (osc::warpSpread));
    }
    toggle (subAt + sub::on, "sub_on", "Sub on", false);
    pick (subAt + sub::shape, "sub_shape", "Sub shape", { "Sine", "Triangle", "Saw", "Square", "Pulse" }, 0);
    put (subAt + sub::oct, "sub_oct", "Sub octave", -4, 2, -1, Law::linear, "", 1, 0);
    put (subAt + sub::level, "sub_level", "Sub level", 0, 1, 0.6f, Law::linear, "%", 0, 320 + sub::level);
    put (subAt + sub::pan, "sub_pan", "Sub pan", -1, 1, 0, Law::linear, "pan", 0, 320 + sub::pan);
    pick (subAt + sub::route, "sub_route", "Sub route", routes, 0);
    toggle (noiseAt + noise::on, "noise_on", "Noise on", false);
    pick (noiseAt + noise::type, "noise_type", "Noise type", { "White", "Pink", "Brown", "Crackle", "Digital" }, 0);
    put (noiseAt + noise::colour, "noise_colour", "Noise color", -1, 1, 0, Law::linear, "%", 0, 336 + noise::colour);
    put (noiseAt + noise::level, "noise_level", "Noise level", 0, 1, 0.3f, Law::linear, "%", 0, 336 + noise::level);
    put (noiseAt + noise::width, "noise_width", "Noise width", 0, 1, 1, Law::linear, "%", 0, 336 + noise::width);
    pick (noiseAt + noise::route, "noise_route", "Noise route", routes, 0);

    for (int f = 0; f < filterCount; ++f)
    {
        const auto num = std::to_string (f + 1), p = "f" + num + "_", n = "Filter " + num + " ";
        const auto at = [&] (int k) { return filterParam (f, k); };
        const auto to = [&] (int k) { return 128 + f * 16 + k; };
        toggle (at (filter::on), p + "on", n + "on", false);
        pick (at (filter::type), p + "type", n + "type", { "Low 12", "Low 24", "Ladder", "High 12", "High 24", "Band 12", "Band 24", "Notch", "Peak", "Comb", "Vowel" }, 1);
        put (at (filter::cut), p + "cut", n + "cutoff", 20, 20000, 1000, Law::log, "Hz", 0, to (filter::cut));
        put (at (filter::res), p + "res", n + "resonance", 0, 1, 0.1f, Law::linear, "%", 0, to (filter::res));
        put (at (filter::drive), p + "drive", n + "drive", 0, 1, 0, Law::linear, "%", 0, to (filter::drive));
        put (at (filter::shape), p + "shape", n + "shape", 0, 1, 0, Law::linear, "%", 0, to (filter::shape));
        put (at (filter::mix), p + "mix", n + "mix", 0, 1, 1, Law::linear, "%", 0, to (filter::mix));
        put (at (filter::key), p + "key", n + "key tracking", 0, 1, 0, Law::linear, "%", 0, to (filter::key));
        put (at (filter::level), p + "level", n + "level", 0, 1, 1, Law::linear, "%", 0, to (filter::level));
        put (at (filter::split), p + "split", n + "left/right offset", -24, 24, 0, Law::linear, "st", 0, to (filter::split));
    }
    for (int e = 0; e < envCount; ++e)
    {
        const auto num = std::to_string (e + 1), p = "e" + num + "_", n = "Env " + num + " ";
        const auto at = [&] (int k) { return envParam (e, k); };
        const auto to = [&] (int k) { return 160 + e * 16 + k; };
        put (at (env::delay), p + "delay", n + "delay", 0, 5, 0, Law::square, "s", 0, to (env::delay));
        put (at (env::attack), p + "attack", n + "attack", 0, 10, 0.001f, Law::square, "s", 0, to (env::attack));
        put (at (env::hold), p + "hold", n + "hold", 0, 5, 0, Law::square, "s", 0, to (env::hold));
        put (at (env::decay), p + "decay", n + "decay", 0, 15, 0.6f, Law::square, "s", 0, to (env::decay));
        put (at (env::sustain), p + "sustain", n + "sustain", 0, 1, e == 0 ? 1.0f : 0.0f, Law::linear, "%", 0, to (env::sustain));
        put (at (env::release), p + "release", n + "release", 0, 15, 0.08f, Law::square, "s", 0, to (env::release));
        put (at (env::attackCurve), p + "acurve", n + "attack curve", -1, 1, 0, Law::linear, "%", 0, 0);
        put (at (env::decayCurve), p + "dcurve", n + "decay curve", -1, 1, 0.5f, Law::linear, "%", 0, 0);
        put (at (env::releaseCurve), p + "rcurve", n + "release curve", -1, 1, 0.5f, Law::linear, "%", 0, 0);
    }
    std::vector<std::string> divs; for (const auto& d : divisions) divs.push_back (d.name);
    for (int l = 0; l < lfoCount; ++l)
    {
        const auto num = std::to_string (l + 1), p = "l" + num + "_", n = "LFO " + num + " ";
        const auto at = [&] (int k) { return lfoParam (l, k); };
        const auto to = [&] (int k) { return 224 + l * 8 + k; };
        put (at (lfo::rate), p + "rate", n + "rate", 0.01f, 50, 1, Law::log, "Hz", 0, to (lfo::rate));
        toggle (at (lfo::sync), p + "sync", n + "sync", true);
        pick (at (lfo::division), p + "div", n + "division", divs, 6);
        pick (at (lfo::mode), p + "mode", n + "mode", { "Retrigger", "Free", "One Shot" }, 0);
        put (at (lfo::delay), p + "delay", n + "delay", 0, 5, 0, Law::square, "s", 0, to (lfo::delay));
        put (at (lfo::rise), p + "rise", n + "fade in", 0, 10, 0, Law::square, "s", 0, to (lfo::rise));
        put (at (lfo::smooth), p + "smooth", n + "smooth", 0, 1, 0, Law::linear, "%", 0, to (lfo::smooth));
        put (at (lfo::phase), p + "phase", n + "phase", 0, 1, 0, Law::linear, "%", 0, to (lfo::phase));
        pick (at (lfo::type), p + "type", n + "type", { "Drawn", "Path", "Chaos 1", "Chaos 2", "Sample & Hold" }, 0);
        toggle (at (lfo::mono), p + "mono", n + "mono", false);
    }
    for (int m = 0; m < macroCount; ++m)
        put (macroAt + m, "macro" + std::to_string (m + 1), "Macro " + std::to_string (m + 1), 0, 1, 0, Law::linear, "%", 0, 0);

    put (globalAt + global::volume, "volume", "Volume", -48, 12, -6, Law::linear, "dB", 0, 0);
    toggle (globalAt + global::series, "series", "Filters in series", false);
    put (globalAt + global::voices, "voices", "Polyphony", 1, 32, 12, Law::linear, "", 1, 0);
    pick (globalAt + global::mode, "mode", "Voice mode", { "Poly", "Mono", "Legato" }, 0);
    put (globalAt + global::glide, "glide", "Glide", 0, 3, 0, Law::square, "s", 0, 352 + global::glide);
    toggle (globalAt + global::glideAlways, "glide_always", "Glide always", false);
    put (globalAt + global::bendUp, "bend_up", "Bend up", 0, 48, 2, Law::linear, "", 1, 0);
    put (globalAt + global::bendDown, "bend_down", "Bend down", 0, 48, 2, Law::linear, "", 1, 0);
    put (globalAt + global::drift, "drift", "Drift", 0, 1, 0.1f, Law::linear, "%", 0, 352 + global::drift);
    put (globalAt + global::velocity, "velocity", "Velocity to volume", 0, 1, 0.5f, Law::linear, "%", 0, 0);
    put (globalAt + global::tune, "tune", "Master tune", -100, 100, 0, Law::linear, "ct", 0, 352 + global::tune);

    for (int s = 0; s < slotCount; ++s)
    {
        const auto num = std::to_string (s + 1), p = "m" + num + "_", n = "Mod " + num + " ";
        pick (slotParam (s, slot::source), p + "src", n + "source", sourceNames, 0);
        put (slotParam (s, slot::target), p + "dst", n + "target", 0, 511, 0, Law::linear, "", 1, 0);
        put (slotParam (s, slot::amount), p + "amt", n + "amount", -1, 1, 0, Law::linear, "%", 0, 0);
        pick (slotParam (s, slot::via), p + "via", n + "via", sourceNames, 0);
        toggle (slotParam (s, slot::bipolar), p + "bi", n + "bipolar", false);
        put (slotParam (s, slot::curve), p + "curve", n + "curve", -1, 1, 0, Law::linear, "%", 0, 0);
        toggle (slotParam (s, slot::on), p + "on", n + "on", true);
    }
    return all;
}

inline const std::vector<Spec>& specs() { static const auto all = buildSpecs(); return all; }

inline int indexOf (const std::string& id)
{
    for (size_t i = 0; i < specs().size(); ++i) if (specs()[i].id == id) return (int) i;
    return -1;
}

/** Adresse de modulation vers position du paramètre, -1 si elle n'existe pas. */
inline int paramAt (int target)
{
    static const auto map = [] { std::array<int, 512> m; m.fill (-1); for (int i = 0; i < soundCount; ++i) if (const auto t = specs()[(size_t) i].target; t > 0) m[(size_t) t] = i; return m; }();
    return target > 0 && target < 512 ? map[(size_t) target] : -1;
}
}
