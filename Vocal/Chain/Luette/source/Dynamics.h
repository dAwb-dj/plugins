#pragma once
#include <dsp/Filters.h>

namespace luette
{
using namespace shared;

inline float powerDb (float power) { return 10.0f * std::log10 (power + 1.0e-12f) + 3.0f; } // un sinus lit sa crête

/** Réduction voulue au-dessus d'un seuil, avec un genou. */
inline float kneeCurve (float levelDb, float threshold, float slope, float knee)
{
    const auto over = levelDb - threshold;
    if (over <= -knee / 2) return 0;
    if (over >= knee / 2) return slope * over;
    return slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
}

/** Gate : ferme entre les phrases. S'ouvre au seuil et ne se referme que 5 dB plus bas, pour ne pas couper les fins de mots. */
class Gate
{
public:
    static constexpr float off = -80, hysteresis = 5;
    void prepare (double rate)
    {
        detector = coefficient (0.004, rate); opening = coefficient (0.0015, rate); closing = coefficient (0.060, rate);
        holdSamples = (int) (0.11 * rate); reset();
    }
    void reset() { power = reduction = 0; held = 0; open = false; }
    void set (bool on, float db, float depthDb) { active = on && db > off + 0.5f; threshold = db; depth = depthDb; }
    float process (float* f)
    {
        const auto e = std::max (f[0] * f[0], f[1] * f[1]);
        power = e + detector * (power - e);
        auto wanted = 0.0f;
        if (active)
        {
            const auto level = powerDb (power);
            if (level >= threshold) open = true;
            if (open && level >= threshold - hysteresis) held = holdSamples;
            else if (held > 0) --held;
            else open = false;
            if (! open) wanted = depth;
        }
        reduction = wanted + (wanted < reduction ? opening : closing) * (reduction - wanted);
        if (reduction < 1.0e-4f) return 0;
        const auto g = toGain (-reduction);
        f[0] *= g; f[1] *= g;
        return reduction;
    }

private:
    float power = 0, reduction = 0, threshold = off, depth = 0, detector = 0, opening = 0, closing = 0;
    int held = 0, holdSamples = 0;
    bool active = false, open = false;
};

/** Dé-esseur. Il compare l'aigu au reste de la voix : il agit donc pareil sur un mot murmuré ou crié.
    Il creuse une bande autour des S et laisse l'air au-dessus ; au repos, le signal est rendu intact. */
class DeEsser
{
public:
    void prepare (double newRate)
    {
        rate = newRate; detector = coefficient (0.003, rate); attack = coefficient (0.001, rate); release = coefficient (0.045, rate);
        freq.prepare (rate); reset();
    }
    void reset() { high.reset(); band.reset(); total = treble = reduction = 0; }
    /** « part » : la part de la profondeur confiée à ce passage, quand deux dé-esseurs se partagent le travail. */
    void set (bool on, float share, float hz, bool snap, float part = 1)
    {
        amount = on ? share : 0; portion = part; freq.target = hz;
        if (snap) { freq.snap(); tune(); }
    }
    static float depth (float share) { return 12 * share; }
    /** Ce que le dé-esseur fait au spectre pour une réduction donnée. */
    static Biquad::Coefs response (double rate, double hz, double lossDb)
    {
        const auto [a, c] = shape (rate, hz); const auto left = a * std::pow (10.0, -lossDb / 20), n = 1 / (1 + a);
        return { (1 + left) * n, c * n, (1 - left) * n, c * n, (1 - a) * n };
    }
    float process (float* f)
    {
        if (freq.moving()) { freq.next(); if ((++tick & 15) == 0 || ! freq.moving()) tune(); }
        const float h[2] { (float) high.process (f[0], 0), (float) high.process (f[1], 1) };
        const float s[2] { (float) band.process (f[0], 0), (float) band.process (f[1], 1) };
        const auto e = f[0] * f[0] + f[1] * f[1], t = h[0] * h[0] + h[1] * h[1];
        total = e + detector * (total - e);
        treble = t + detector * (treble - t);
        auto wanted = 0.0f;
        if (amount > 0.005f && treble > 2.0e-6f)
            wanted = std::clamp (powerDb (treble) - powerDb (total) + 4 + 12 * amount, 0.0f, portion * depth (amount));
        reduction = wanted + (wanted > reduction ? attack : release) * (reduction - wanted);
        if (reduction < 1.0e-4f) return 0;
        const auto g = toGain (-reduction) - 1;
        f[0] += g * s[0]; f[1] += g * s[1];
        return reduction;
    }

private:
    static std::array<double, 2> shape (double rate, double hz) { const auto w = 2 * pi * std::min (hz, rate * 0.45) / rate; return { std::sin (w) / (2 * width), -2 * std::cos (w) }; }
    void tune()
    {
        high.set (Biquad::highPass (rate, 0.78 * freq.value)); // l'écoute, elle, prend tout l'aigu : un S se reconnaît mieux ainsi
        const auto [a, c] = shape (rate, freq.value); const auto n = 1 / (1 + a);
        band.set ({ a * n, 0, -a * n, c * n, (1 - a) * n });
    }
    static constexpr double width = 1.8; // facteur Q de la bande creusée
    double rate = 44100;
    Biquad high, band;
    Glide freq;
    float amount = 0, portion = 1, total = 0, treble = 0, reduction = 0, detector = 0, attack = 0, release = 0;
    unsigned tick = 0;
};

/** Deux compresseurs en série : l'un attrape vite les crêtes, l'autre tient lentement le corps de la voix.
    Le gain perdu est rendu pour une voix entrant à -18 LUFS, donc doser ne change presque pas le volume.
    En style Vintage, le second se comporte comme une cellule optique : attaque de 10 ms, retour rapide sur la première moitié,
    puis d'autant plus lent que la voix a été compressée longtemps (de 0,3 à 3 s). C'est l'enchaînement crêtes puis corps d'un 1176 suivi d'un LA-2A.
    Toujours en Vintage, la compression est mélangée en parallèle, comme le font beaucoup de mixeurs : les deux étages travaillent plus fort,
    mais seuls 60 % du son compressé sont gardés. Les passages faibles remontent, les attaques restent vivantes. */
class Leveller
{
public:
    struct Reduction { float peaks = 0, body = 0; };

    void prepare (double newRate)
    {
        rate = newRate;
        fastDetector = coefficient (0.060, rate); slowDetector = coefficient (0.025, rate);
        fastRelease = coefficient (0.090, rate);
        slowAttack = coefficient (0.012, rate); slowRelease = coefficient (0.160, rate); lazyRelease = coefficient (0.700, rate); follow = coefficient (0.250, rate);
        optoAttack = coefficient (0.010, rate); optoRelease = coefficient (0.060, rate);
        charging = 1 - coefficient (3.0, rate); discharging = 1 - coefficient (10.0, rate); perSample = (float) (1 / rate);
        makeup.prepare (rate); reset();
    }
    void reset() { fastPower = slowPower = fast = slow = lasting = charge = 0; }
    /** Un seul dosage, de 0 à 1 : les deux compresseurs se partagent le travail, aucun ne force. */
    void set (bool on, float dose, float attackMs, bool vintage, bool snap)
    {
        opto = vintage;
        const auto harder = vintage ? 5.0f : 0.0f; // en parallèle, il faut écraser davantage pour le même effet
        wet = vintage ? wetShare : 1.0f;
        fastThreshold = -3 - 20 * dose - harder;  fastSlope = on ? 0.67f * std::min (1.0f, dose * 5) : 0;  // 3:1
        slowThreshold = -9 - 24 * dose - harder;  slowSlope = on ? 0.5f * std::min (1.0f, dose * 5) : 0;   // 2:1
        fastAttack = coefficient (attackMs * 0.001, rate);
        const auto lost = kneeCurve (typical, fastThreshold, fastSlope, fastKnee);
        makeup.target = lost + kneeCurve (typical - 1 - lost, slowThreshold, slowSlope, slowKnee);
        if (snap) makeup.snap();
    }
    Reduction process (float* f)
    {
        const auto e = std::max (f[0] * f[0], f[1] * f[1]);
        fastPower = std::max (e, fastDetector * fastPower); // crête retenue d'une vibration à l'autre : le gain ne tremble pas
        const auto a = fastSlope > 0 ? kneeCurve (powerDb (fastPower) - 3, fastThreshold, fastSlope, fastKnee) : 0.0f; // éteint : pas de logarithme
        fast = a + (a > fast ? fastAttack : fastRelease) * (fast - a);
        const auto g = toGain (-fast);

        const auto e2 = e * g * g;
        slowPower = e2 + slowDetector * (slowPower - e2);
        const auto b = slowSlope > 0 ? kneeCurve (powerDb (slowPower), slowThreshold, slowSlope, slowKnee) : 0.0f;
        // Après une phrase soutenue, le retour ralentit : pas de pompage entre les mots.
        if (opto)
        {
            // La cellule se « charge » quand elle travaille : plus elle a tenu, plus elle met de temps à relâcher.
            charge += (b > 1 ? charging * (1 - charge) : -discharging * charge);
            const auto lazy = b > lasting ? follow : 1 - perSample / (0.3f + 2.7f * charge);
            lasting = b + lazy * (lasting - b);
            if (b > slow) slow = b + optoAttack * (slow - b);
            else { const auto base = std::max (b, std::min (slow, 0.5f * lasting)); slow = base + optoRelease * (slow - base); }
        }
        else
        {
            lasting = b + (b > lasting ? follow : lazyRelease) * (lasting - b);
            if (b > slow) slow = b + slowAttack * (slow - b);
            else { const auto base = std::max (b, std::min (slow, 0.6f * lasting)); slow = base + slowRelease * (slow - base); }
        }

        const auto squeezed = g * toGain (makeup.next() - slow);
        if (wet >= 1) { f[0] *= squeezed; f[1] *= squeezed; return { fast, slow }; }
        // Mélange parallèle : ce que la voix perd vraiment, réparti entre les deux étages pour l'affichage et la couleur.
        const auto all = 1 - wet + wet * squeezed, lost = std::max (0.0f, -toDb (1 - wet + wet * g * toGain (-slow))), share = fast + slow > 1.0e-6f ? fast / (fast + slow) : 0.0f;
        f[0] *= all; f[1] *= all;
        return { lost * share, lost * (1 - share) };
    }

private:
    static constexpr float fastKnee = 8, slowKnee = 12, typical = -12;
    double rate = 44100;
    Glide makeup;
    float fastPower = 0, slowPower = 0, fast = 0, slow = 0, lasting = 0;
    float fastDetector = 0, slowDetector = 0, fastAttack = 0, fastRelease = 0, slowAttack = 0, slowRelease = 0, lazyRelease = 0, follow = 0;
    float fastThreshold = 0, fastSlope = 0, slowThreshold = 0, slowSlope = 0;
    float optoAttack = 0, optoRelease = 0, charge = 0, charging = 0, discharging = 0, perSample = 0, wet = 1;
    static constexpr float wetShare = 0.6f;
    bool opto = false;
};
}
