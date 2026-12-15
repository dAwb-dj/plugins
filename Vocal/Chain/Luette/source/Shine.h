#pragma once
#include "Dynamics.h"

namespace luette
{
/** Suit le niveau d'une bande et lisse le gain demandé. */
struct BandGain
{
    float power = 0, gain = 0;
    float level (float l, float r, float coef) { const auto e = std::max (l * l, r * r); power = e + coef * (power - e); return powerDb (power); }
    float glide (float wanted, float down, float up) { return gain = wanted + (wanted < gain ? down : up) * (gain - wanted); }
    void reset() { power = gain = 0; }
};

/** Impact : trois bandes tassées par le haut et relevées par le bas. Les détails remontent, la voix passe devant.
    Les bandes se recomposent exactement : à zéro, le signal est intact. */
class Impact
{
public:
    void prepare (double rate)
    {
        low.set (Biquad::lowPass (rate, 190)); high.set (Biquad::highPass (rate, 3000));
        // Assez lent pour ignorer chaque vibration des cordes vocales : un gain qui les suivrait salirait le timbre.
        detector = coefficient (0.025, rate); down = coefficient (0.015, rate); up = coefficient (0.150, rate);
        amount.prepare (rate); reset();
    }
    void reset() { low.reset(); high.reset(); for (auto& b : bands) b.reset(); }
    void set (float a, bool snap) { amount.target = a; if (snap) amount.snap(); }
    /** « open » vaut 1 quand la gate est ouverte : on ne relève jamais le bruit entre les phrases. */
    void process (float* f, float open, float* shown)
    {
        const auto a = amount.next();
        float part[3][2];
        for (int c = 0; c < 2; ++c)
        {
            part[0][c] = (float) low.process (f[c], c);
            part[2][c] = (float) high.process (f[c], c);
            part[1][c] = f[c] - part[0][c] - part[2][c];
        }
        if (a < 1.0e-4f) { for (auto& b : bands) b.reset(); std::fill (shown, shown + 3, 0.0f); return; }
        constexpr float aim[] { -24, -17, -27 }, most[] { 3, 6, 6 };
        for (size_t b = 0; b < 3; ++b)
        {
            const auto over = bands[b].level (part[b][0], part[b][1], detector) - aim[b];
            auto wanted = over > 0 ? -0.45f * over : std::min (most[b], -0.45f * over) * open * std::clamp ((over + 42) / 14, 0.0f, 1.0f);
            wanted += makeup;
            const auto db = a * bands[b].glide (wanted, down, up);
            const auto g = toGain (db) - 1;
            for (int c = 0; c < 2; ++c) f[c] += g * part[b][c];
            shown[b] = db;
        }
    }

private:
    static constexpr float makeup = 2;
    Biquad low, high;
    std::array<BandGain, 3> bands;
    Glide amount;
    float detector = 0, down = 0, up = 0;
};

/** Brillance et Air : l'aigu est relevé d'autant plus qu'il est faible. Le souffle d'une voyelle s'éclaire,
    un « S » déjà fort n'est presque pas touché. */
class Shine
{
public:
    static constexpr float most[] { 8, 13 };
    void prepare (double rate)
    {
        bright.set (Biquad::highPass (rate, 3800)); air.set (Biquad::highPass (rate, 10000));
        detector = coefficient (0.012, rate); down = coefficient (0.004, rate); up = coefficient (0.120, rate);
        for (auto& a : amounts) a.prepare (rate);
        reset();
    }
    void reset() { bright.reset(); air.reset(); for (auto& b : bands) b.reset(); }
    void set (float brightness, float airiness, bool snap)
    {
        amounts[0].target = brightness; amounts[1].target = airiness;
        if (snap) for (auto& a : amounts) a.snap();
    }
    void process (float* f, float open, float* shown)
    {
        float h[2][2];
        for (int c = 0; c < 2; ++c) { h[0][c] = (float) bright.process (f[c], c); h[1][c] = (float) air.process (f[c], c); }
        constexpr float loud[] { -17, -25 };
        for (size_t b = 0; b < 2; ++b)
        {
            const auto a = amounts[b].next();
            const auto room = loud[b] - bands[b].level (h[b][0], h[b][1], detector);
            const auto wanted = a * open * std::clamp (0.8f * room, 0.0f, most[b]);
            const auto db = bands[b].glide (wanted, down, up);
            shown[b] = db;
            if (db < 1.0e-3f) continue;
            const auto g = toGain (db) - 1;
            for (int c = 0; c < 2; ++c) f[c] += g * h[b][c];
        }
    }

private:
    Biquad bright, air;
    std::array<BandGain, 2> bands;
    std::array<Glide, 2> amounts;
    float detector = 0, down = 0, up = 0;
};
}
