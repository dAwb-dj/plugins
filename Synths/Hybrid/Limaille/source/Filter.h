#pragma once
#include <dsp/Simd.h>
#include "Oscillator.h"

namespace limaille
{
/** Filtre stéréo d'une voix. Les coefficients glissent sur chaque morceau, les balayages restent lisses. */
class VoiceFilter
{
public:
    void prepare (float sampleRate) { rate = sampleRate; line.assign ((size_t) (rate / 20.0f) + 8, f2 (0.0f)); reset(); }
    void reset() { for (auto& s : z) s = f2 (0.0f); fresh = true; if (last == FilterType::comb || last == FilterType::combMinus || last == FilterType::flanger) std::fill (line.begin(), line.end(), f2 (0.0f)); at = 0; }

    /** Traite left/right sur place. « hz » : coupure finale, suivi de clavier compris. */
    void process (const float* p, float centre, int n, float* left, float* right)
    {
        const auto type = (FilterType) (int) p[filter::type];
        if (type != last) { last = type; reset(); }
        const auto apart = p[filter::split] == 0 ? 1.0f : std::exp2 (p[filter::split] / 24.0f);
        const auto limit = [this] (float v) { return std::clamp (v, 16.0f, rate * 0.45f); };
        const f2 hz { limit (centre / apart), limit (centre * apart) };
        f2 x[chunk], dry[chunk];
        for (int s = 0; s < n; ++s) x[s] = dry[s] = f2 { left[s], right[s] };
        if (p[filter::drive] > 0.001f)
        {
            const auto push = 1 + 9 * p[filter::drive] * p[filter::drive]; const auto in = f2 (push), back = f2 (1 / std::sqrt (push));
            for (int s = 0; s < n; ++s) x[s] = back * soften (in * x[s]);
        }
        const auto res = std::clamp (p[filter::res], 0.0f, 1.0f), shape = p[filter::shape];
        const auto g = slope (hz);
        switch (type)
        {
            // « Shape » : seconde cellule décalée vers le haut, pour des pentes plus étagées.
            case FilterType::low12: cell (0, g, damping (res), n, x, 0, 0, 1); break;
            case FilterType::high12: cell (0, g, damping (res), n, x, 1, -damping (res), -1); break;
            case FilterType::band12: cell (0, g, damping (res), n, x, 0, std::sqrt (2 * damping (res)), 0); break;
            case FilterType::notch: cell (0, g, damping (res), n, x, 1, -damping (res), 0); break;
            case FilterType::peak: cell (0, g, 0.4f + 0.6f * (1 - res), n, x, 1, 4 * res, 0); break;
            case FilterType::low24: cell (0, g, 1.6f - 0.6f * res, n, x, 0, 0, 1); cell (1, offset (g, shape), damping (res), n, x, 0, 0, 1); break;
            case FilterType::high24: cell (0, g, 1.6f - 0.6f * res, n, x, 1, -(1.6f - 0.6f * res), -1); cell (1, g / f2 (1 + 3 * shape), damping (res), n, x, 1, -damping (res), -1); break;
            case FilterType::band24: cell (0, g, damping (res), n, x, 0, std::sqrt (2 * damping (res)), 0); cell (1, offset (g, shape), damping (res), n, x, 0, std::sqrt (2 * damping (res)), 0); break;
            case FilterType::ladder: ladder (g, 4.1f * res, 1 + 3 * shape, n, x, 4); break;
            case FilterType::ladder6: ladder (g, 4.1f * res, 1 + 3 * shape, n, x, 1); break;
            case FilterType::ladder12: ladder (g, 4.1f * res, 1 + 3 * shape, n, x, 2); break;
            case FilterType::ladder18: ladder (g, 4.1f * res, 1 + 3 * shape, n, x, 3); break;
            // Un pôle n'a pas de résonance : une cellule posée sur la coupure la lui donne.
            case FilterType::low6: pole (g, n, x, false); cell (1, g, 1.2f - 0.9f * res, n, x, 1, 3 * res, 0); break;
            case FilterType::high6: pole (g, n, x, true); cell (1, g, 1.2f - 0.9f * res, n, x, 1, 3 * res, 0); break;
            case FilterType::low18: pole (g, n, x, false); cell (1, offset (g, shape), damping (res), n, x, 0, 0, 1); break;
            case FilterType::high18: pole (g, n, x, true); cell (1, g / f2 (1 + 3 * shape), damping (res), n, x, 1, -damping (res), -1); break;
            case FilterType::low36: cell (0, g, 1.93f, n, x, 0, 0, 1); cell (1, offset (g, 0.5f * shape), 1.41f, n, x, 0, 0, 1); cell (2, offset (g, shape), damping (res), n, x, 0, 0, 1); break;
            case FilterType::high36: cell (0, g, 1.93f, n, x, 1, -1.93f, -1); cell (1, g / f2 (1 + 1.5f * shape), 1.41f, n, x, 1, -1.41f, -1); cell (2, g / f2 (1 + 3 * shape), damping (res), n, x, 1, -damping (res), -1); break;
            case FilterType::notch24: cell (0, g, damping (res), n, x, 1, -damping (res), 0); cell (1, offset (g, 0.2f + shape), damping (res), n, x, 1, -damping (res), 0); break;
            case FilterType::morph: { const auto k = damping (res), a = std::max (0.0f, 1 - 2 * shape), b = 1 - std::abs (2 * shape - 1), c = std::max (0.0f, 2 * shape - 1); cell (0, g, k, n, x, c, b * std::sqrt (2 * k) - c * k, a - c); break; }
            case FilterType::phaser: phaser (g, 0.85f * res, shape, n, x); break;
            case FilterType::reducer: reducer (hz, res, n, x); break;
            case FilterType::comb: comb (f2 (rate) / hz, res, shape, n, x, 1, false); break;
            case FilterType::combMinus: comb (f2 (rate) / hz, res, shape, n, x, -1, false); break;
            case FilterType::flanger: comb (f2 (rate) / hz, res, shape, n, x, 1, true); break;
            case FilterType::vowel: vowel (hz, res, shape, n, x); break;
        }
        fresh = false;
        const auto mix = p[filter::mix], level = p[filter::level];
        const auto wet = f2 (mix * level), thru = f2 ((1 - mix) * level);
        for (int s = 0; s < n; ++s) { const auto y = wet * x[s] + thru * dry[s]; left[s] = y.x; right[s] = y.y; }
    }

private:
    static float damping (float res) { return 2.0f * (1 - res) * (1 - res) + 0.04f; }
    static f2 offset (f2 g, float shape) { const auto k = 1 + 3 * shape; return { std::min (g.x * k, 6.0f), std::min (g.y * k, 6.0f) }; }
    f2 slope (f2 hz) const { const auto l = std::tan (3.14159265f * hz.x / rate); return { l, hz.y == hz.x ? l : std::tan (3.14159265f * hz.y / rate) }; }

    /** Cellule à variable d'état (forme trapézoïdale). Sortie = m0 entrée + m1 bande + m2 bas. */
    void cell (int c, f2 g, float k, int n, f2* x, float m0, float m1, float m2)
    {
        const auto a1 = f2 (1.0f) / (f2 (1.0f) + g * (g + f2 (k))); const f2 target[3] { a1, g * a1, g * g * a1 };
        auto* now = coef[c];
        if (fresh) for (int i = 0; i < 3; ++i) now[i] = target[i];
        const auto step = f2 (1 / (float) n); f2 d[3]; for (int i = 0; i < 3; ++i) d[i] = (target[i] - now[i]) * step;
        auto s1 = z[2 * c], s2 = z[2 * c + 1];
        for (int s = 0; s < n; ++s)
        {
            for (int i = 0; i < 3; ++i) now[i] += d[i];
            const auto v3 = x[s] - s2, v1 = now[0] * s1 + now[1] * v3, v2 = s2 + now[1] * s1 + now[2] * v3;
            s1 = f2 (2.0f) * v1 - s1; s2 = f2 (2.0f) * v2 - s2;
            x[s] = m0 * x[s] + m1 * v1 + m2 * v2;
        }
        z[2 * c] = s1; z[2 * c + 1] = s2;
        for (int i = 0; i < 3; ++i) now[i] = target[i];
    }

    /** Quatre pôles en cascade, réaction saturée : la résonance chante sans exploser. « taps » : sortie prise après 1 à 4 pôles. */
    void ladder (f2 g, float k, float push, int n, f2* x, int taps)
    {
        const auto one = f2 (1.0f), G = g / (one + g); auto* now = coef[0];
        if (fresh) { now[0] = G; now[1] = f2 (k); }
        const auto step = f2 (1 / (float) n), dG = (G - now[0]) * step, dk = (f2 (k) - now[1]) * step;
        const auto in = f2 (push * (1 + 0.5f * k)), out = f2 (1 / push);
        for (int s = 0; s < n; ++s)
        {
            now[0] += dG; now[1] += dk;
            const auto h = now[0], r = one - h, h2 = h * h;
            const auto held = r * (h2 * h * z[0] + h2 * z[1] + h * z[2] + z[3]);
            auto u = soften ((in * x[s] - now[1] * held) / (one + now[1] * h2 * h2));
            auto y = u; for (int i = 0; i < 4; ++i) { const auto v = h * (u - z[i]); u = v + z[i]; z[i] = u + v; if (i < taps) y = u; }
            x[s] = out * y;
        }
        now[0] = G; now[1] = f2 (k);
    }

    /** Un seul pôle, grave ou aigu. */
    void pole (f2 g, int n, f2* x, bool high)
    {
        const auto G = g / (f2 (1.0f) + g); auto* now = coef[0]; if (fresh) now[0] = G; const auto d = (G - now[0]) * f2 (1 / (float) n);
        for (int s = 0; s < n; ++s) { now[0] += d; const auto v = now[0] * (x[s] - z[0]), low = v + z[0]; z[0] = low + v; x[s] = high ? x[s] - low : low; }
        now[0] = G;
    }

    /** Six passe-tout du premier ordre ajoutés au son direct : trois creux qui suivent la coupure. « Shape » les écarte. */
    void phaser (f2 g, float feed, float shape, int n, f2* x)
    {
        const auto wide = std::exp2 (1.5f * shape); const f2 near = g / f2 (wide), far = g * f2 (wide); const f2 goal[3] { near / (f2 (1.0f) + near), g / (f2 (1.0f) + g), far / (f2 (1.0f) + far) };
        auto* now = coef[0]; if (fresh) for (int i = 0; i < 3; ++i) now[i] = goal[i]; f2 d[3]; for (int i = 0; i < 3; ++i) d[i] = (goal[i] - now[i]) * f2 (1 / (float) n);
        const auto back = f2 (feed), norm = f2 (0.5f * (1 - 0.5f * feed));
        for (int s = 0; s < n; ++s)
        {
            for (int i = 0; i < 3; ++i) now[i] += d[i];
            auto u = x[s] + back * z[6]; for (int i = 0; i < 6; ++i) { const auto v = now[i / 2] * (u - z[i]), low = v + z[i]; z[i] = low + v; u = f2 (2.0f) * low - u; }
            z[6] = u; x[s] = norm * (x[s] + u);
        }
        for (int i = 0; i < 3; ++i) now[i] = goal[i];
    }

    /** Le son relu à une cadence plus basse, deux fois la coupure ; la résonance retire des niveaux. */
    void reducer (f2 hz, float res, int n, f2* x)
    {
        const auto step = f2 (2 / rate) * hz; const auto grid = std::exp2 (14 - 12 * res), back = 1 / grid;
        for (int s = 0; s < n; ++s)
        {
            z[1] += step; for (int c = 0; c < 2; ++c) if (z[1][c] >= 1) { z[1][c] -= 1; z[0][c] = std::round (x[s][c] * grid) * back; }
            x[s] = z[0];
        }
    }

    /** Peigne accordé sur la coupure ; « Shape » assombrit la réaction, « sign » l'inverse, et « both » ajoute le retard au son direct (flanger). */
    void comb (f2 delay, float res, float shape, int n, f2* x, float sign, bool both)
    {
        const auto size = (int) line.size(); for (int c = 0; c < 2; ++c) delay[c] = std::clamp (delay[c], 2.0f, (float) size - 4);
        auto* now = coef[0]; if (fresh) now[0] = delay;
        const auto d = (delay - now[0]) * f2 (1 / (float) n); const auto feed = f2 (sign * (both ? 0.9f * res : 0.985f * std::sqrt (res))), dark = f2 (1 - 0.9f * shape), norm = f2 (1 - 0.45f * res);
        for (int s = 0; s < n; ++s)
        {
            now[0] += d;
            auto back = f2 (0.0f);
            for (int c = 0; c < 2; ++c)
            {
                const auto whole = (int) now[0][c]; const auto f = now[0][c] - (float) whole;
                auto i = at - whole; if (i < 0) i += size;
                const auto a = line[(size_t) i][c], b = line[(size_t) (i == 0 ? size - 1 : i - 1)][c];
                back[c] = a + f * (b - a);
            }
            z[0] += dark * (back - z[0]);
            const auto y = x[s] + feed * z[0];
            line[(size_t) at] = y; at = at + 1 == size ? 0 : at + 1;
            x[s] = both ? f2 (0.6f) * norm * (x[s] + z[0]) : norm * y;
        }
        now[0] = delay;
    }

    /** Trois bandes de voix ; « Shape » change la voyelle, la coupure change la taille de la bouche. */
    void vowel (f2 hz, float res, float shape, int n, f2* x)
    {
        static constexpr float bands[5][3] { { 320, 800, 2400 }, { 500, 1000, 2500 }, { 750, 1300, 2600 }, { 500, 1850, 2500 }, { 300, 2300, 3000 } };
        const auto pos = shape * 4; const auto i = std::min (3, (int) pos); const auto m = pos - (float) i, k = 0.35f - 0.29f * res;
        f2 out[chunk]; for (int s = 0; s < n; ++s) out[s] = f2 (0.0f);
        for (int b = 0; b < 3; ++b)
        {
            f2 y[chunk]; for (int s = 0; s < n; ++s) y[s] = x[s];
            const auto f = bands[i][b] + m * (bands[i + 1][b] - bands[i][b]);
            const auto sized = [&] (float v) { return std::min (f * std::clamp (v / 1000, 0.25f, 4.0f), rate * 0.45f); };
            cell (b, slope ({ sized (hz.x), sized (hz.y) }), k, n, y, 0, k, 0);
            const auto g = f2 (b == 0 ? 1.6f : b == 1 ? 1.2f : 0.8f);
            for (int s = 0; s < n; ++s) out[s] += g * y[s];
        }
        for (int s = 0; s < n; ++s) x[s] = out[s];
    }

    float rate = 48000;
    f2 coef[3][3] {}, z[7] {};
    std::vector<f2> line; int at = 0;
    FilterType last = FilterType::low24; bool fresh = true;
};
}
