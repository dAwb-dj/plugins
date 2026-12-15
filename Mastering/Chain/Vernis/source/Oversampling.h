#pragma once
#include "Filters.h"

namespace vernis
{
/** Suréchantillonnage x4 à phase linéaire (sinus cardinal, fenêtre de Kaiser). */
inline constexpr int factor = 4, taps = 48;
inline constexpr int interpolatorDelay = taps / 2; // en échantillons, pour chaque sens

struct Kernel
{
    std::array<std::array<float, taps>, factor> phases {}; // montée
    std::array<float, taps * factor> whole {};             // descente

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
                phases[(size_t) p][(size_t) j] = (float) (h[(size_t) j] / sum);
                whole[(size_t) (factor * j + p)] = (float) (h[(size_t) j] / sum / factor);
            }
        }
    }
};

/** Produit scalaire en huit voies, que le compilateur vectorise. */
inline float dot (const float* a, const float* b, int n)
{
    float lanes[8] {};
    for (int i = 0; i < n; i += 8)
        for (int k = 0; k < 8; ++k) lanes[k] += a[i + k] * b[i + k];
    return lanes[0] + lanes[1] + lanes[2] + lanes[3] + lanes[4] + lanes[5] + lanes[6] + lanes[7];
}

class Upsampler
{
public:
    void reset() { line = {}; at = 0; }
    std::array<float, factor> process (float x)
    {
        at = (at + taps - 1) % taps;
        line[(size_t) at] = line[(size_t) (at + taps)] = x;
        const auto& k = Kernel::get();
        std::array<float, factor> out;
        for (size_t p = 0; p < factor; ++p) out[p] = dot (k.phases[p].data(), line.data() + at, taps);
        return out;
    }

private:
    std::array<float, taps * 2> line {};
    int at = 0;
};

class Downsampler
{
public:
    void reset() { line = {}; at = 0; }
    float process (const std::array<float, factor>& in)
    {
        for (const auto x : in)
        {
            at = (at + size - 1) % size;
            line[(size_t) at] = line[(size_t) (at + size)] = x;
        }
        return dot (Kernel::get().whole.data(), line.data() + at + factor - 1, taps * factor);
    }

private:
    static constexpr int size = (taps + 1) * factor;
    std::array<float, size * 2> line {};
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
