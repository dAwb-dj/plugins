#pragma once
#include <dsp/Wavetable.h>
#include <atomic>
#include <memory>
#include <mutex>
#include "Spec.h"

/** Les tables d'ondes de Limaille, toutes calculées par formule : rien n'est échantillonné ni repris d'ailleurs. */
namespace limaille
{
using shared::Wavetable;
constexpr int frameCount = 64, simpleShapes = 8;

namespace detail
{
constexpr double tau = 6.283185307179586;
/** Image décrite par ses harmoniques : amp (h) et phase (h). */
template <typename Amp, typename Phase>
inline std::vector<double> additive (int count, Amp&& amp, Phase&& phase)
{
    shared::Spectrum s ((size_t) Wavetable::size);
    for (int h = 1; h <= std::min (count, Wavetable::harmonics - 1); ++h)
    {
        const auto a = amp (h);
        if (std::abs (a) < 1.0e-7) continue;
        const auto c = 0.5 * a * std::polar (1.0, phase (h) - tau / 4);
        s[(size_t) h] = c; s[(size_t) (Wavetable::size - h)] = std::conj (c);
    }
    shared::fft (s, 1);
    std::vector<double> out (s.size());
    for (size_t i = 0; i < s.size(); ++i) out[i] = s[i].real();
    return out;
}
inline double saw (double v) { return 2 * (v - std::floor (v)) - 1; }
/** Hauteur qui descend pendant le cycle : la phase, en tours, calée pour finir juste sur zéro. « turns » tours en tout, serrés au début selon « bend ». */
inline double falling (double x, double turns, double bend) { return turns * (std::log1p (bend * x) / std::log1p (bend) - 1); }
/** Tirage fixe : la même table à chaque ouverture. */
inline double dice (int a, int b)
{
    auto x = (uint32_t) a * 374761393u + (uint32_t) b * 668265263u + 9176u;
    x = (x ^ (x >> 13)) * 1274126177u; x ^= x >> 16;
    return x / 4294967296.0;
}
inline double bump (double x, double centre, double width) { const auto d = (x - centre) / width; return std::exp (-0.5 * d * d); }

inline std::vector<double> frameOf (int table, double t)
{
    const auto zero = [] (int) { return 0.0; };
    const auto wave = [] (auto&& f) { std::vector<double> v ((size_t) Wavetable::size); for (size_t i = 0; i < v.size(); ++i) v[i] = f ((double) i / Wavetable::size); return v; };
    switch (table)
    {
        case 0: // Sine to Square : sinus, triangle, scie, carré, enchaînés
        {
            const auto at = t * 3; const auto step = std::min (2, (int) at); const auto mix = at - step;
            const auto shape = [] (int k, int h) { const auto odd = h % 2 == 1; switch (k) { case 0: return h == 1 ? 1.0 : 0.0; case 1: return odd ? ((h / 2) % 2 ? -1.0 : 1.0) / (h * h) : 0.0; case 2: return 0.64 / h; default: return odd ? 1.0 / h : 0.0; } };
            return additive (1023, [&] (int h) { return (1 - mix) * shape (step, h) + mix * shape (step + 1, h); }, zero);
        }
        case 1: // Saw Brightness : une scie dont l'aigu se découvre peu à peu, avec une crête d'écume
        {
            const auto edge = std::exp2 (0.5 + 8.5 * t);
            return additive (1023, [&] (int h) { const auto r = h / edge; return (1 + 1.8 * bump (std::log2 (r + 1e-9), 0, 0.35)) / (h * (1 + r * r * r * r)); }, zero);
        }
        case 2: // Harmonic Sweep : quelques côtes d'harmoniques impairs qui montent
            return additive (160, [&] (int h) { const auto c = 2 + 46 * t * t; auto a = h == 1 ? 0.8 : 0.0; for (int k = 0; k < 4; ++k) a += bump (h, c * (1 + 0.62 * k), 0.7 + 0.5 * k) / (1 + 0.6 * k); return h % 2 ? a : 0.18 * a; }, [] (int h) { return h * 0.37; });
        case 3: // Vowels : une bouche qui passe d'une voyelle sombre à une voyelle claire
        {
            const double first[] { 310, 480, 760, 560, 290 }, second[] { 780, 960, 1250, 1850, 2350 }, third[] { 2300, 2500, 2600, 2550, 3050 };
            const auto at = t * 4; const auto k = std::min (3, (int) at); const auto m = at - k;
            const auto mid = [&] (const double* f) { return f[k] + m * (f[k + 1] - f[k]); };
            const auto a = mid (first), b = mid (second), c = mid (third);
            return additive (90, [&] (int h) { const auto hz = 110.0 * h; return (0.06 + bump (hz, a, 95) + 0.62 * bump (hz, b, 130) + 0.34 * bump (hz, c, 200)) / std::pow (h, 0.35); }, [] (int h) { return 1.9 * std::sin (h * 0.8); });
        }
        case 4: // Bell : partiels écartés comme ceux d'une cloche, calés sur l'harmonique le plus proche
            return additive (400, [&] (int h) { auto a = h == 1 ? 0.7 : 0.0; for (int k = 1; k < 9; ++k) { const auto target = (int) std::lround (k * std::sqrt (1 + (0.4 + 2.6 * t) * k * k)); if (h == target) a += std::pow (0.72 - 0.1 * t, k); } return a; }, [] (int h) { return 0.9 * h; });
        case 5: // Folded Sine : un sinus replié de plus en plus fort
            return wave ([&] (double x) { return std::sin ((1 + 8.5 * t) * std::sin (tau * x) + 0.55 * t); });
        case 6: // Pulse Width : un créneau qui s'amincit
        {
            const auto w = 0.5 - 0.47 * t;
            return additive (1023, [&] (int h) { return std::sin (0.5 * tau * h * w) / h; }, [&] (int h) { return -0.5 * tau * h * w + tau / 4; });
        }
        case 7: // Comb Saw : une scie creusée par un peigne qui se resserre
            return additive (1023, [&] (int h) { const auto c = std::cos (0.5 * tau * h * (0.03 + 0.44 * t)); return (0.08 + c * c) / std::pow (h, 0.9); }, zero);
        case 8: // FM Growl : deux modulateurs de phase qui grondent sous la fondamentale
            return wave ([&] (double x) { const auto p = tau * x; return std::sin (p + 5.2 * t * std::sin (p + 1.7 * std::sin (2 * p) * t)) + 0.5 * t * std::sin (2 * p + 3.1 * t * std::sin (3 * p)); });
        case 9: // Organ : jeux d'orgue ajoutés un à un
        {
            const int pipes[] { 1, 3, 2, 4, 6, 8, 5, 12, 16, 10 };
            return additive (16, [&] (int h) { for (int k = 0; k < 10; ++k) if (pipes[k] == h) return std::clamp (1 + t * 9 - k, 0.0, 1.0) / std::sqrt (1.0 + k); return 0.0; }, zero);
        }
        case 10: // Bitcrushed Sine : un sinus réduit à de moins en moins de marches
        {
            const auto steps = std::exp2 (5.5 - 4.5 * t), hold = std::exp2 (7.0 - 4.0 * t);
            return wave ([&] (double x) { const auto q = (std::floor (x * hold) + 0.5) / hold; return std::round (std::sin (tau * q) * steps) / steps; });
        }
        case 11: // Random Harmonics : nuage d'harmoniques aux phases éparpillées
            return additive (220, [&] (int h) { const auto k = 0.5 + 0.5 * std::sin (tau * (dice (h, 1) + t * (1 + std::floor (3 * dice (h, 2))))); return k * k / std::pow (h, 0.75); }, [] (int h) { return tau * dice (h, 3); });
        case 12: // Noisy Digital : spectre accidenté qui s'épaissit
            return additive (700, [&] (int h) { const auto at = t * 7; const auto k = (int) at; const auto m = at - k; const auto r = (1 - m) * dice (h, 20 + k) + m * dice (h, 21 + k); return r * r * r / std::pow (h, 1.05 - 0.6 * t); }, [] (int h) { return tau * dice (h, 5); });
        case 13: // Reed : l'anche s'ouvre, les pairs entrent
            return additive (300, [&] (int h) { return (h % 2 ? 1.0 : t) * (1 + 2.2 * bump (h, 5 + 9 * t, 2.5)) / std::pow (h, 1.5 - 0.5 * t); }, [] (int h) { return h % 2 ? 0.0 : 0.6; });
        case 14: // FM Metal : modulation de phase à rapports entiers élevés
            return wave ([&] (double x) { const auto p = tau * x; return std::sin (p + (0.2 + 2.6 * t) * std::sin (7 * p + 1.3 * t * std::sin (11 * p))) + 0.35 * std::sin (3 * p + 2 * t * std::sin (5 * p)); });
        case 15: // Sync Saw : un cycle relu de plus en plus vite puis coupé net
        {
            const auto r = 1 + 7 * t;
            return wave ([&] (double x) { const auto p = x * r - std::floor (x * r); return (2 * p - 1) * (1 - 0.65 * x * t) + 0.3 * std::sin (tau * x); });
        }
        case 16: // 8-Bit Triangle : un triangle de 32 marches, qui perd ses niveaux un à un
        {
            const auto levels = std::round (std::exp2 (4 - 3 * t)); return wave ([&] (double x) { const auto q = (std::floor (x * 32) + 0.5) / 32, tri = q < 0.5 ? 4 * q - 1 : 3 - 4 * q; return std::round ((tri * 0.5 + 0.5) * (levels - 1)) / (levels - 1) * 2 - 1; });
        }
        case 18: return additive (1, [] (int) { return 1.0; }, zero); // Sine, puis Triangle, Saw et Square : exacts, à toute position, au même niveau que dans « Sine to Square »
        case 19: return additive (1023, [] (int h) { return h % 2 ? ((h / 2) % 2 ? -1.0 : 1.0) / (h * h) : 0.0; }, zero);
        case 20: return additive (1023, [] (int h) { return 0.64 / h; }, zero);
        case 21: return additive (1023, [] (int h) { return h % 2 ? 1.0 / h : 0.0; }, zero);
        case 22: return additive (1023, [&] (int h) { return (1 - t) * (h % 2 ? 0.8 * ((h / 2) % 2 ? -1.0 : 1.0) / (h * h) : 0.0) + t * 0.64 / h; }, zero); // Triangle to Saw
        case 23: return additive (1023, [&] (int h) { return (h % 2 ? 0.64 + 0.36 * t : 0.64 * (1 - t)) / h; }, zero); // Saw to Square
        case 24: return wave ([&] (double x) { const auto s = std::sin (tau * x); return s > 0 ? s : -s * (2 * t - 1); }); // Half Sine : du sinus au sinus redressé, en passant par la demi-onde
        case 25: { const auto push = 1 + 24 * t * t; return wave ([&] (double x) { return std::tanh (push * std::sin (tau * x)) / std::tanh (push); }); } // Rounded Square
        case 26: { const auto edge = std::exp2 (0.5 + 8.5 * t); return additive (1023, [&] (int h) { const auto r = h / edge; return h % 2 ? (1 + 1.2 * bump (std::log2 (r + 1e-9), 0, 0.35)) / (h * (1 + r * r * r * r)) : 0.0; }, zero); } // Filtered Square
        case 27: { const auto peak = std::exp2 (0.3 + 5.4 * t); return additive (1023, [&] (int h) { const auto r = h / peak; return (1 / (1 + r * r * r * r) + 5 * bump (std::log2 (r), 0, 0.16)) / std::pow (h, 0.9); }, zero); } // Resonant Saw
        case 28: return wave ([&] (double x) { return saw (x) + 0.9 * std::min (1.0, 2 * t) * saw (2 * x) + 0.8 * std::max (0.0, 2 * t - 1) * saw (4 * x); }); // Saw and Octave
        case 29: return wave ([&] (double x) { return (1 - 0.5 * t) * saw (2 * x) + t * saw (3 * x) + 0.35 * std::sin (tau * x); }); // Saw and Fifth : rapport 3 pour 2
        case 30: { const auto r = 1 + 7 * t; return wave ([&] (double x) { const auto p = x * r - std::floor (x * r); return (p < 0.5 ? 1.0 : -1.0) * (1 - 0.5 * x * t) + 0.3 * std::sin (tau * x); }); } // Sync Square
        case 31: { const auto r = 1 + 11 * t; return wave ([&] (double x) { return std::sin (tau * r * x) * (1 - 0.6 * x * t); }); } // Sync Sine
        case 32: return wave ([&] (double x) { return std::sin (tau * x + 4 * t * std::sin (tau * x)); }); // FM Soft
        case 33: return wave ([&] (double x) { return std::sin (tau * x + 5 * t * std::sin (2 * tau * x)); });
        case 34: return wave ([&] (double x) { return std::sin (tau * x + 5 * t * std::sin (3 * tau * x)); });
        case 35: return wave ([&] (double x) { return std::sin (tau * x + 4.5 * t * std::sin (5 * tau * x)); });
        case 36: { const auto knee = 0.5 - 0.48 * t; return wave ([&] (double x) { return -std::cos (tau * (x < knee ? 0.5 * x / knee : 0.5 + 0.5 * (x - knee) / (1 - knee))); }); } // Phase Distortion : d'un sinus à presque une scie
        case 37: { const auto r = 1 + 23 * t * t; return wave ([&] (double x) { return (1 - x) * (1 - std::cos (tau * r * x)) + 0.4 * std::sin (tau * x); }); } // Resonant Sine
        case 38: return additive (17, [&] (int h) { return std::max (0.0, 1 - std::abs (h - 1 - 15 * t)); }, zero); // Single Harmonic : un seul harmonique, du premier au seizième
        case 39: return additive (120, [&] (int h) { const auto c = std::exp2 (1 + 4.6 * t); return (0.05 + bump (h, c, 0.8 + 0.12 * c)) / std::pow (h, 0.2); }, [] (int h) { return 0.03 * h * h; }); // Formant Sweep
        case 40: // Choir : la voyelle s'ouvre, phases éparpillées comme plusieurs voix
            return additive (110, [&] (int h) { const auto hz = 130.0 * h; return (0.05 + bump (hz, 330 + 470 * t, 130) + 0.55 * bump (hz, 850 + 420 * t, 170) + 0.3 * bump (hz, 2700, 320)) / std::pow (h, 0.45); }, [] (int h) { return tau * dice (h, 9); });
        case 41: // Robot Voice : la même bouche, nourrie d'impulsions
            return additive (300, [&] (int h) { const auto hz = 90.0 * h; const auto a = 300 + 500 * std::sin (0.5 * tau * t), b = 2300 - 1450 * t; return 0.12 / std::sqrt (h) + bump (hz, a, 110) + 0.8 * bump (hz, b, 160) + 0.4 * bump (hz, 3100, 260); }, [] (int) { return tau / 4; });
        case 42: { const auto steps = std::exp2 (5.0 - 4.0 * t), hold = std::exp2 (7.0 - 4.0 * t); return wave ([&] (double x) { return std::round (saw ((std::floor (x * hold) + 0.5) / hold) * steps) / steps; }); } // Bitcrushed Saw
        // Falling : la hauteur chute pendant le cycle, comme une grosse caisse ou un zap en miniature.
        case 43: return wave ([&] (double x) { return std::min (1.0, 60 * x) * std::sin (tau * falling (x, 1.5 + 6.5 * t, 12 + 110 * t)); });
        case 44: return wave ([&] (double x) { return std::tanh (6 * std::min (1.0, 60 * x) * std::sin (tau * falling (x, 1.5 + 5 * t, 12 + 60 * t))); });
        case 45: return wave ([&] (double x) { return std::min (1.0, 60 * x) * saw (0.5 + falling (x, 1.5 + 5 * t, 12 + 60 * t)); });
        case 46: return wave ([&] (double x) { return std::min (1.0, 60 * (1 - x)) * std::sin (tau * falling (1 - x, 1.5 + 6.5 * t, 12 + 110 * t)); }); // Rising Sine
        case 47: // Simple Shapes : une forme de base par image, à choisir d'un cran de WT Pos : sinus, triangle, scie, scie et carré mêlés, carré, impulsions au quart, au huitième et au seizième
        {
            const auto k = (int) std::lround (t * (simpleShapes - 1));
            return k < 3 ? frameOf (18 + k, 0) : k == 3 ? frameOf (23, 0.5) : k == 4 ? frameOf (21, 0) : frameOf (6, (0.5 - std::exp2 (3 - k)) / 0.47);
        }
        case 48: { const auto width = 0.5 + 0.4375 * t; return wave ([&] (double x) { return x < width ? 1 - 0.35 * x / width : -1.0; }); } // Sloped Pulse : un créneau large dont le plateau s'affaisse, comme à la sortie d'une vieille console
        default: // 8-Bit Pulse : créneaux au huitième, au quart, à la moitié, puis scie et accord d'octaves sur seize niveaux
        {
            const auto at = t * 4; const auto k = std::min (3, (int) at); const auto m = at - k; const auto coarse = [] (double v) { return std::round ((v * 0.5 + 0.5) * 15) / 7.5 - 1; };
            const auto shape = [&] (int kind, double x) { const auto q = std::floor (x * 32) / 32; const auto saw = [] (double v) { return 2 * (v - std::floor (v)) - 1; }; switch (kind) { case 0: return x < 0.125 ? 1.75 : -0.25; case 1: return x < 0.25 ? 1.5 : -0.5; case 2: return x < 0.5 ? 1.0 : -1.0; case 3: return coarse (saw (q)); default: return coarse (0.5 * saw (q) + 0.3 * saw (2 * q) + 0.2 * saw (4 * q)); } };
            return wave ([&] (double x) { return (1 - m) * shape (k, x) + m * shape (k + 1, x); });
        }
    }
}
}

inline std::unique_ptr<Wavetable> buildTable (int which)
{
    const auto count = which >= 18 && which <= 21 ? 2 : which == 47 ? simpleShapes : frameCount; std::vector<double> held; auto heldFrame = -1; // les formes exactes n'ont pas de mouvement
    return std::make_unique<Wavetable> (count, [&] (int f, int i)
    { if (f != heldFrame) { held = detail::frameOf (which, count == 2 ? 0 : (double) f / (count - 1)); heldFrame = f; } return held[(size_t) i]; });
}
inline std::unique_ptr<Wavetable> buildSubTable()
{
    using detail::additive;
    std::vector<double> held; auto heldFrame = -1;
    return std::make_unique<Wavetable> ((int) subNames.size(), [&] (int f, int i)
    {
        if (f != heldFrame)
        {
            held = f == 4 ? detail::frameOf (6, 0.6) : f == 5 ? detail::frameOf (25, 0.4) : additive (f == 0 ? 1 : 1023, [f] (int h) { return f == 2 ? 1.0 / h : h % 2 == 0 ? 0.0 : f == 1 ? ((h / 2) % 2 ? -1.0 : 1.0) / (h * h) : 1.0 / h; }, [] (int) { return 0.0; });
            heldFrame = f;
        }
        return held[(size_t) i];
    });
}

/** Réserve commune à toutes les instances : une table n'est calculée qu'à sa première utilisation.
    « ready » ne bloque jamais, pour le thread audio ; « load » calcule, pour les autres. */
class TableStore
{
public:
    static TableStore& get() { static TableStore s; return s; }
    const Wavetable* ready (int i) const { return shown[(size_t) i].load (std::memory_order_acquire); }
    const Wavetable* subTable() const { return shown[tableNames.size()].load (std::memory_order_acquire); }
    const Wavetable* load (int i)
    {
        const std::lock_guard<std::mutex> lock (building);
        auto& own = tables[(size_t) i];
        if (own == nullptr) { own = i == (int) tableNames.size() ? buildSubTable() : buildTable (i); shown[(size_t) i].store (own.get(), std::memory_order_release); }
        return own.get();
    }
    void loadSub() { load ((int) tableNames.size()); }

private:
    static constexpr size_t total = 64; // de la place d'avance : les tables, puis celle du sub
    std::array<std::unique_ptr<Wavetable>, total> tables;
    std::array<std::atomic<const Wavetable*>, total> shown {};
    std::mutex building;
};
}
