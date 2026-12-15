#pragma once
#include "Oversampling.h"
#include <atomic>
#include <vector>

namespace vernis
{
inline constexpr float silence = -100.0f;

/** Pondération K, recalculée pour chaque fréquence d'échantillonnage à partir de ses paramètres analogiques. */
class KWeighting
{
public:
    void prepare (double rate)
    {
        {
            const auto k = std::tan (pi * 1681.974450955533 / rate), q = 0.7071752369554196;
            const auto vh = std::pow (10.0, 3.999843853973347 / 20), vb = std::pow (vh, 0.4996667741545416), a0 = 1 + k / q + k * k;
            shelf.set ({ (vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
                         2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0 });
        }
        {
            const auto k = std::tan (pi * 38.13547087602444 / rate), q = 0.5003270373238773, a0 = 1 + k / q + k * k;
            highPass.set ({ 1, -2, 1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0 });
        }
        shelf.reset(); highPass.reset();
    }
    /** Énergie pondérée d'une paire d'échantillons. */
    double energy (float left, float right)
    {
        const auto l = highPass.process (shelf.process (left, 0), 0), r = highPass.process (shelf.process (right, 1), 1);
        return l * l + r * r;
    }

private:
    Biquad shelf, highPass;
};

/** Volume perçu selon UIT-R BS.1770 : pondération K, blocs de 400 ms, double porte à -70 LUFS et -10 LU.
    Écrit par un seul thread ; les résultats et la remise à zéro sont accessibles de partout. */
class LoudnessMeter
{
public:
    void prepare (double rate)
    {
        weighting.prepare (rate);
        hop = std::max (1, (int) std::lround (rate * 0.1));
        clear();
    }

    void requestReset() { resetWanted.store (true); }

    void process (float left, float right)
    {
        if (count == 0 && resetWanted.exchange (false)) clear();
        energy += weighting.energy (left, right);
        if (++count >= hop) closeStep();
    }

    float momentary() const  { return momentaryLufs.load (std::memory_order_relaxed); }
    float shortTerm() const  { return shortLufs.load (std::memory_order_relaxed); }
    float integrated() const { return integratedLufs.load (std::memory_order_relaxed); }
    /** Durée de musique réellement mesurée, silences exclus. */
    float seconds() const    { return 0.1f * (float) blocks.load (std::memory_order_relaxed); }

    static float toLufs (double meanSquare) { return meanSquare < 1.0e-10 ? silence : (float) (-0.691 + 10 * std::log10 (meanSquare)); }

private:
    static constexpr int bins = 900; // pas de 0,1 LU à partir de -70

    void clear()
    {
        steps = {}; counts = {}; sums = {};
        energy = 0; count = filled = at = 0;
        momentaryLufs = shortLufs = integratedLufs = silence;
        blocks = 0;
    }

    double mean (int n) const
    {
        double sum = 0;
        for (int i = 0; i < n; ++i) sum += steps[(size_t) ((at + (int) steps.size() - 1 - i) % (int) steps.size())];
        return sum / n;
    }

    void closeStep()
    {
        steps[(size_t) at] = energy / hop;
        at = (at + 1) % (int) steps.size();
        energy = 0; count = 0;
        filled = std::min (filled + 1, (int) steps.size());
        shortLufs = toLufs (mean (std::min (filled, 30)));
        if (filled < 4) return;

        const auto block = mean (4);
        const auto lufs = toLufs (block);
        momentaryLufs = lufs;
        if (lufs <= -70.0f) return;
        const auto bin = std::clamp ((int) ((lufs + 70.0f) * 10.0f), 0, bins - 1);
        ++counts[(size_t) bin]; sums[(size_t) bin] += block;
        ++blocks;

        const auto above = [this] (int from)
        {
            double sum = 0; long n = 0;
            for (int i = from; i < bins; ++i) { sum += sums[(size_t) i]; n += counts[(size_t) i]; }
            return n > 0 ? sum / (double) n : 0.0;
        };
        const auto gate = toLufs (above (0)) - 10.0f;
        integratedLufs = toLufs (above (std::clamp ((int) ((gate + 70.0f) * 10.0f), 0, bins - 1)));
    }

    KWeighting weighting;
    std::array<double, 30> steps {};
    std::array<long, bins> counts {};
    std::array<double, bins> sums {};
    double energy = 0;
    int hop = 4800, count = 0, filled = 0, at = 0;
    std::atomic<float> momentaryLufs { silence }, shortLufs { silence }, integratedLufs { silence };
    std::atomic<int> blocks { 0 };
    std::atomic<bool> resetWanted { false };
};

/** La cible vaut pour un morceau entier, mais on règle sur son passage le plus fort, qui dépasse la moyenne :
    1,9 dB en médiane sur 450 titres du commerce (1,1 à 2,7 pour la plupart). */
inline constexpr float passageLift = 1.9f;
/** Volume à donner au passage fort. Un master ne rend jamais le morceau plus faible qu'à l'arrivée. */
inline float loudPassageGoal (float songTarget, float incoming) { return std::max (songTarget + passageLift, incoming); }
}
