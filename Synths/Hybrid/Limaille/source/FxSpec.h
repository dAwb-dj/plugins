#pragma once
// Inclus par Spec.h : le type des effets, leurs modes et le sens de leurs huit boutons.
namespace limaille
{
enum class Fx { none, reverb, convolver, delay, distortion, compressor, chorus, flanger, phaser, eq, filter, shifter, widener, utility, splitTwo, splitThree, splitSides, count };
inline bool isSplit (Fx f) { return f == Fx::splitTwo || f == Fx::splitThree || f == Fx::splitSides; }

struct FxKind
{
    std::string name; std::vector<std::string> modes; std::vector<Spec> knobs; float mix = 1; int mode = 0;
    int find (const std::string& knob) const { for (size_t i = 0; i < knobs.size(); ++i) if (knobs[i].name == knob) return (int) i; return -1; }
};

/** Unités propres aux effets : « time » et « rate » se lisent en division ou en temps réel selon le bouton Sync, « sync » est un interrupteur. */
inline const std::vector<FxKind>& fxKinds()
{
    static const auto all = []
    {
        using L = Spec::Law;
        const auto k = [] (const char* name, float lo, float hi, float def, const char* unit, L law = L::linear, float step = 0) { return Spec { "", name, lo, hi, def, law, unit, step, 0, {} }; };
        const auto pc = [&] (const char* name, float def) { return k (name, 0, 1, def, "%"); };
        const auto hz = [&] (const char* name, float lo, float hi, float def) { return k (name, lo, hi, def, "Hz", L::log); };
        const auto db = [&] (const char* name, float lo, float hi, float def) { return k (name, lo, hi, def, "dB"); };
        const auto rate = [&] (float def) { return k ("Rate", 0, 1, def, "rate"); };
        const auto sync = [&] (bool on) { return k ("Sync", 0, 1, on ? 1.0f : 0.0f, "sync", L::toggle); };
        std::vector<FxKind> v ((size_t) Fx::count); const auto set = [&] (Fx f, FxKind kind) { v[(size_t) f] = std::move (kind); };
        set (Fx::none, { "Empty", {}, {} });
        set (Fx::reverb, { "Reverb", { "Hall", "Plate", "Room", "Ambient", "Vintage", "Huge" }, { pc ("Size", 0.55f), k ("Decay", 0.2f, 20, 2.2f, "s", L::log), pc ("Damp", 0.4f), hz ("Low Cut", 20, 1000, 140), k ("Pre", 0, 0.25f, 0.012f, "s", L::square), pc ("Width", 1), pc ("Modulation", 0.3f), pc ("Diffusion", 0.7f) }, 0.25f });
        set (Fx::convolver, { "Convolver", { "Metal Tank", "Church", "Spring", "Tin Can", "Pipe", "Metal Plate", "Slow Swell", "Reverse" }, { k ("Length", 0.1f, 1, 1, "%"), k ("Pre", 0, 0.25f, 0, "s", L::square), hz ("Low Cut", 20, 1000, 90), hz ("High Cut", 500, 20000, 16000), pc ("Width", 1), k ("Tilt", -1, 1, 0, "%") }, 0.25f });
        set (Fx::delay, { "Delay", { "Stereo", "Ping Pong", "Tape", "Tap + Delay" }, { k ("Left", 0, 1, 8 / 15.0f, "time"), k ("Right", 0, 1, 8 / 15.0f, "time"), sync (true), k ("Feedback", 0, 1.05f, 0.35f, "%"), hz ("Low Cut", 20, 2000, 200), hz ("High Cut", 500, 20000, 7000), pc ("Wobble", 0), pc ("Width", 1) }, 0.25f });
        set (Fx::distortion, { "Distortion", { "Tube", "Soft Clip", "Hard Clip", "Wavefold", "Wrap", "Rectify", "Fuzz", "Bitcrush", "Downsample", "Overdrive", "Diode", "Half Rectify", "Crossover", "Third Harmonic", "Overflow" }, { db ("Drive", 0, 48, 12), k ("Bias", -1, 1, 0, "%"), hz ("Clean Low", 20, 1000, 20), hz ("High Cut", 200, 20000, 20000), pc ("Crush", 0.4f), k ("Pre Filter", -1, 1, 0, "sweep"), k ("Post Filter", -1, 1, 0, "sweep") }, 1 });
        set (Fx::compressor, { "Compressor", { "Single Band", "Multiband" }, { db ("Threshold", -60, 0, -20), k ("Ratio", 1, 20, 4, ":1", L::log), k ("Attack", 0.0001f, 0.2f, 0.008f, "s", L::log), k ("Release", 0.005f, 2, 0.12f, "s", L::log), db ("Gain", -12, 24, 0), pc ("Upward", 0), db ("Low", -12, 12, 0), db ("High", -12, 12, 0) }, 1 });
        set (Fx::chorus, { "Chorus", { "2 Voices", "4 Voices", "Ensemble" }, { rate (0.32f), sync (false), pc ("Depth", 0.4f), k ("Delay", 0.001f, 0.04f, 0.009f, "s", L::log), k ("Feedback", 0, 0.9f, 0, "%"), hz ("Low Cut", 20, 1000, 120), pc ("Width", 1) }, 0.5f });
        set (Fx::flanger, { "Flanger", { "Classic", "Through Zero" }, { rate (0.2f), sync (false), pc ("Depth", 0.6f), k ("Delay", 0.0002f, 0.01f, 0.0015f, "s", L::log), k ("Feedback", -0.95f, 0.95f, 0.5f, "%"), pc ("Width", 0.3f) }, 0.5f });
        set (Fx::phaser, { "Phaser", { "4 Stages", "8 Stages", "12 Stages" }, { rate (0.22f), sync (false), pc ("Depth", 0.6f), hz ("Center", 60, 8000, 700), k ("Feedback", -0.95f, 0.95f, 0.4f, "%"), pc ("Width", 0.3f) }, 0.5f, 1 });
        set (Fx::eq, { "EQ", { "Shelves", "Low Cut", "High Cut", "Both Cuts" }, { hz ("Low", 20, 2000, 120), db ("Low Gain", -18, 18, 0), hz ("Mid", 60, 12000, 900), db ("Mid Gain", -18, 18, 0), k ("Mid Q", 0.2f, 10, 0.8f, "q", L::log), hz ("High", 500, 18000, 6000), db ("High Gain", -18, 18, 0) }, 1 });
        set (Fx::filter, { "Filter", filterNames, { hz ("Cutoff", 20, 20000, 2000), pc ("Reso", 0.1f), pc ("Drive", 0), pc ("Shape", 0), k ("L/R", -24, 24, 0, "st") }, 1, 1 });
        set (Fx::shifter, { "Freq Shift", { "Up", "Up and Down", "Ring Mod" }, { k ("Shift", -2000, 2000, 0, "Hz", L::cube), k ("Fine", -10, 10, 0.4f, "Hz"), k ("Feedback", 0, 0.95f, 0, "%"), k ("Delay", 0.001f, 0.5f, 0.03f, "s", L::log) }, 0.5f });
        set (Fx::widener, { "Widener", {}, { k ("Voices", 1, 8, 4, "", L::linear, 1), k ("Detune", 0, 60, 14, "ct", L::square), k ("Delay", 0, 0.04f, 0.008f, "s"), pc ("Width", 1), hz ("Mono Below", 20, 500, 120) }, 0.5f });
        set (Fx::utility, { "Utility", { "Normal", "Flip Left", "Flip Right", "Swap Sides" }, { k ("Pan", -1, 1, 0, "pan"), k ("Width", 0, 2, 1, "%"), hz ("Mono Below", 20, 500, 20), hz ("Low Cut", 20, 2000, 20), hz ("High Cut", 200, 20000, 20000) }, 1 });
        set (Fx::splitTwo, { "Split Low / High", {}, { hz ("Frequency", 40, 8000, 200), db ("Low", -24, 12, 0), db ("High", -24, 12, 0) }, 1 });
        set (Fx::splitThree, { "Split Low / Mid / High", {}, { hz ("Low / Mid", 40, 1000, 160), hz ("Mid / High", 1000, 12000, 2500), db ("Low", -24, 12, 0), db ("Mid", -24, 12, 0), db ("High", -24, 12, 0) }, 1 });
        set (Fx::splitSides, { "Split Mid / Side", {}, { db ("Mid", -24, 12, 0), db ("Side", -24, 12, 0) }, 1 });
        return v;
    }();
    return all;
}
inline const FxKind& kindOf (Fx f) { return fxKinds()[(size_t) f]; }
inline const std::vector<std::string>& lanesOf (Fx split)
{
    static const std::vector<std::string> none { "All" }, two { "All", "Low", "High" }, three { "All", "Low", "Mid", "High" }, sides { "All", "Mid", "Side" };
    return split == Fx::splitTwo ? two : split == Fx::splitThree ? three : split == Fx::splitSides ? sides : none;
}

inline int divisionAt (float n) { return std::clamp ((int) std::lround (n * 15), 0, 15); }
/** Bouton à deux sens : à gauche un coupe-haut qui descend, à droite un coupe-bas qui monte. Neutre au milieu, là où un ancien projet a laissé ce bouton. */
inline float sweepOf (float v) { return v < 0 ? 18000 * std::exp2 (7.5f * v) : 25 * std::exp2 (8 * v); }
inline float freeTime (float n) { return 0.001f * std::exp2 (n * 10.965784f); }        // 1 ms à 2 s
inline float freeRate (float n) { return 0.02f * std::exp2 (n * 9.965784f); }          // 0,02 à 20 Hz
}
