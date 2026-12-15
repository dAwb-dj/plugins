#pragma once
#include "Parameters.h"
#include "Loudness.h"
#include <complex>
#include <vector>

namespace vernis
{
/** Extrait stéréo à analyser. */
struct Excerpt
{
    std::vector<float> left, right;
    double rate = 48000;
    size_t size() const { return left.size(); }
};

/** Zones de l'égaliseur, plus les médiums qui servent de repère. */
enum Zone { lows, mud, mids, presence, air, numZones };
inline constexpr std::array<std::array<double, 2>, numZones> zoneHz {{ { 50, 120 }, { 200, 450 }, { 600, 2000 }, { 2500, 6000 }, { 8000, 14000 } }};

/** Ce que l'analyse retient d'un morceau. */
struct Portrait
{
    std::array<float, numZones> tone {};            // niveau moyen de chaque zone, en dB
    float rumble = -60;                             // 20-32 Hz par rapport aux graves
    float sideLow = -60, sideMid = -60, sideHigh = -60; // côtés par rapport au centre, en dB
    float lufs = silence, peakToLoudness = 12;
    bool valid = false;
};

/** Transformée de Fourier en place, taille puissance de deux. */
inline void fourier (std::vector<std::complex<float>>& a)
{
    const auto n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        auto bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        std::vector<std::complex<float>> turn (len / 2);
        for (size_t k = 0; k < turn.size(); ++k) turn[k] = std::polar (1.0f, (float) (-2 * pi * (double) k / (double) len));
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * turn[k];
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
            }
    }
}

inline Portrait paint (const Excerpt& x)
{
    Portrait p;
    const size_t size = x.rate > 70000 ? 8192 : 4096;
    if (x.size() < size * 8) return p;

    LoudnessMeter meter; meter.prepare (x.rate);
    TruePeak truePeak;
    float peak = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        meter.process (x.left[i], x.right[i]);
        const float f[2] { x.left[i], x.right[i] };
        peak = std::max (peak, truePeak.process (f));
    }
    p.lufs = meter.integrated();
    if (p.lufs <= -60) return p;
    p.peakToLoudness = toDb (peak) - p.lufs;

    // Centre et côtés passent dans la même transformée : parties réelle et imaginaire.
    std::vector<std::complex<float>> work (size);
    std::vector<double> centre (size / 2), centrePower (size / 2), sidePower (size / 2);
    for (size_t start = 0; start + size <= x.size(); start += size / 2)
    {
        for (size_t i = 0; i < size; ++i)
        {
            const auto w = (float) (0.5 - 0.5 * std::cos (2 * pi * (double) i / (double) size));
            const auto l = x.left[start + i], r = x.right[start + i];
            work[i] = { w * 0.5f * (l + r), w * 0.5f * (l - r) };
        }
        fourier (work);
        for (size_t k = 1; k < size / 2; ++k)
        {
            const auto a = work[k], b = std::conj (work[size - k]);
            const auto m = std::norm (0.5f * (a + b)), s = std::norm (0.5f * (a - b));
            centre[k] += std::sqrt (m + s); centrePower[k] += m; sidePower[k] += s;
        }
    }

    const auto bin = [&] (double hz) { return std::clamp ((size_t) std::lround (hz * (double) size / x.rate), (size_t) 1, size / 2 - 1); };
    // Moyenne en dB sur une échelle de fréquences logarithmique, comme l'oreille répartit les zones.
    const auto level = [&] (double from, double to)
    {
        double sum = 0; constexpr int points = 24;
        for (int i = 0; i < points; ++i)
        {
            const auto low = from * std::pow (to / from, (double) i / points), high = from * std::pow (to / from, (i + 1.0) / points);
            double v = 0; const auto a = bin (low), b = std::max (a, bin (high));
            for (auto k = a; k <= b; ++k) v += centre[k];
            sum += 20 * std::log10 (v / (double) (b - a + 1) + 1.0e-9);
        }
        return (float) (sum / points);
    };
    const auto side = [&] (double from, double to)
    {
        double m = 1.0e-12, s = 1.0e-12;
        for (auto k = bin (from); k <= bin (to); ++k) { m += centrePower[k]; s += sidePower[k]; }
        return std::max (-60.0f, (float) (10 * std::log10 (s / m)));
    };
    for (size_t z = 0; z < numZones; ++z) p.tone[z] = level (zoneHz[z][0], zoneHz[z][1]);
    p.rumble = level (20, 32) - p.tone[lows];
    p.sideLow = side (30, 120); p.sideMid = side (250, 2500); p.sideHigh = side (3000, 12000);
    p.valid = true;
    return p;
}

/** Repère des écarts de timbre : surtout les médiums. */
inline float anchorOf (const std::array<float, numZones>& tone) { return (tone[mud] + 2 * tone[mids] + tone[presence]) / 4; }

/** Équilibre de 450 titres du commerce (électro, pop, rap, variété), mesuré par `paint` sur leur passage le plus fort,
    par rapport à `anchorOf`. Entre `low` et `high` se trouvent 70 % des titres : rien à corriger dans cette plage. */
struct ToneRange { float low, usual, high; };
inline constexpr std::array<ToneRange, numZones> commercialTone {{ { 11.9f, 17.4f, 21.9f }, { 3.5f, 6.5f, 9.6f }, { -0.5f, 0.6f, 1.7f }, { -10.1f, -7.5f, -5.4f }, { -19.8f, -14.9f, -11.7f } }};

/** Ce que vise le réglage auto dans un mode : timbre et largeur habituels (passage fort), et la dynamique la plus serrée admise.
    Standard : 450 titres, tous genres. Pop : 47 titres pop et EDM des années 2010 à aujourd'hui (Guetta, Avicii, Zedd, Rihanna, Lady Gaga…). */
struct Profile
{
    std::array<ToneRange, numZones> tone;
    ToneRange sideMid, sideHigh;      // côtés par rapport au centre, en dB
    float tightestPlr;                // crête vraie moins volume du passage fort, jamais en dessous
};

inline const Profile& profileOf (int mode)
{
    static const Profile standard { commercialTone, { -10.2f, -6.0f, -2.8f }, { -10.0f, -5.6f, -2.0f }, 5.8f };
    static const Profile pop { {{ { 13.1f, 16.6f, 19.6f }, { 2.9f, 4.6f, 7.0f }, { 0.0f, 1.1f, 1.7f }, { -7.7f, -6.3f, -4.9f }, { -17.4f, -13.1f, -11.0f } }},
                               { -7.5f, -4.8f, -1.8f }, { -7.0f, -4.0f, -1.3f }, 5.3f };
    // Rap : 363 titres d'une playlist de rap US et UK, rangés par artiste.
    static const Profile trap { {{ { 15.6f, 19.8f, 23.7f }, { 6.2f, 8.6f, 11.2f }, { -0.7f, 0.5f, 1.4f }, { -11.7f, -9.6f, -7.5f }, { -22.0f, -17.1f, -12.9f } }},
        { -13.9f, -9.4f, -5.7f }, { -19.8f, -12.7f, -7.6f }, 6.4f }; // 186 titres : Travis Scott, Drake, 21 Savage, Future, Kendrick Lamar…
    static const Profile rage { {{ { 15.2f, 18.7f, 21.9f }, { 6.5f, 8.1f, 10.2f }, { -0.4f, 0.5f, 1.8f }, { -10.8f, -9.2f, -7.9f }, { -18.0f, -15.2f, -12.4f } }},
        { -15.1f, -10.4f, -6.1f }, { -18.7f, -13.5f, -9.2f }, 6.7f }; // 86 titres : Playboi Carti, Yeat, Lil Uzi Vert, Ken Carson…
    static const Profile drill { {{ { 18.4f, 21.0f, 23.2f }, { 7.5f, 9.0f, 11.0f }, { -0.3f, 0.8f, 1.5f }, { -12.0f, -10.4f, -8.4f }, { -19.1f, -16.1f, -12.9f } }},
        { -17.7f, -10.8f, -6.8f }, { -21.8f, -13.3f, -8.2f }, 7.4f }; // 37 titres : Nemzzz, Kairo Keyz, ONEFOUR, Central Cee…
    static const Profile rnb { {{ { 15.2f, 18.7f, 23.5f }, { 6.9f, 9.2f, 12.4f }, { -0.5f, 0.5f, 1.7f }, { -12.4f, -10.0f, -8.5f }, { -23.1f, -18.6f, -13.8f } }},
        { -10.3f, -6.2f, -4.1f }, { -12.8f, -8.7f, -5.0f }, 6.3f }; // 54 titres : The Weeknd, Bryson Tiller, SZA, Steve Lacy…
    // Electro : 357 titres de entrainement_edm et des dossiers électro de la bibliothèque DJ.
    static const Profile com { {{ { 11.1f, 16.3f, 18.5f }, { 3.3f, 5.4f, 6.9f }, { 0.2f, 0.8f, 1.8f }, { -8.9f, -7.0f, -5.5f }, { -17.2f, -14.0f, -11.6f } }},
        { -7.5f, -5.0f, -2.8f }, { -7.6f, -4.8f, -2.8f }, 5.6f }; // 98 titres : David Guetta, Avicii, Calvin Harris, Kygo…
    static const Profile mainstage { {{ { 12.5f, 16.4f, 20.0f }, { 2.8f, 4.6f, 6.4f }, { 0.0f, 0.9f, 1.6f }, { -8.1f, -6.2f, -5.1f }, { -15.2f, -13.1f, -11.0f } }},
        { -6.8f, -4.1f, -2.3f }, { -6.2f, -3.0f, -1.3f }, 5.1f }; // 81 titres : Martin Garrix, Swedish House Mafia, Alesso, big room…
    static const Profile house { {{ { 16.1f, 19.0f, 22.2f }, { 5.0f, 7.1f, 9.5f }, { -0.8f, 0.0f, 0.9f }, { -9.3f, -7.3f, -5.2f }, { -16.7f, -13.5f, -11.3f } }},
        { -9.7f, -6.3f, -2.7f }, { -9.9f, -5.9f, -2.8f }, 6.5f }; // 99 titres : HUGEL, FISHER, Disclosure, tech house, nu disco…
    static const Profile techno { {{ { 16.8f, 21.1f, 25.8f }, { 4.6f, 7.1f, 10.5f }, { -1.1f, 0.2f, 1.4f }, { -10.1f, -7.6f, -5.9f }, { -18.1f, -14.7f, -11.7f } }},
        { -9.2f, -6.4f, -3.1f }, { -9.2f, -5.8f, -2.1f }, 5.6f }; // 79 titres : Paul Kalkbrenner, Moderat, deep et melodic, techno…
    static const Profile* all[] { &standard, &pop, &trap, &rage, &drill, &rnb, &com, &mainstage, &house, &techno };
    return *all[std::clamp (mode, 0, numModes - 1)];
}
}
