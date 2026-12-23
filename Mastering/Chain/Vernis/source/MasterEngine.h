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
    int glueStyle = 0;                               // 0 : VCA (précis, neutre), 1 : Vari-Mu (lampe : ratio qui monte avec le niveau, plus doux, plus chaud)

    bool imageOn = true;
    float monoHz = 100;                              // 20 : coupé
    float widthMid = 1, widthHigh = 1, open = 0;     // 0..2, 0..2, 0..1

    TubeSettings tube;

    float tape = 0;                                  // 0..1, 0 : coupé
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

/** Compresseur de bus, canaux liés. L'écoute est filtrée sous 100 Hz pour que le kick ne fasse pas pomper tout le morceau.
    VCA : genou court, écoute rapide, ratio fixe, comme les compresseurs de bus de console. Vari-Mu : comme un compresseur à lampe,
    le genou s'étale sur 18 dB et le ratio grandit avec le dépassement ; l'écoute est plus lente (25 ms), donc plus douce sur les attaques. */
class Glue
{
public:
    void prepare (double newRate)
    {
        rate = newRate; quick = coefficient (0.005, rate); smooth = coefficient (0.025, rate); release.prepare (rate); amount.prepare (rate);
        key.set (Biquad::highPass (rate, 100));
    }
    void reset() { key.reset(); release.reset(); power = 0; }
    void set (const Settings& s, bool snap)
    {
        amount.target = s.glueOn ? 1.0f : 0.0f;
        if (snap) amount.snap();
        threshold = s.threshold; slope = 1 - 1 / s.ratio;
        tube = s.glueStyle == 1; detector = tube ? smooth : quick;
        attack = coefficient (s.attackMs * 0.001, rate);
        release.setTime (s.releaseMs * 0.001f);
    }
    static float curve (float levelDb, float threshold, float slope, float knee = vcaKnee)
    {
        const auto over = levelDb - threshold;
        if (over <= -knee / 2) return 0;
        if (over >= knee / 2) return slope * over;
        return slope * (over + knee / 2) * (over + knee / 2) / (2 * knee);
    }
    /** Lampe à pente variable : le ratio monte d’un tiers tous les 12 dB de dépassement. */
    static float tubeCurve (float levelDb, float threshold, float slope)
    {
        return std::min (levelDb - threshold + tubeKnee / 2, curve (levelDb, threshold, slope, tubeKnee) * (1 + std::max (0.0f, levelDb - threshold) / 36));
    }
    float process (float* f)
    {
        const auto l = (float) key.process (f[0], 0), r = (float) key.process (f[1], 1);
        const auto energy = std::max (l * l, r * r);
        power = energy + detector * (power - energy);
        const auto level = 10.0f * std::log10 (power + 1.0e-12f) + 3.0f; // un sinus lit sa crête
        const auto wanted = tube ? tubeCurve (level, threshold, slope) : curve (level, threshold, slope);
        const auto reduction = release.process (wanted, attack) * amount.next();
        const auto gain = toGain (-reduction);
        f[0] *= gain; f[1] *= gain;
        return reduction;
    }

private:
    static constexpr float vcaKnee = 6, tubeKnee = 18;
    double rate = 44100;
    Biquad key;
    Release release;
    Glide amount;
    float power = 0, detector = 0, quick = 0, smooth = 0, threshold = 0, slope = 0, attack = 0;
    bool tube = false;
public:
    bool tubeStyle() const { return tube; }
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

/** Bande magnétique de mastering : saturation symétrique (harmoniques impaires), plus forte dans les aigus grâce à
    l'accentuation d'enregistrement (les crêtes aiguës se tassent d'abord), bosse de tête vers 60 Hz et léger repli tout en haut.
    Tourne à fréquence suréchantillonnée, juste avant l'écrêteur ; à zéro, le son passe intact. */
struct Tape
{
    static constexpr float bumpDb = 1.2f, topDb = -0.8f, emphasisDb = 4, fullDrive = 0.9f;
    void prepare (double baseRate)
    {
        rate = baseRate;
        for (size_t c = 0; c < 2; ++c) { pre[c].set (Biquad::highShelf (rate * factor, 4000, emphasisDb)); post[c].set (Biquad::highShelf (rate * factor, 4000, -emphasisDb)); }
        amount.prepare (rate, 0.05);
    }
    void reset() { for (auto& b : pre) b.reset(); for (auto& b : post) b.reset(); bump.reset(); top.reset(); }
    void set (float tape, bool snap) { amount.target = tape; if (snap) { amount.snap(); tune(); } }
    /** Une fois par échantillon de base : bosse et repli, qui sont linéaires, n'ont pas besoin du suréchantillonnage. */
    void advance (float* f)
    {
        if (amount.moving()) { amount.next(); if ((++tick & 15) == 0 || ! amount.moving()) tune(); }
        drive = fullDrive * amount.value;
        if (amount.value < 1.0e-4f) return;
        for (int c = 0; c < 2; ++c) f[c] = (float) top.process (bump.process (f[c], c), c);
    }
    bool active() const { return drive > 1.0e-4f; }
    float process (float x, size_t c)
    {
        const auto e = (float) pre[c].process (x, 0);
        return x + (float) post[c].process (std::tanh (drive * e) / drive - e, 0);
    }

private:
    void tune()
    {
        bump.set (Biquad::bell (rate, 60, bumpDb * amount.value, 1.0));
        top.set (Biquad::highShelf (rate, 16000, topDb * amount.value));
    }
    double rate = 44100;
    std::array<Biquad, 2> pre, post;
    Biquad bump, top;
    Glide amount;
    float drive = 0;
    unsigned tick = 0;
};

/** La chaîne complète, dans l'ordre : égaliseur, colle, EQ à lampe, image, poussée, bande, écrêteur, limiteur.
    Corriger d'abord ; la couleur après le compresseur, que ses boosts ne déclenchent donc pas ; l'écrêteur tout près du limiteur,
    pour raboter aussi les crêtes que la couleur a recréées. La bande vient juste après la poussée : comme une vraie machine,
    c'est le niveau qu'on lui envoie qui la fait saturer, et l'écrêteur rabote ensuite ce qui dépasse encore.
    Entre les deux, une garde limite ce que l'écrêteur reçoit : il ne fait que les transitoires, le gain fait le reste. */
class MasterEngine
{
public:
    /** Réductions en dB, positives. */
    struct Meter { float glue = 0, clip = 0, limit = 0, guard = 0; }; // guard : la garde qui protège l'écrêteur

    void prepare (double rate)
    {
        eq.prepare (rate); glue.prepare (rate); tube.prepare (rate); image.prepare (rate); tape.prepare (rate); limiter.prepare (rate); guard.prepare (rate);
        for (auto* g : { &input, &push, &clipMix, &clipLimit, &ceiling }) g->prepare (rate);
        reset();
    }
    int latency() const { return 4 * interpolatorDelay + guard.latency() + limiter.latency(); }

    void reset()
    {
        eq.reset(); glue.reset(); tube.reset(); image.reset(); tape.reset(); limiter.reset(); guard.reset();
        for (auto& c : tubeUp) c.reset();
        for (auto& c : tubeDown) c.reset();
        for (auto& c : up) c.reset();
        for (auto& c : down) c.reset();
        snap = true;
    }

    void beginBlock (const Settings& s)
    {
        eq.set (s, snap); glue.set (s, snap); tube.set (s.tube, snap); image.set (s, snap); tape.set (s.tape, snap);
        input.target = toGain (s.inputDb);
        push.target = toGain (s.pushDb);
        clipMix.target = s.clip > 0.001f ? 1.0f : 0.0f;
        clipLimit.target = toGain (s.ceilingDb + clipAboveCeilingDb (s.clip));
        clipBudgetDb = s.clip > 0.001f ? clipBudget * s.clip : 60.0f;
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
        // En Vari-Mu, les lampes de la colle chauffent d'autant plus qu'elles compressent : leur couleur passe par l'étage à lampe.
        tube.advance (glue.tubeStyle() ? std::min (0.15f, 0.018f * m.glue) : 0.0f);
        for (int c = 0; c < 2; ++c)
        {
            auto fine = tubeUp[(size_t) c].process (f[c]);
            for (auto& x : fine) x = tube.process (x, c);
            f[c] = tubeDown[(size_t) c].process (fine);
        }
        image.process (f);

        const auto p = push.next(), mix = clipMix.next(), limit = clipLimit.next();
        f[0] *= p; f[1] *= p;
        tape.advance (f);
        // Garde : l'écrêteur ne rabote jamais plus de quelques dB, le surplus passe en gain par un limiteur rapide.
        // Sans elle, plus on poussait, plus l'écrêteur écrasait tout : jusqu'à 10 % de distorsion sur un mix dense.
        const auto guarded = guard.process (f, toDb (limit) + clipBudgetDb, guardReleaseSeconds);
        const auto taped = tape.active();
        float before = 0, after = 0;
        for (size_t c = 0; c < 2; ++c)
        {
            auto fine = up[c].process (f[c]);
            for (auto& x : fine)
            {
                if (taped) x = tape.process (x, c);
                const auto clipped = clipCurve (x, limit);
                if (const auto a = std::abs (x); a > before) { before = a; after = std::abs (clipped); }
                x += mix * (clipped - x);
            }
            f[c] = down[c].process (fine);
        }
        if (mix > 0 && before > 0.7f * limit) m.clip = mix * (toDb (before) - toDb (after));
        m.guard = guarded;
        m.limit = limiter.process (f, ceiling.next(), releaseSeconds);
        return m;
    }

private:
    Equaliser eq;
    Glue glue;
    TubeEq tube;
    Image image;
    Tape tape;
    std::array<Upsampler, 2> tubeUp, up;
    std::array<Downsampler, 2> tubeDown, down;
    Limiter limiter, guard;
    /** Au plus 3 dB d'écrêtage au-dessus du seuil, à fond ; 40 ms : assez vif pour ne pas pomper, assez lent pour ne pas distordre le grave. */
    static constexpr float clipBudget = 3.0f, guardReleaseSeconds = 0.04f;
    float clipBudgetDb = 60.0f;
    Glide input, push, clipMix, clipLimit, ceiling;
    float releaseSeconds = 0.1f;
    bool snap = true;
};
}
