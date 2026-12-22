#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

/** Tables d'ondes à bande limitée. Une table est une suite d'images d'un cycle, chacune déclinée en versions
    de moins en moins riches, une tous les demi-octaves : le lecteur prend celle qui ne replie pas. */
namespace shared
{
using Spectrum = std::vector<std::complex<double>>;

/** FFT sur place, taille puissance de 2. « sign » : -1 analyse, +1 synthèse (sans mise à l'échelle). */
inline void fft (Spectrum& a, int sign)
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
        const auto w = std::polar (1.0, sign * 2 * 3.14159265358979323846 / (double) len);
        std::vector<std::complex<double>> turn (len / 2, 1.0);
        for (size_t k = 1; k < turn.size(); ++k) turn[k] = turn[k - 1] * w;
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto u = a[i + k], v = a[i + k + len / 2] * turn[k];
                a[i + k] = u + v; a[i + k + len / 2] = u - v;
            }
    }
}

class Wavetable
{
public:
    static constexpr int size = 2048, harmonics = size / 2, levels = 20;

    /** « wave » donne l'échantillon i (0..2047) de l'image f. Chaque image est centrée et ramenée à la même crête. */
    template <typename Wave>
    Wavetable (int frameCount, Wave&& wave) : frames (frameCount)
    {
        size_t total = 0;
        for (int k = 0; k < levels; ++k)
        {
            auto& l = level[k];
            l.top = std::max (1, (int) std::floor (harmonics * std::pow (2.0, -0.5 * k)));
            l.length = 64;
            while (l.length < size && l.length < 16 * l.top) l.length *= 2;
            l.offset = total;
            total += (size_t) ((l.length + 2) * frames);
        }
        data.resize (total);

        Spectrum full ((size_t) size), part;
        for (int f = 0; f < frames; ++f)
        {
            for (int i = 0; i < size; ++i) full[(size_t) i] = wave (f, i);
            fft (full, -1);
            full[0] = 0;
            auto gain = 0.0;
            for (int k = 0; k < levels; ++k)
            {
                const auto& l = level[k];
                part.assign ((size_t) l.length, 0.0);
                const auto top = std::min (l.top, l.length / 2 - 1);
                for (int h = 1; h <= top; ++h)
                {
                    // Le haut de chaque version s'éteint en douceur, ce qui évite l'ondulation d'une coupure nette.
                    const auto edge = (double) h / top, fade = edge > 0.85 ? 0.5 + 0.5 * std::cos (3.14159265358979 * (edge - 0.85) / 0.15 * 0.8) : 1.0;
                    part[(size_t) h] = full[(size_t) h] * fade;
                    part[(size_t) (l.length - h)] = std::conj (part[(size_t) h]);
                }
                fft (part, 1);
                if (k == 0)
                {
                    auto peak = 1.0e-9;
                    for (const auto& v : part) peak = std::max (peak, std::abs (v.real()));
                    gain = 0.95 / peak;
                }
                auto* out = data.data() + l.offset + (size_t) (f * (l.length + 2));
                for (int i = 0; i < l.length; ++i) out[i] = (float) (part[(size_t) i].real() * gain);
                out[l.length] = out[0]; out[l.length + 1] = out[1]; // une phase arrondie à 1 reste lisible
            }
        }
    }

    int frameCount() const { return frames; }
    int lengthOf (int k) const { return level[k].length; }
    int topOf (int k) const { return level[k].top; }
    const float* frame (int k, int f) const { return data.data() + level[k].offset + (size_t) (f * (level[k].length + 2)); }

    /** Version la plus riche dont l'harmonique le plus haut reste sous « limit » cycles par échantillon. */
    static int levelFor (float cyclesPerSample, float limit = 0.54f)
    {
        const auto need = cyclesPerSample * (float) harmonics / limit;
        return need <= 1.0f ? 0 : std::min (levels - 1, (int) std::ceil (2.0f * std::log2 (need)));
    }

private:
    struct Level { size_t offset = 0; int length = 0, top = 0; };
    Level level[levels];
    int frames;
    std::vector<float> data;
};
}
