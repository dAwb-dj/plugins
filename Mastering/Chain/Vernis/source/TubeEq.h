#pragma once
#include "Oversampling.h"

namespace vernis
{
/** Réglages de l'EQ à lampe, à pleine dose. `amount` dose l'ensemble, lampe comprise. */
struct TubeSettings
{
    bool on = true;
    float amount = 0.7f;
    float weight = 4, weightHz = 45;    // poids : plateau grave très progressif
    float dip = 1.5f;                   // creux : juste au-dessus du poids, contre la boue
    float forward = 2, forwardHz = 2000; // avant : bosse large des médiums hauts
    float air = 5, airHz = 14000;       // air : bosse très large tout en haut
    float drive = 0.25f;                // saturation de la lampe
};

/** Égaliseur de couleur inspiré des égaliseurs passifs à lampe des années 50 : gestes larges, grave monté et creusé à la fois,
    puis un étage à lampe. Les courbes sont les nôtres, pas une copie de circuit. Tourne à fréquence suréchantillonnée. */
class TubeEq
{
public:
    static constexpr size_t numBands = 4;
    static constexpr float fullDrive = 2.5f;

    static std::array<Biquad::Coefs, numBands> design (const TubeSettings& t, double rate)
    {
        const auto k = t.on ? t.amount : 0.0f;
        // Le creux suit le poids : posé au-dessus du plateau, il donne la courbe « monté et creusé » sans annuler le grave.
        return { slowShelf (rate, 2.0 * t.weightHz, k * t.weight), Biquad::bell (rate, 4.5 * t.weightHz, -k * t.dip, 0.6),
                 Biquad::bell (rate, t.forwardHz, k * t.forward, 0.7), Biquad::bell (rate, t.airHz, k * t.air, 0.5) };
    }

    static double responseDb (const TubeSettings& t, double hz)
    {
        constexpr double rate = 192000; double db = 0;
        for (const auto& c : design (t, rate)) db += Biquad::responseDb (c, rate, hz);
        return db;
    }

    /** Compensation : sur un morceau typique, doser la couleur ne change pas le volume perçu. */
    static float makeUpDb (const TubeSettings& t)
    {
        const auto bands = design (t, 192000);
        double before = 0, after = 0;
        for (double hz = 40; hz < 18000; hz *= 1.2599)
        {
            // Énergie par tiers d'octave d'un morceau du commerce, vue par la pondération K.
            const auto weight = std::pow (10, (-2.0 * std::log2 (hz / 60) + 4 / (1 + std::pow (1500 / hz, 2)) - 10 * std::log10 (1 + std::pow (45 / hz, 4))) / 10);
            double db = 0; for (const auto& c : bands) db += Biquad::responseDb (c, 192000, hz);
            before += weight; after += weight * std::pow (10, db / 10);
        }
        return (float) (10 * std::log10 (before / after));
    }

    void prepare (double baseRate)
    {
        rate = baseRate * factor;
        for (auto* g : { &weight, &weightHz, &dip, &forward, &forwardHz, &air, &airHz, &drive, &level }) g->prepare (baseRate);
        follow = (float) (1 - std::exp (-2 * pi / rate));
        reset();
    }
    void reset() { for (auto& b : bands) b.reset(); offset = {}; }

    void set (const TubeSettings& t, bool snap)
    {
        const auto k = t.on ? t.amount : 0.0f;
        weight.target = k * t.weight; dip.target = k * t.dip; forward.target = k * t.forward; air.target = k * t.air;
        weightHz.target = t.weightHz; forwardHz.target = t.forwardHz; airHz.target = t.airHz;
        // Course progressive : le premier quart reste une trace (0,2 % de 2e harmonique à -18 dBFS), la saturation franche
        // n'arrive qu'en fin de course. Avant 0.8.1, la course était linéaire et le réglage par défaut saturait déjà à 1 %.
        drive.target = fullDrive * k * t.drive * t.drive;
        level.target = toGain (makeUp (t));
        if (snap) { for (auto* g : { &weight, &weightHz, &dip, &forward, &forwardHz, &air, &airHz, &drive, &level }) g->snap(); refresh(); }
    }

    /** Une fois par échantillon de base, avant les quatre échantillons fins. « extra » : saturation ajoutée par la colle Vari-Mu. */
    void advance (float extra = 0)
    {
        auto moving = false;
        for (auto* g : { &weight, &weightHz, &dip, &forward, &forwardHz, &air, &airHz }) if (g->moving()) { g->next(); moving = true; }
        dirty |= moving;
        if (dirty && (++tick & 15) == 0) refresh();
        amountNow = drive.next() + extra; levelNow = level.next();
    }
    float process (float x, int channel)
    {
        double v = x;
        for (auto& b : bands) v = b.process (v, channel);
        // Une lampe asymétrique laisse une composante continue : on suit ce qu'elle ajoute, et seulement cela, pour l'ôter.
        const auto clean = (float) v, coloured = triode (clean, amountNow);
        auto& o = offset[(size_t) channel];
        o += follow * (coloured - clean - o);
        return (coloured - o) * levelNow;
    }

    /** Lampe : une moitié de l'onde sature avant l'autre, d'où des harmoniques paires. Gain 1 pour les sons faibles. */
    static float triode (float x, float amount)
    {
        if (amount < 1.0e-3f) return x;
        constexpr float bias = 0.35f, rest = 0.336376f, slope = 1 - rest * rest; // rest = tanh (bias)
        return (std::tanh (amount * x + bias) - rest) / (amount * slope);
    }

private:
    /** Plateau du premier ordre : 6 dB par octave au plus, comme un réseau passif. */
    static Biquad::Coefs slowShelf (double rate, double hz, double db)
    {
        const auto g = std::pow (10.0, db / 40.0), t = std::tan (pi * hz / rate), zero = t * g, pole = t / g;
        const auto n = 1 + pole;
        return { (1 + zero) / n, (zero - 1) / n, 0, (pole - 1) / n, 0 };
    }
    float makeUp (const TubeSettings& t)
    {
        const std::array<float, 8> now { t.on ? t.amount : 0.0f, t.weight, t.weightHz, t.dip, t.forward, t.forwardHz, t.air, t.airHz };
        if (now != known) { known = now; knownDb = makeUpDb (t); }
        return knownDb;
    }
    void refresh()
    {
        TubeSettings t; t.amount = 1; t.weight = weight.value; t.weightHz = weightHz.value; t.dip = dip.value;
        t.forward = forward.value; t.forwardHz = forwardHz.value; t.air = air.value; t.airHz = airHz.value;
        const auto c = design (t, rate);
        for (size_t b = 0; b < numBands; ++b) bands[b].set (c[b]);
        dirty = false;
    }

    double rate = 176400;
    std::array<Biquad, numBands> bands;
    Glide weight, weightHz, dip, forward, forwardHz, air, airHz, drive, level;
    std::array<float, 2> offset {};
    std::array<float, 8> known { -1 };
    float knownDb = 0, follow = 0, amountNow = 0, levelNow = 1;
    bool dirty = false;
    unsigned tick = 0;
};
}
