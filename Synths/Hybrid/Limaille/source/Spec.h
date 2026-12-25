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
/** Effets : huit places dans le rack principal, puis quatre par bus. */
constexpr int fxCount = 16, busCount = 2, pathCount = 3, knobCount = 8; constexpr int rackStart[] { 0, 8, 12, 16 };

namespace osc { enum { on, table, pos, oct, semi, fine, coarse, level, pan, phase, random, unison, detune, blend, width, warp1, amount1, warp2, amount2, from, route, spread, stack, posSpread, warpSpread, from2, count }; }
/** Moteurs qui lisent un son enregistré : mêmes réglages pour tous, chacun utilise ceux qui le concernent. */
namespace src { enum { kind, start, end, loopStart, loopEnd, loop, fade, speed, slices, track, root, grains, size, spray, pitchSpray, panSpray, reverse, window, timbre, sieve, sieveShift, count }; }
namespace sub { enum { on, shape, oct, level, pan, route, count }; }
namespace noise { enum { on, type, colour, level, width, route, count }; }
namespace filter { enum { on, type, cut, res, drive, shape, mix, key, level, split, count }; }
namespace env { enum { delay, attack, hold, decay, sustain, release, attackCurve, decayCurve, releaseCurve, count }; }
namespace lfo { enum { rate, sync, division, mode, delay, rise, smooth, phase, type, mono, count }; }
namespace global { enum { volume, series, voices, mode, glide, glideAlways, bendUp, bendDown, drift, velocity, tune, count }; }
namespace send { enum { main, busA, busB, count }; }
namespace fx { enum { type, on, mode, lane, mix, level, knob, count = knob + knobCount }; }
namespace bus { enum { levelA, levelB, insertA, insertB, count }; }
/** Jeu : lus une fois par bloc, ni lissés ni modulés. */
/** Réglages de l'appareil de jeu et du Mac plutôt que du son : changer de preset n'y touche pas. */
inline constexpr const char* deviceSettings[] { "mpe", "note_bend", "quality" };
namespace play { enum { mode, arp, clip, transpose, root, scale, lowKey, highKey = lowKey + oscCount, lowVelocity = highKey + oscCount, highVelocity = lowVelocity + oscCount, mpe = highVelocity + oscCount, noteBend, quality, count }; }
namespace slot { enum { source, target, amount, via, bipolar, curve, on, count }; }

// Position de chaque bloc dans la liste. Les voix copient le début (jusqu'à soundCount) ; effets et bus existent une fois pour toutes ;
// la matrice, à la fin, ne se lisse pas.
constexpr int oscAt = 0, subAt = oscAt + oscCount * osc::count, noiseAt = subAt + sub::count, filterAt = noiseAt + noise::count,
              envAt = filterAt + filterCount * filter::count, lfoAt = envAt + envCount * env::count, macroAt = lfoAt + lfoCount * lfo::count,
              globalAt = macroAt + macroCount, sendAt = globalAt + global::count, srcAt = sendAt + pathCount * send::count, soundCount = srcAt + oscCount * src::count,
              fxAt = soundCount, busAt = fxAt + fxCount * fx::count, liveCount = busAt + bus::count, playAt = liveCount, slotAt = playAt + play::count, paramCount = slotAt + slotCount * slot::count;

constexpr int oscParam (int o, int k) { return oscAt + o * osc::count + k; }
constexpr int srcParam (int o, int k) { return srcAt + o * src::count + k; }
constexpr int filterParam (int f, int k) { return filterAt + f * filter::count + k; }
constexpr int envParam (int e, int k) { return envAt + e * env::count + k; }
constexpr int lfoParam (int l, int k) { return lfoAt + l * lfo::count + k; }
constexpr int sendParam (int path, int k) { return sendAt + path * send::count + k; }
constexpr int fxParam (int u, int k) { return fxAt + u * fx::count + k; }
constexpr int rackOf (int u) { return u < rackStart[1] ? 0 : u < rackStart[2] ? 1 : 2; }
constexpr int slotParam (int s, int k) { return slotAt + s * slot::count + k; }

namespace source
{
enum { none, env1, lfo1 = env1 + envCount, macro1 = lfo1 + lfoCount, velocity = macro1 + macroCount, note, wheel, bend, pressure, random, alternate, lfoY1, slide = lfoY1 + lfoCount, count };
}
enum class Warp { off, sync, softSync, bendIn, bendOut, squeeze, skew, mirror, stairs, fold, fm, pd, am, rm, bendPlus, bendMinus };
/** Les déformations qui écoutent un autre oscillateur. */
constexpr bool listens (Warp w) { return w >= Warp::fm && w <= Warp::rm; }
enum class Kind { wavetable, sample, multisample, granular, spectral, count };
enum class Loop { off, forward, pingPong };
enum class Slices { off, four, eight, sixteen, thirtyTwo, hits };
enum class FilterType { low12, low24, ladder, high12, high24, band12, band24, notch, peak, comb, vowel,
                        low6, high6, ladder6, ladder12, phaser, low18, ladder18, low36, high18, high36, notch24, flanger, combMinus, morph, reducer };
enum class Route { filter1, filter2, both, direct, busA, busB };
enum class Play { poly, mono, legato };
enum class LfoMode { retrigger, free, once };
enum class LfoType { drawn, path, chaos1, chaos2, hold };
enum class Spread { linear, super, exponential, inverse, random };

struct Spec
{
    enum class Law { linear, log, square, choice, toggle, cube }; // cube : fin autour du centre, large aux bords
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
            case Law::cube: { const auto x = 2 * n - 1; return hi * x * x * x; }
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
            case Law::cube: return 0.5f + 0.5f * std::cbrt (v / hi);
            default: return hi > lo ? (v - lo) / (hi - lo) : 0.0f;
        }
    }
};

// La place d'un nom est l'adresse enregistrée dans les projets : on ajoute à la fin, on ne déplace rien.
inline const std::vector<std::string> tableNames { "Sine to Square", "Saw Brightness", "Harmonic Sweep", "Vowels", "Bell", "Folded Sine", "Pulse Width", "Comb Saw",
                                                   "FM Growl", "Organ", "Bitcrushed Sine", "Random Harmonics", "Noisy Digital", "Reed", "FM Metal", "Sync Saw", "8-Bit Triangle", "8-Bit Pulse",
                                                   "Sine", "Triangle", "Saw", "Square",
                                                   "Triangle to Saw", "Saw to Square", "Half Sine", "Rounded Square", "Filtered Square", "Resonant Saw", "Saw and Octave", "Saw and Fifth", "Sync Square", "Sync Sine",
                                                   "FM Soft", "FM 2:1", "FM 3:1", "FM 5:1", "Phase Distortion", "Resonant Sine", "Single Harmonic", "Formant Sweep", "Choir", "Robot Voice", "Bitcrushed Saw",
                                                   "Falling Sine", "Falling Square", "Falling Saw", "Rising Sine", "Simple Shapes", "Sloped Pulse" };
/** L'ordre du menu : les formes simples d'abord. */
struct TableGroup { const char* name; std::vector<int> tables; };
inline const std::vector<TableGroup> tableGroups { { "Basic", { 47, 18, 19, 20, 21, 6, 0, 22, 23, 24, 25 } }, { "Analog", { 1, 26, 27, 28, 29, 7, 15, 30, 31, 9, 13 } }, { "FM", { 32, 33, 34, 35, 8, 14 } },
                                                   { "Digital", { 36, 37, 38, 4, 5, 2, 11, 12 } }, { "Vocal", { 3, 39, 40, 41 } }, { "8-Bit", { 17, 48, 16, 10, 42 } }, { "Kick and Zap", { 43, 44, 45, 46 } } };
/** Autres mots qui mènent à une table dans la recherche, en anglais et en français. */
struct TableWords { int table; const char* words; };
inline constexpr TableWords tableWords[] { { 47, "basic shapes sine triangle saw square sinus scie carre" }, { 18, "sinus pure sub" }, { 19, "soft" }, { 20, "sawtooth scie dent" }, { 21, "carre hollow" }, { 6, "pwm square carre" }, { 0, "sinus carre" }, { 22, "scie" }, { 23, "scie carre" }, { 24, "sinus" }, { 25, "carre" },
    { 1, "filter bright scie" }, { 26, "carre" }, { 27, "scie reso" }, { 28, "scie octave" }, { 29, "scie quinte" }, { 7, "scie phaser" }, { 15, "hard sync scie" }, { 30, "hard sync carre" }, { 31, "hard sync sinus" }, { 9, "orgue drawbars" }, { 13, "clarinet anche" },
    { 8, "bass dubstep talk" }, { 14, "metal bell" }, { 4, "cloche fm" }, { 36, "pd" }, { 37, "reso sinus" }, { 38, "overtone" }, { 5, "sinus wavefold" }, { 11, "random" }, { 12, "noise bruit" }, { 3, "voice voix vowel talk formant" }, { 39, "voice voix vowel" }, { 40, "voice voix aah" }, { 41, "voice voix vocoder talk" },
    { 17, "chiptune retro square" }, { 48, "chiptune retro square" }, { 16, "chiptune retro" }, { 10, "chiptune retro lofi sinus" }, { 42, "chiptune retro lofi scie" }, { 43, "laser drop sinus" }, { 44, "laser drop carre" }, { 45, "laser drop scie" }, { 46, "laser riser sinus" } };
inline const std::vector<std::string> subNames { "Sine", "Triangle", "Saw", "Square", "Pulse", "Rounded Square" };
inline constexpr int subOrder[] { 0, 5, 1, 2, 3, 4 }; // l'ordre des boutons, du plus doux au plus riche
inline const std::vector<std::string> warpNames { "Off", "Sync", "Soft Sync", "Asym +", "Asym -", "Pulse Width", "Skew", "Mirror", "Quantize", "Wavefold", "FM", "PD", "AM", "RM", "Bend +", "Bend -" };
inline const std::vector<std::string> warpSources { "Osc A", "Osc B", "Osc C", "Sub", "Noise" };
inline const std::vector<std::string> filterNames { "Low Pass 12", "Low Pass 24", "Ladder 24", "High Pass 12", "High Pass 24", "Band Pass 12", "Band Pass 24", "Notch 12", "Peak", "Comb +", "Vowel",
                                                    "Low Pass 6", "High Pass 6", "Ladder 6", "Ladder 12", "Phaser", "Low Pass 18", "Ladder 18", "Low Pass 36", "High Pass 18", "High Pass 36", "Notch 24", "Flanger", "Comb -", "Low Band High", "Sample Rate" };
/** Les filtres rangés pour le menu. */
struct MenuGroup { const char* name; std::vector<int> items; };
inline const std::vector<MenuGroup> filterGroups { { "Low Pass", { 11, 0, 16, 1, 18 } }, { "Ladder", { 13, 14, 17, 2 } }, { "High Pass", { 12, 3, 19, 4, 20 } }, { "Band and Notch", { 5, 6, 7, 21, 8, 24 } }, { "Comb and Phase", { 9, 23, 22, 15 } }, { "Special", { 10, 25 } } };
inline const std::vector<std::string> sourceNames { "None", "Env 1", "Env 2", "Env 3", "Env 4", "LFO 1", "LFO 2", "LFO 3", "LFO 4", "LFO 5", "LFO 6", "LFO 7", "LFO 8", "LFO 9", "LFO 10",
                                                    "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Macro 5", "Macro 6", "Macro 7", "Macro 8",
                                                    "Velocity", "Note", "Mod Wheel", "Pitch Bend", "Aftertouch", "Random", "Alternate",
                                                    "LFO 1 Y", "LFO 2 Y", "LFO 3 Y", "LFO 4 Y", "LFO 5 Y", "LFO 6 Y", "LFO 7 Y", "LFO 8 Y", "LFO 9 Y", "LFO 10 Y", "Slide" };
struct Division { const char* name; float beats; };
inline constexpr Division divisions[] { { "8 bars", 32 }, { "4 bars", 16 }, { "2 bars", 8 }, { "1 bar", 4 }, { "1/2", 2 }, { "1/4 D", 1.5f }, { "1/4", 1 }, { "1/4 T", 2.0f / 3 }, { "1/8 D", 0.75f },
                                        { "1/8", 0.5f }, { "1/8 T", 1.0f / 3 }, { "1/16 D", 0.375f }, { "1/16", 0.25f }, { "1/16 T", 1.0f / 6 }, { "1/32", 0.125f }, { "1/64", 0.0625f } };

/** Oscillateur écouté par la déformation w (0 ou 1) : la seconde suit la première tant qu'on ne lui en donne pas une autre. */
inline int warpSourceOf (const float* p, int w) { const auto own = w == 0 ? 0 : (int) p[osc::from2]; return own > 0 ? own - 1 : (int) p[osc::from]; }

constexpr int targetCount = 1024;
}
#include "FxSpec.h"
namespace limaille
{
std::vector<std::string> scaleNames(); // définie dans Score.h, avec les gammes
inline std::vector<Spec> buildSpecs()
{
    using Law = Spec::Law;
    std::vector<Spec> all ((size_t) paramCount);
    const auto put = [&] (int index, std::string id, std::string name, float lo, float hi, float def, Law law, std::string unit, float step, int target, std::vector<std::string> choices = {})
    { all[(size_t) index] = { std::move (id), std::move (name), lo, hi, def, law, std::move (unit), step, target, std::move (choices) }; };
    const auto pick = [&] (int index, std::string id, std::string name, std::vector<std::string> choices, int def)
    { const auto last = (float) choices.size() - 1; put (index, std::move (id), std::move (name), 0, last, (float) def, Law::choice, "", 1, 0, std::move (choices)); };
    const auto toggle = [&] (int index, std::string id, std::string name, bool def) { put (index, std::move (id), std::move (name), 0, 1, def ? 1.0f : 0.0f, Law::toggle, "", 1, 0); };
    const std::vector<std::string> routes { "Filter 1", "Filter 2", "Both", "Direct", "Bus A", "Bus B" };

    for (int o = 0; o < oscCount; ++o)
    {
        const std::string p { (char) ('a' + o), '_' }, n = std::string ("Osc ") + (char) ('A' + o) + " ";
        const auto at = [&] (int k) { return oscParam (o, k); };
        const auto to = [&] (int k) { return 1 + o * 32 + k; };
        toggle (at (osc::on), p + "on", n + "on", o == 0);
        pick (at (osc::table), p + "table", n + "table", tableNames, 0);
        put (at (osc::pos), p + "pos", n + "WT position", 0, 1, 0, Law::linear, "%", 0, to (osc::pos));
        put (at (osc::oct), p + "oct", n + "octave", -4, 4, 0, Law::linear, "", 1, 0);
        put (at (osc::semi), p + "semi", n + "semitones", -12, 12, 0, Law::linear, "", 1, 0);
        put (at (osc::fine), p + "fine", n + "fine", -100, 100, 0, Law::linear, "ct", 0, to (osc::fine));
        put (at (osc::coarse), p + "coarse", n + "pitch", -48, 48, 0, Law::linear, "st", 0, to (osc::coarse));
        put (at (osc::level), p + "level", n + "level", 0, 1, 0.7f, Law::linear, "%", 0, to (osc::level));
        put (at (osc::pan), p + "pan", n + "pan", -1, 1, 0, Law::linear, "pan", 0, to (osc::pan));
        put (at (osc::phase), p + "phase", n + "start phase", 0, 1, 0, Law::linear, "deg", 0, to (osc::phase));
        put (at (osc::random), p + "rand", n + "phase random", 0, 1, 1, Law::linear, "%", 0, to (osc::random));
        put (at (osc::unison), p + "uni", n + "unison", 1, 16, 1, Law::linear, "", 1, 0);
        put (at (osc::detune), p + "detune", n + "detune", 0, 100, 18, Law::square, "ct", 0, to (osc::detune));
        put (at (osc::blend), p + "blend", n + "blend", 0, 1, 0.75f, Law::linear, "%", 0, to (osc::blend));
        put (at (osc::width), p + "width", n + "width", 0, 1, 1, Law::linear, "%", 0, to (osc::width));
        pick (at (osc::warp1), p + "warp1", n + "warp 1", warpNames, 0);
        put (at (osc::amount1), p + "amt1", n + "warp 1 amount", 0, 1, 0, Law::linear, "%", 0, to (osc::amount1));
        pick (at (osc::warp2), p + "warp2", n + "warp 2", warpNames, 0);
        put (at (osc::amount2), p + "amt2", n + "warp 2 amount", 0, 1, 0, Law::linear, "%", 0, to (osc::amount2));
        pick (at (osc::from), p + "from", n + "warp 1 source", warpSources, (o + 1) % oscCount);
        pick (at (osc::from2), p + "from2", n + "warp 2 source", { "Same as Warp 1", "Osc A", "Osc B", "Osc C", "Sub", "Noise" }, 0);
        pick (at (osc::route), p + "route", n + "route", routes, 0);
        pick (at (osc::spread), p + "spread", n + "detune law", { "Linear", "Super", "Exponential", "Inverse", "Random" }, 0);
        pick (at (osc::stack), p + "stack", n + "stack", { "Unison", "Octave", "Fifth", "Octave + Fifth" }, 0);
        put (at (osc::posSpread), p + "pos_spread", n + "position spread", 0, 1, 0, Law::linear, "%", 0, to (osc::posSpread));
        put (at (osc::warpSpread), p + "warp_spread", n + "warp spread", 0, 1, 0, Law::linear, "%", 0, to (osc::warpSpread));
    }
    toggle (subAt + sub::on, "sub_on", "Sub on", false);
    pick (subAt + sub::shape, "sub_shape", "Sub shape", subNames, 0);
    put (subAt + sub::oct, "sub_oct", "Sub octave", -4, 2, -1, Law::linear, "", 1, 0);
    put (subAt + sub::level, "sub_level", "Sub level", 0, 1, 0.6f, Law::linear, "%", 0, 320 + sub::level);
    put (subAt + sub::pan, "sub_pan", "Sub pan", -1, 1, 0, Law::linear, "pan", 0, 320 + sub::pan);
    pick (subAt + sub::route, "sub_route", "Sub route", routes, 0);
    toggle (noiseAt + noise::on, "noise_on", "Noise on", false);
    pick (noiseAt + noise::type, "noise_type", "Noise type", { "White", "Pink", "Brown", "Crackle", "8-Bit" }, 0);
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
        pick (at (filter::type), p + "type", n + "type", filterNames, 1);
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
        pick (at (lfo::mode), p + "mode", n + "mode", { "Retrig", "Free", "Envelope" }, 0);
        put (at (lfo::delay), p + "delay", n + "delay", 0, 5, 0, Law::square, "s", 0, to (lfo::delay));
        put (at (lfo::rise), p + "rise", n + "rise", 0, 10, 0, Law::square, "s", 0, to (lfo::rise));
        put (at (lfo::smooth), p + "smooth", n + "smooth", 0, 1, 0, Law::linear, "%", 0, to (lfo::smooth));
        put (at (lfo::phase), p + "phase", n + "phase", 0, 1, 0, Law::linear, "%", 0, to (lfo::phase));
        pick (at (lfo::type), p + "type", n + "type", { "Normal", "Path", "Chaos 1", "Chaos 2", "Sample & Hold" }, 0);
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

    const char* paths[] { "Filter 1", "Filter 2", "Direct" }; const char* pathIds[] { "f1", "f2", "direct" }; const char* ends[] { "main", "bus A", "bus B" }; const char* endIds[] { "main", "a", "b" };
    for (int i = 0; i < pathCount; ++i) for (int k = 0; k < send::count; ++k)
        put (sendParam (i, k), std::string ("send_") + pathIds[i] + "_" + endIds[k], std::string (paths[i]) + " to " + ends[k], 0, 1, k == send::main ? 1.0f : 0.0f, Law::linear, "%", 0, 368 + i * send::count + k);
    for (int o = 0; o < oscCount; ++o)
    {
        const std::string p { (char) ('a' + o), '_' }, n = std::string ("Osc ") + (char) ('A' + o) + " ";
        const auto at = [&] (int k) { return srcParam (o, k); };
        const auto to = [&] (int k) { return 800 + o * 32 + k; };
        const auto plain = [&] (int k, const char* id, const char* name, float lo, float hi, float def, Law law, const char* unit, float step = 0) { put (at (k), p + id, n + name, lo, hi, def, law, unit, step, step > 0 ? 0 : to (k)); };
        pick (at (src::kind), p + "kind", n + "engine", { "Wavetable", "Sample", "Multisample", "Granular", "Spectral" }, 0);
        plain (src::start, "start", "start", 0, 1, 0, Law::linear, "%");
        plain (src::end, "end", "end", 0, 1, 1, Law::linear, "%");
        plain (src::loopStart, "loop_in", "loop start", 0, 1, 0, Law::linear, "%");
        plain (src::loopEnd, "loop_out", "loop end", 0, 1, 1, Law::linear, "%");
        pick (at (src::loop), p + "loop", n + "loop", { "No Loop", "Loop", "Ping-Pong" }, 0);
        plain (src::fade, "fade", "loop fade", 0, 1, 0.1f, Law::linear, "%");
        plain (src::speed, "speed", "speed", -2, 2, 1, Law::linear, "%");
        pick (at (src::slices), p + "slices", n + "slices", { "No Slices", "4 Slices", "8 Slices", "16 Slices", "32 Slices", "At Hits" }, 0);
        toggle (at (src::track), p + "track", n + "key tracking", true);
        plain (src::root, "root", "root note", 0, 127, 60, Law::linear, "note", 1);
        plain (src::grains, "grains", "grains", 1, 256, 24, Law::log, "count");
        plain (src::size, "size", "grain size", 0.005f, 1, 0.09f, Law::log, "s");
        plain (src::spray, "spray", "position spray", 0, 2, 0.04f, Law::square, "s");
        plain (src::pitchSpray, "pitch_spray", "pitch spray", 0, 1200, 0, Law::square, "ct");
        plain (src::panSpray, "pan_spray", "pan spray", 0, 1, 0.4f, Law::linear, "%");
        plain (src::reverse, "reverse", "reverse chance", 0, 1, 0, Law::linear, "%");
        pick (at (src::window), p + "window", n + "grain window", { "Round", "Flat", "Fast Attack", "Slow Attack", "Narrow" }, 0);
        plain (src::timbre, "timbre", "timbre shift", -24, 24, 0, Law::linear, "st");
        plain (src::sieve, "sieve", "spectral filter", 0, 1, 0, Law::linear, "%");
        plain (src::sieveShift, "sieve_shift", "spectral filter shift", -48, 48, 0, Law::linear, "st");
    }
    std::vector<std::string> kinds; for (const auto& k : fxKinds()) kinds.push_back (k.name);
    for (int u = 0; u < fxCount; ++u)
    {
        // Le sens des huit boutons dépend de l'effet choisi : l'hôte les voit de 0 à 1, « fxKinds » dit ce qu'ils valent.
        const auto num = std::to_string (u + 1), p = "x" + num + "_", n = "FX " + num + " ";
        const auto at = [&] (int k) { return fxParam (u, k); };
        const auto to = [&] (int k) { return 512 + u * 16 + k; };
        pick (at (fx::type), p + "type", n + "type", kinds, 0);
        toggle (at (fx::on), p + "on", n + "on", true);
        put (at (fx::mode), p + "mode", n + "mode", 0, 31, 0, Law::linear, "", 1, 0);
        put (at (fx::lane), p + "lane", n + "band", 0, 3, 0, Law::linear, "", 1, 0);
        put (at (fx::mix), p + "mix", n + "mix", 0, 1, 1, Law::linear, "%", 0, to (fx::mix));
        put (at (fx::level), p + "level", n + "level", -24, 24, 0, Law::linear, "dB", 0, to (fx::level));
        for (int k = 0; k < knobCount; ++k) put (at (fx::knob + k), p + "k" + std::to_string (k + 1), n + "control " + std::to_string (k + 1), 0, 1, 0.5f, Law::linear, "fx", 0, to (fx::knob + k));
    }
    put (busAt + bus::levelA, "bus_a_level", "Bus A level", 0, 1, 0.8f, Law::linear, "%", 0, 768 + bus::levelA);
    put (busAt + bus::levelB, "bus_b_level", "Bus B level", 0, 1, 0.8f, Law::linear, "%", 0, 768 + bus::levelB);
    toggle (busAt + bus::insertA, "bus_a_main", "Bus A into main effects", false);
    toggle (busAt + bus::insertB, "bus_b_main", "Bus B into main effects", false);

    std::vector<std::string> twelve; for (int i = 1; i <= 12; ++i) twelve.push_back (std::to_string (i));
    pick (playAt + play::mode, "play_mode", "Play mode", { "Keys", "Arp", "Clip" }, 0);
    pick (playAt + play::arp, "arp_slot", "Arp pattern", twelve, 0);
    pick (playAt + play::clip, "clip_slot", "Clip", twelve, 0);
    put (playAt + play::transpose, "transpose", "Transpose", -24, 24, 0, Law::linear, "", 1, 0);
    pick (playAt + play::root, "key_root", "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0);
    pick (playAt + play::scale, "key_scale", "Scale", scaleNames(), 0);
    for (int o = 0; o < oscCount; ++o)
    {
        const std::string p { (char) ('a' + o), '_' }, n = std::string ("Osc ") + (char) ('A' + o) + " ";
        put (playAt + play::lowKey + o, p + "key_low", n + "lowest key", 0, 127, 0, Law::linear, "note", 1, 0);
        put (playAt + play::highKey + o, p + "key_high", n + "highest key", 0, 127, 127, Law::linear, "note", 1, 0);
        put (playAt + play::lowVelocity + o, p + "vel_low", n + "lowest velocity", 1, 127, 1, Law::linear, "", 1, 0);
        put (playAt + play::highVelocity + o, p + "vel_high", n + "highest velocity", 1, 127, 127, Law::linear, "", 1, 0);
    }
    pick (playAt + play::mpe, "mpe", "MPE", { "MPE Off", "MPE, main 1", "MPE, main 16" }, 0);
    put (playAt + play::noteBend, "note_bend", "MPE note bend", 1, 96, 48, Law::linear, "", 1, 0);
    pick (playAt + play::quality, "quality", "Oscillator oversampling", { "Off", "2x", "4x" }, 0);
    for (int s = 0; s < slotCount; ++s)
    {
        const auto num = std::to_string (s + 1), p = "m" + num + "_", n = "Mod " + num + " ";
        pick (slotParam (s, slot::source), p + "src", n + "source", sourceNames, 0);
        put (slotParam (s, slot::target), p + "dst", n + "target", 0, targetCount - 1, 0, Law::linear, "", 1, 0);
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
    static const auto map = [] { std::array<int, targetCount> m; m.fill (-1); for (int i = 0; i < liveCount; ++i) if (const auto t = specs()[(size_t) i].target; t > 0) m[(size_t) t] = i; return m; }();
    return target > 0 && target < targetCount ? map[(size_t) target] : -1;
}
}
