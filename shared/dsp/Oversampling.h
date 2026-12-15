#pragma once
#include "Filters.h"
#include <cstring>

namespace shared
{
/** Suréchantillonnage x4 à phase linéaire (sinus cardinal, fenêtre de Kaiser). */
inline constexpr int factor = 4, taps = 48;
inline constexpr int interpolatorDelay = taps / 2; // en échantillons, pour chaque sens

/** Quatre flottants traités d'un coup par le processeur (un registre NEON ou SSE). */
typedef float Quad __attribute__ ((vector_size (16)));
static_assert (factor == 4, "un Quad porte exactement les quatre phases");

inline Quad toQuad (const std::array<float, factor>& a) { Quad q; std::memcpy (&q, a.data(), sizeof q); return q; }
inline std::array<float, factor> fromQuad (Quad q) { std::array<float, factor> a; std::memcpy (a.data(), &q, sizeof q); return a; }

/** Le filtre, rangé pour que chaque multiplication du processeur serve aux quatre phases à la fois. */
struct Kernel
{
    std::array<Quad, taps> up {};       // up[j][p] : coefficient j de la phase p
    std::array<Quad, taps + 1> down {}; // down[m][k] : coefficient de l'échantillon k du bloc d'il y a m blocs

    static const Kernel& get() { static const Kernel k; return k; }

private:
    static double bessel (double x)
    {
        double sum = 1, term = 1;
        for (int i = 1; i < 40; ++i) { term *= (x / (2 * i)) * (x / (2 * i)); sum += term; }
        return sum;
    }

    Kernel()
    {
        constexpr int half = taps * factor / 2;
        std::array<float, taps * factor> whole {}; // le filtre complet, à la cadence haute
        for (int p = 0; p < factor; ++p)
        {
            double sum = 0;
            std::array<double, taps> h {};
            for (int j = 0; j < taps; ++j)
            {
                const auto i = factor * j + p - half;
                const auto t = (double) i / factor, u = (double) i / half;
                h[(size_t) j] = (i == 0 ? 1.0 : std::sin (pi * t) / (pi * t)) * bessel (8.0 * std::sqrt (std::max (0.0, 1 - u * u))) / bessel (8.0);
                sum += h[(size_t) j];
            }
            for (int j = 0; j < taps; ++j)
            {
                up[(size_t) j][p] = (float) (h[(size_t) j] / sum);
                whole[(size_t) (factor * j + p)] = (float) (h[(size_t) j] / sum / factor);
            }
        }
        // Le bloc d'il y a m blocs arrive avec le premier échantillon en tête : l'échantillon k
        // est à factor * m - k échantillons du plus récent qui compte, pris au même retard qu'avant.
        for (int m = 0; m <= taps; ++m)
            for (int k = 0; k < factor; ++k)
            {
                const auto n = factor * m - k;
                down[(size_t) m][k] = n >= 0 && n < taps * factor ? whole[(size_t) n] : 0.0f;
            }
    }
};

/** Suréchantillonne : chaque échantillon d'entrée devient quatre. Huit sommes en parallèle
    pour que le processeur n'attende jamais le résultat de la précédente. */
class Upsampler
{
public:
    void reset() { line = {}; at = 0; }
    std::array<float, factor> process (float x)
    {
        at = (at + taps - 1) % taps;
        line[(size_t) at] = line[(size_t) (at + taps)] = x;
        const auto& c = Kernel::get().up;
        const auto* v = line.data() + at;
        Quad sum[8] {};
        for (int j = 0; j < taps; j += 8)
            for (int k = 0; k < 8; ++k) sum[k] += c[(size_t) (j + k)] * v[j + k];
        return fromQuad (((sum[0] + sum[1]) + (sum[2] + sum[3])) + ((sum[4] + sum[5]) + (sum[6] + sum[7])));
    }

private:
    std::array<float, taps * 2> line {};
    int at = 0;
};

/** Redescend à la cadence d'origine : quatre échantillons en entrée, un en sortie. */
class Downsampler
{
public:
    void reset() { line = {}; at = 0; }
    float process (const std::array<float, factor>& in)
    {
        at = (at + size - 1) % size;
        line[(size_t) at] = line[(size_t) (at + size)] = toQuad (in);
        const auto& c = Kernel::get().down;
        const auto* v = line.data() + at;
        Quad sum[7] {};
        for (int m = 0; m < size; m += 7)
            for (int k = 0; k < 7; ++k) sum[k] += c[(size_t) (m + k)] * v[m + k];
        const auto all = ((sum[0] + sum[1]) + (sum[2] + sum[3])) + ((sum[4] + sum[5]) + sum[6]);
        return (all[0] + all[1]) + (all[2] + all[3]);
    }

private:
    static constexpr int size = taps + 1;
    static_assert (size % 7 == 0, "la boucle avance de sept blocs");
    std::array<Quad, size * 2> line {};
    int at = 0;
};

/** Plus haute valeur entre deux échantillons : la crête vraie, en retard de interpolatorDelay.
    Le sommet est affiné par une parabole, car même à x4 il tombe souvent entre deux points. */
class TruePeak
{
public:
    void reset() { for (auto& c : channels) c = {}; }
    float process (const float* frame)
    {
        float peak = 0;
        for (size_t c = 0; c < channels.size(); ++c)
        {
            auto& s = channels[c];
            for (const auto signedValue : s.interpolator.process (frame[c]))
            {
                const auto v = std::abs (signedValue);
                peak = std::max (peak, v);
                const auto bend = 2 * s.last - s.before - v;
                if (s.last > s.before && s.last >= v && bend > 0)
                    peak = std::max (peak, s.last + (s.before - v) * (s.before - v) / (8 * bend));
                s.before = s.last; s.last = v;
            }
        }
        return peak;
    }

private:
    struct Channel { Upsampler interpolator; float last = 0, before = 0; };
    std::array<Channel, 2> channels;
};
}
