#pragma once
#include "Limiter.h"
#include "Loudness.h"
#include "TubeEq.h"

namespace vernis
{
struct Settings
{
    float inputDb = 0;

    bool eqOn = true;
    float cutHz = 15;                                // 15 : coupé
    std::array<float, 4> eqHz { 90, 300, 3500, 11000 };
    std::array<float, 4> eqDb { 0, 0, 0, 0 };

    bool glueOn = true;
    float threshold = -14, ratio = 2, attackMs = 30, releaseMs = 200;

    bool imageOn = true;
    float monoHz = 100;                              // 20 : coupé
    float widthMid = 1, widthHigh = 1, open = 0;     // 0..2, 0..2, 0..1

    TubeSettings tube;

    float clip = 0.5f;                               // 0..1, 0 : coupé
    float pushDb = 6, ceilingDb = -1, limitReleaseMs = 100;
};

inline constexpr float cutOff = 15, monoOff = 20;

/** Coefficients des quatre points de l'égaliseur : graves, boue, présence, air. */
inline Biquad::Coefs eqCoefs (int band, double rate, float hz, float db)
{
    switch (band)
    {
        case 0:  return Biquad::lowShelf (rate, hz, db);
        case 1:  return Biquad::bell (rate, hz, db, 0.9);
        case 2:  return Biquad::bell (rate, hz, db, 0.7);
        default: return Biquad::highShelf (rate, hz, db);
    }
}

class Equaliser
{
public:
    void prepare (double newRate) { rate = newRate; mix.prepare (rate); for (auto& g : gains) g.prepare (rate); for (auto& g : freqs) g.prepare (rate); cutFreq.prepare (rate); }
    void reset() { for (auto& b : bands) b.reset(); cut.reset(); }
    void set (const Settings& s, bool snap)
    {
        const auto cutting = s.eqOn && s.cutHz > cutOff + 0.01f;
        mix.target = cutting ? 1.0f : 0.0f;
        if (cutting) cutFreq.target = s.cutHz;
        for (size_t b = 0; b < 4; ++b) { gains[b].target = s.eqOn ? s.eqDb[b] : 0; freqs[b].target = s.eqHz[b]; }
        if (snap)
        {
            mix.snap(); cutFreq.target = std::max (s.cutHz, cutOff); cutFreq.snap();
            for (size_t b = 0; b < 4; ++b) { gains[b].snap(); freqs[b].snap(); refresh (b); }
            cut.set (Biquad::highPass (rate, cutFreq.value));
        }
    }
    void process (float* f)
    {
        const auto update = (++tick & 15) == 0;
        for (size_t b = 0; b < 4; ++b)
            if (gains[b].moving() || freqs[b].moving()) { gains[b].next(); freqs[b].next(); dirty[b] = true; }
        if (cutFreq.moving()) { cutFreq.next(); cutDirty = true; }
        if (update)
        {
            for (size_t b = 0; b < 4; ++b) if (dirty[b]) refresh (b);
            if (cutDirty) { cut.set (Biquad::highPass (rate, cutFreq.value)); cutDirty = false; }
        }
        const auto m = mix.next();
        for (int c = 0; c < 2; ++c)
        {
            double x = f[c];
            const auto low = cut.process (x, c);
            x += m * (low - x);
            for (auto& b : bands) x = b.process (x, c);
            f[c] = (float) x;
        }
    }

private:
    void refresh (size_t b) { bands[b].set (eqCoefs ((int) b, rate, freqs[b].value, gains[b].value)); dirty[b] = false; }
    double rate = 44100;
    std::array<Biquad, 4> bands;
    Biquad cut;
    std::array<Glide, 4> gains, freqs;
    Glide cutFreq, mix;
    std::array<bool, 4> dirty {};
    bool cutDirty = false;
    unsigned tick = 0;
};

/** Compresseur de bus, canaux liés. L'écoute est filtrée sous 100 Hz pour que le kick ne fasse pas pomper tout le morceau. */
class Glue
{
public:
    void prepare (double newRate)
    {
        rate = newRate; detector = coefficient (0.005, rate); release.prepare (rate); amount.prepare (rate);
        key.set (Biquad::highPass (rate, 100));
    }
    void reset() { key.reset(); release.reset(); power = 0; }
    void set (const Settings& s, bool snap)
    {
        amount.target = s.glueOn ? 1.0f : 0.0f;
        if (snap) amount.snap();
        threshold = s.threshold; slope = 1 - 1 / s.ratio;
        attack = coefficient (s.attackMs * 0.001, rate);
        release.setTime (s.releaseMs * 0.001f);
    }
    static float curve (float levelDb, float threshold, float slope)
    {
        const auto over = levelDb - threshold;
        if (over <= -knee / 2) return 0;
        if (over >= knee / 2) return slope * over;
        return slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
    }
    float process (float* f)
    {
        const auto l = (float) key.process (f[0], 0), r = (float) key.process (f[1], 1);
        const auto energy = std::max (l * l, r * r);
        power = energy + detector * (power - energy);
        const auto level = 10.0f * std::log10 (power + 1.0e-12f) + 3.0f; // un sinus lit sa crête
        const auto reduction = release.process (curve (level, threshold, slope), attack) * amount.next();
        const auto gain = toGain (-reduction);
        f[0] *= gain; f[1] *= gain;
        return reduction;
    }

private:
    static constexpr float knee = 6;
    double rate = 44100;
    Biquad key;
    Release release;
    Glide amount;
    float power = 0, detector = 0, threshold = 0, slope = 0, attack = 0;
};

/** Image stéréo. Tout se passe dans la différence gauche-droite : la somme mono n'est jamais modifiée. */
class Image
{
public:
    void prepare (double rate)
    {
        for (auto* g : { &mono, &mid, &high, &open, &monoFreq }) g->prepare (rate);
        sampleRate = rate;
        split = (float) (1 - std::exp (-2 * pi * 2500 / rate));
        body.set (Biquad::highPass (rate, 300));
        const double times[] { 0.0031, 0.0053, 0.0087 };
        for (size_t i = 0; i < smear.size(); ++i) smear[i].line.assign ((size_t) std::max (1.0, times[i] * rate), 0.0f);
        reset();
    }
    void reset() { for (auto& f : sub) f.reset(); body.reset(); low = 0; for (auto& s : smear) { std::fill (s.line.begin(), s.line.end(), 0.0f); s.at = 0; } }
    void set (const Settings& s, bool snap)
    {
        const auto cutting = s.imageOn && s.monoHz > monoOff + 0.1f;
        mono.target = cutting ? 1.0f : 0.0f;
        if (cutting || snap) monoFreq.target = s.monoHz;
        mid.target = s.imageOn ? s.widthMid : 1; high.target = s.imageOn ? s.widthHigh : 1; open.target = s.imageOn ? s.open : 0;
        if (snap) { for (auto* g : { &mono, &mid, &high, &open, &monoFreq }) g->snap(); tune(); }
    }
    void process (float* f)
    {
        const auto m = 0.5f * (f[0] + f[1]);
        auto s = 0.5f * (f[0] - f[1]);

        auto spread = (float) body.process (m, 0);
        for (auto& a : smear) spread = a.process (spread);
        s += 0.6f * open.next() * spread;

        const auto h = high.next(), w = mid.next();
        low += split * (s - low);
        s = w * s + (h - w) * (s - low);

        if (monoFreq.moving()) { monoFreq.next(); if ((++tick & 15) == 0 || ! monoFreq.moving()) tune(); }
        const auto cut = (float) sub[1].process (sub[0].process (s, 0), 0);
        s += mono.next() * (cut - s);

        f[0] = m + s; f[1] = m - s;
    }

private:
    struct AllPass
    {
        float process (float x)
        {
            auto& d = line[(size_t) at];
            at = (at + 1) % (int) line.size();
            const auto y = d - 0.55f * x;
            d = x + 0.55f * y;
            return y;
        }
        std::vector<float> line; int at = 0;
    };
    void tune() { for (auto& f : sub) f.set (Biquad::highPass (sampleRate, monoFreq.value)); }
    double sampleRate = 44100;
    std::array<Biquad, 2> sub;
    Biquad body;
    std::array<AllPass, 3> smear;
    Glide mono, mid, high, open, monoFreq;
    float split = 0, low = 0;
    unsigned tick = 0;
};

/** Écrêtage à genou doux : intact sous 70 % du seuil, jamais au-dessus du seuil. */
inline float clipCurve (float x, float limit)
{
    const auto knee = 0.7f * limit, a = std::abs (x);
    return a <= knee ? x : std::copysign (knee + (limit - knee) * std::tanh ((a - knee) / (limit - knee)), x);
}

/** Seuil d'écrêtage au-dessus du plafond : plus la part est grande, moins il reste de crêtes au limiteur. */
inline float clipAboveCeilingDb (float share) { return 9.0f * (1.0f - share); }

/** La chaîne complète, dans l'ordre : égaliseur, colle, EQ à lampe, image, poussée, écrêteur, limiteur.
    Corriger d'abord ; la couleur après le compresseur, que ses boosts ne déclenchent donc pas ; l'écrêteur tout près du limiteur,
    pour raboter aussi les crêtes que la couleur a recréées. */
class MasterEngine
{
public:
    /** Réductions en dB, positives. */
    struct Meter { float glue = 0, clip = 0, limit = 0; };

    void prepare (double rate)
    {
        eq.prepare (rate); glue.prepare (rate); tube.prepare (rate); image.prepare (rate); limiter.prepare (rate);
        for (auto* g : { &input, &push, &clipMix, &clipLimit, &ceiling }) g->prepare (rate);
        reset();
    }
    int latency() const { return 4 * interpolatorDelay + limiter.latency(); }

    void reset()
    {
        eq.reset(); glue.reset(); tube.reset(); image.reset(); limiter.reset();
        for (auto& c : tubeUp) c.reset();
        for (auto& c : tubeDown) c.reset();
        for (auto& c : up) c.reset();
        for (auto& c : down) c.reset();
        snap = true;
    }

    void beginBlock (const Settings& s)
    {
        eq.set (s, snap); glue.set (s, snap); tube.set (s.tube, snap); image.set (s, snap);
        input.target = toGain (s.inputDb);
        push.target = toGain (s.pushDb);
        clipMix.target = s.clip > 0.001f ? 1.0f : 0.0f;
        clipLimit.target = toGain (s.ceilingDb + clipAboveCeilingDb (s.clip));
        ceiling.target = s.ceilingDb;
        releaseSeconds = s.limitReleaseMs * 0.001f;
        if (snap) for (auto* g : { &input, &push, &clipMix, &clipLimit, &ceiling }) g->snap();
        snap = false;
    }

    Meter process (float* f)
    {
        Meter m;
        const auto in = input.next();
        f[0] *= in; f[1] *= in;
        eq.process (f);
        m.glue = glue.process (f);
        tube.advance();
        for (int c = 0; c < 2; ++c)
        {
            auto fine = tubeUp[(size_t) c].process (f[c]);
            for (auto& x : fine) x = tube.process (x, c);
            f[c] = tubeDown[(size_t) c].process (fine);
        }
        image.process (f);

        const auto p = push.next(), mix = clipMix.next(), limit = clipLimit.next();
        float before = 0, after = 0;
        for (size_t c = 0; c < 2; ++c)
        {
            auto fine = up[c].process (f[c]);
            for (auto& x : fine)
            {
                x *= p;
                const auto clipped = clipCurve (x, limit);
                if (const auto a = std::abs (x); a > before) { before = a; after = std::abs (clipped); }
                x += mix * (clipped - x);
            }
            f[c] = down[c].process (fine);
        }
        if (mix > 0 && before > 0.7f * limit) m.clip = mix * (toDb (before) - toDb (after));
        m.limit = limiter.process (f, ceiling.next(), releaseSeconds);
        return m;
    }

private:
    Equaliser eq;
    Glue glue;
    TubeEq tube;
    Image image;
    std::array<Upsampler, 2> tubeUp, up;
    std::array<Downsampler, 2> tubeDown, down;
    Limiter limiter;
    Glide input, push, clipMix, clipLimit, ceiling;
    float releaseSeconds = 0.1f;
    bool snap = true;
};
}
