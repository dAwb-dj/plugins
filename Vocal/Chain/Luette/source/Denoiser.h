#pragma once
#include <dsp/Filters.h>
#include <complex>
#include <vector>

namespace luette
{
using namespace shared;

/** Transformée de Fourier rapide, taille en puissance de deux. */
class Fourier
{
public:
    void prepare (int n)
    {
        size = n; turns.resize ((size_t) n / 2); order.resize ((size_t) n);
        for (int i = 0; i < n / 2; ++i) turns[(size_t) i] = std::polar (1.0f, (float) (-2 * pi * i / n));
        for (int i = 0, j = 0; i < n; ++i) { order[(size_t) i] = j; auto bit = n >> 1; for (; bit > 0 && (j & bit); bit >>= 1) j ^= bit; j ^= bit; }
    }
    /** L'inverse n'est pas ramené à l'échelle. */
    void run (std::complex<float>* x, bool inverse) const
    {
        for (int i = 0; i < size; ++i) if (const auto j = order[(size_t) i]; i < j) std::swap (x[i], x[j]);
        for (int half = 1; half < size; half *= 2)
            for (int i = 0; i < size; i += 2 * half)
                for (int k = 0; k < half; ++k)
                {
                    const auto w = turns[(size_t) (k * (size / (2 * half)))];
                    const auto a = x[i + k], b = x[i + k + half];
                    const auto wi = inverse ? -w.imag() : w.imag();
                    const std::complex<float> t { b.real() * w.real() - b.imag() * wi, b.real() * wi + b.imag() * w.real() };
                    x[i + k] = a + t; x[i + k + half] = a - t;
                }
    }

private:
    int size = 0;
    std::vector<std::complex<float>> turns;
    std::vector<int> order;
};

/** Couleur du bruit de fond : densité en dB à 64 hauteurs, indépendante de la fréquence d'échantillonnage. */
struct NoiseProfile
{
    static constexpr int points = 64;
    static constexpr float none = -200;
    std::array<float, points> db;
    NoiseProfile() { db.fill (none); }
    bool known() const { return db[points / 2] > none + 1; }
    static float position (double hz) { return (float) (21.4 * std::log10 (1 + 0.00437 * hz)) * 1.48f; } // échelle de l'oreille
    float at (double hz) const
    {
        const auto p = std::clamp (position (hz), 0.0f, (float) points - 1.001f);
        const auto i = (size_t) p;
        return db[i] + (p - (float) i) * (db[i + 1] - db[i]);
    }
};

inline int denoiserSize (double rate) { return rate > 150000 ? 4096 : rate > 70000 ? 2048 : 1024; }

/** Réduction de bruit : baisse chaque hauteur qui ne dépasse pas le bruit appris, y compris sous la voix. */
class Denoiser
{
public:
    static constexpr float deepestDb = 26;
    void prepare (double newRate)
    {
        rate = newRate; size = denoiserSize (rate); hop = size / 4;
        fft.prepare (size);
        const auto n = (size_t) size;
        window.resize (n); work.resize (n); input.resize (n); output.resize (n);
        noise.assign (n / 2 + 1, 0.0f); gain.resize (n / 2 + 1); clean.resize (n / 2 + 1); raw.resize (n / 2 + 1);
        for (size_t i = 0; i < n; ++i) window[i] = (float) std::sin (pi * ((double) i + 0.5) / size);
        reset();
    }
    void reset()
    {
        std::fill (input.begin(), input.end(), std::complex<float>()); std::fill (output.begin(), output.end(), std::complex<float>());
        std::fill (gain.begin(), gain.end(), 1.0f); std::fill (clean.begin(), clean.end(), 0.0f);
        at = count = 0;
    }
    int latency() const { return size; }
    void setProfile (const NoiseProfile& p)
    {
        for (size_t k = 0; k < noise.size(); ++k)
            noise[k] = p.known() ? 2 * std::pow (10.0f, p.at ((double) k * rate / size) / 10) * (float) (size / 2 * rate) : 0.0f;
    }
    void setAmount (float a) { amount = a; }
    /** Ce que le dernier échantillon a perdu : pour écouter le débruitage seul. */
    float removed[2] {};

    void process (float* f)
    {
        auto& in = input[(size_t) at]; auto& out = output[(size_t) at];
        const auto y = out, x = in; // in : l'entrée d'il y a « size » échantillons, alignée sur la sortie
        in = { f[0], f[1] }; out = {};
        f[0] = y.real(); f[1] = y.imag();
        removed[0] = x.real() - f[0]; removed[1] = x.imag() - f[1];
        at = (at + 1) % size;
        if (++count >= hop) { count = 0; frame(); }
    }

private:
    void frame()
    {
        // Gauche et droite voyagent ensemble, comme parties réelle et imaginaire : le gain est le même pour les deux.
        for (int i = 0; i < size; ++i) work[(size_t) i] = window[(size_t) i] * input[(size_t) ((at + i) % size)];
        fft.run (work.data(), false);
        const auto half = size / 2;
        const auto floor = toGain (-deepestDb * amount), over = 1 + 1.5f * amount;
        for (int k = 0; k <= half; ++k)
        {
            const auto i = (size_t) k;
            const auto power = 0.5f * (std::norm (work[i]) + std::norm (work[(size_t) ((size - k) % size)]));
            const auto n = noise[i] * over;
            if (n <= 0) { raw[i] = 1; clean[i] = power; continue; }
            // Estimation lissée du rapport voix sur bruit : évite les petits gazouillis.
            const auto ratio = 0.95f * clean[i] / n + 0.05f * std::max (0.0f, power / n - 1);
            const auto g = ratio / (1 + ratio);
            clean[i] = g * g * power;
            raw[i] = std::max (floor, g);
        }
        for (int k = 0; k <= half; ++k)
        {
            const auto i = (size_t) k;
            gain[i] = k == 0 || k == half ? raw[i] : 0.25f * raw[i - 1] + 0.5f * raw[i] + 0.25f * raw[i + 1];
            work[i] *= gain[i];
            if (k > 0 && k < half) work[(size_t) (size - k)] *= gain[i];
        }
        fft.run (work.data(), true);
        const auto scale = 0.5f / (float) size;
        for (int i = 0; i < size; ++i) output[(size_t) ((at + i) % size)] += scale * window[(size_t) i] * work[(size_t) i];
    }

    double rate = 44100;
    int size = 1024, hop = 256, at = 0, count = 0;
    float amount = 0;
    Fourier fft;
    std::vector<float> window, noise, gain, clean, raw;
    std::vector<std::complex<float>> work, input, output;
};
}
