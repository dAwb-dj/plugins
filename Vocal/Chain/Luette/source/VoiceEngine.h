#pragma once
#include <dsp/Oversampling.h>
#include "Denoiser.h"
#include "Shine.h"
#include "Twin.h"

namespace luette
{
struct Settings
{
    float inputDb = 0;

    bool cleanOn = true;
    float cutHz = 80, gateDb = Gate::off, gateDepth = 15; // -80 : coupée
    Gate::Timing gate;                               // réglages avancés de la gate
    float denoise = 0;                               // 0..1

    float sib = 0.45f, sibHz = 8000;                  // 0..1

    bool compOn = true;
    float comp = 0.4f, attackMs = 5;                 // 0..1
    int compStyle = 1;                               // 0 : Clean, 1 : Vintage (crêtes façon FET, corps façon optique)
    float peakReleaseMs = 90, parallel = 0.6f;       // réglages avancés : retour de l'étage des crêtes, part compressée en Vintage

    bool toneOn = true;
    std::array<float, 4> eqHz { 180, 350, 3500, 11000 };
    std::array<float, 4> eqDb { 0, -2, 1, 0 };
    float warm = 0.2f;                               // 0..1
    int warmType = 0;                                // 0 : Tube, 1 : Tape, 2 : Console

    bool shineOn = true;
    float impact = 0.2f, bright = 0.2f, air = 0.35f, twin = 0; // 0..1

    float outputDb = 0, ceilingDb = -1;
    bool listenSib = false, listenNoise = false;     // n'entendre que ce que retirent le de-esser ou le débruitage
};

/** Coefficients des quatre points de l'égaliseur : corps, boue, présence, aigus. */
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

/** Coupe-bas à 24 dB par octave : deux étages de Butterworth. */
inline constexpr double cutQ[] { 0.54119610, 1.30656296 };
inline double cutResponseDb (double rate, double cut, double hz)
{ return Biquad::responseDb (Biquad::highPass (rate, cut, cutQ[0]), rate, hz) + Biquad::responseDb (Biquad::highPass (rate, cut, cutQ[1]), rate, hz); }

/** Saturation douce, plus ou moins dissymétrique : plus elle l'est, plus il y a d'harmoniques paires. Les sons faibles gardent leur niveau. */
struct Warmth
{
    float drive = 0, bias = 0, offset = 0, scale = 1;
    static Warmth of (float drive, float lean)
    {
        Warmth w { drive, lean * std::min (1.0f, drive), 0, 1 };
        w.offset = std::tanh (w.bias);
        if (drive > 1.0e-3f) w.scale = 1 / (drive * (1 - w.offset * w.offset));
        return w;
    }
    float operator() (float x) const { return drive < 1.0e-3f ? x : scale * (std::tanh (drive * x + bias) - offset); }
};
inline constexpr float fullDrive = 2.2f;

/** Les trois caractères de la chaleur. Chacun dit quelle part de la voix sature, comment, et où s'arrêtent ses harmoniques.
    Tube : le corps seul, dissymétrique (harmoniques paires, rond). Tape : toute la voix, symétrique, aigus d'abord, comme
    l'accentuation d'enregistrement d'un magnétophone (les aigus forts se tassent), avec la bosse de la tête dans le grave.
    Console : le bas-médium, comme un transformateur d'entrée, presque symétrique (épaissit sans arrondir).
    Les trois sont dosés pour qu'un même réglage de Chaleur donne à peu près autant d'harmoniques : environ 1,5 % à fond. */
struct Flavour
{
    std::array<Biquad::Coefs, 2> in, out;
    float lean, drive;
    static Flavour of (int type, double rate)
    {
        switch (type)
        {
            case 1:  return { { Biquad::highShelf (rate, 3000, 6), {} }, { Biquad::highShelf (rate, 3000, -6), Biquad::lowPass (rate, 10000) }, 0.01f, 1.3f };
            case 2:  return { { Biquad::lowPass (rate, 700, cutQ[0]), Biquad::lowPass (rate, 700, cutQ[1]) }, { Biquad::lowPass (rate, 9000, cutQ[0]), Biquad::lowPass (rate, 9000, cutQ[1]) }, 0.02f, 1.3f };
            default: return { { Biquad::lowPass (rate, 1800, cutQ[0]), Biquad::lowPass (rate, 1800, cutQ[1]) }, { Biquad::lowPass (rate, 5000, cutQ[0]), Biquad::lowPass (rate, 5000, cutQ[1]) }, 0.12f, 0.8f };
        }
    }
};
/** Bosse de la tête du magnétophone, à pleine chaleur. */
inline constexpr float headBumpHz = 90, headBumpDb = 1.5f;

/** Garde la sortie sous -1 dB. Elle voit les pointes arriver et s'efface avant elles : la piste ne sature jamais la suite. */
class PeakGuard
{
public:
    static constexpr int ahead = 96; // 2 ms à 48 kHz
    float ceiling = 0.891f;
    void prepare (double rate) { release = 1 - coefficient (0.080, rate); wait = std::max (ahead, (int) (0.010 * rate)); reset(); }
    void reset() { sound = {}; gains.fill (1); sum = (double) gains.size(); gain = 1; hold = 0; at = 0; }
    void process (float* f)
    {
        const auto peak = std::max (std::abs (f[0]), std::abs (f[1]));
        const auto wanted = peak > ceiling ? ceiling / peak : 1.0f;
        if (wanted <= gain) { gain = wanted; hold = wait; }
        else if (hold > 0) --hold;
        else gain += release * (wanted - gain);
        // La moyenne glisse sur toute l'avance : le gain arrive en douceur, pile à temps.
        sum += gain - gains[at]; gains[at] = gain;
        sound[at] = { f[0], f[1] };
        at = (at + 1) % gains.size();
        const auto g = (float) (sum / (double) gains.size());
        for (size_t c = 0; c < 2; ++c) f[c] = g * sound[at][c];
    }
private:
    std::array<std::array<float, 2>, ahead + 1> sound {};
    std::array<float, ahead + 1> gains {};
    double sum = 0;
    float gain = 1, release = 0;
    int hold = 0, wait = ahead; // 10 ms : le gain ne suit pas les vibrations graves
    size_t at = 0;
};

inline float ceilingOf (float db) { return toGain (std::clamp (db, -12.0f, 0.0f)); }

/** La chaîne complète : nettoyage, sifflantes (passage léger), compression, sifflantes (passage principal), tonalité, éclat, chaleur, doublage.
    En compression Vintage, l'étage des crêtes ajoute des harmoniques impaires et celui du corps des paires, d'autant plus qu'ils travaillent.
    La boue est retirée avant la compression, pour qu'elle ne la déclenche pas ; le reste de la tonalité vient après. */
class VoiceEngine
{
public:
    /** Réductions en dB, positives. */
    struct Meter { float sib = 0, peaks = 0, body = 0, in = 0, clean = 0; std::array<float, 5> bands {}; };

    void prepare (double newRate)
    {
        rate = newRate;
        denoiser.prepare (rate); gate.prepare (rate); impact.prepare (rate); shine.prepare (rate); deEsser.prepare (rate); finalEsser.prepare (rate); leveller.prepare (rate);
        twin.prepare (rate); guard.prepare (rate);
        for (auto* g : { &input, &cutFreq, &cutMix, &drive, &twinMix, &output }) g->prepare (rate);
        for (auto& g : gains) g.prepare (rate);
        for (auto& g : freqs) g.prepare (rate);
        dc.set (Biquad::highPass (rate, 8));
        flavour (type);
        for (size_t i = 0; i < 2; ++i) gritOut[i].set (Biquad::lowPass (rate * factor, 7000, cutQ[i]));
        voiceUp = coefficient (0.150, rate); voiceDown = coefficient (1.2, rate);
        resume.prepare (rate, 0.010);
        reset();
    }
    /** Environ 3 ms, plus l'anticipation de la gate, plus 21 ms quand la réduction de bruit travaille. */
    int latency() const { return fixedLatency + gate.latency() + (denoising ? denoiser.latency() : 0); }
    static constexpr int fixedLatency = 2 * interpolatorDelay + PeakGuard::ahead;
    static int latencyFor (const Settings& s, double rate) { return fixedLatency + Gate::latencyFor (s.gate, rate) + (denoises (s) ? denoiserSize (rate) : 0); }
    int longestLatency() const { return fixedLatency + Gate::longest (rate) + denoiser.latency(); }
    static bool denoises (const Settings& s) { return s.cleanOn && s.denoise > 0.005f; }
    void setProfile (const NoiseProfile& p) { denoiser.setProfile (p); }

    void reset()
    {
        denoiser.reset(); gate.reset(); deEsser.reset(); finalEsser.reset(); leveller.reset(); impact.reset(); shine.reset(); twin.reset(); dc.reset(); guard.reset();
        for (auto& b : warmIn) b.reset();
        for (auto& b : warmOut) b.reset();
        for (auto& b : gritOut) b.reset();
        bump.reset();
        for (auto& b : cut) b.reset();
        for (auto& b : bands) b.reset();
        for (auto& c : up) c.reset();
        for (auto& c : down) c.reset();
        resume.value = resume.target = 1; voice = usual * usual; snap = true;
    }

    void beginBlock (const Settings& s)
    {
        input.target = toGain (s.inputDb); output.target = toGain (s.outputDb);
        cutMix.target = s.cleanOn ? 1.0f : 0.0f; cutFreq.target = s.cutHz;
        const auto before = gate.latency();
        gate.set (s.cleanOn, s.gateDb, s.gateDepth, s.gate);
        if (gate.latency() != before && ! snap) resume.value = 0; // l'anticipation change le retard : on revient en fondu
        guard.ceiling = ceilingOf (s.ceilingDb);
        listenSib = s.listenSib; listenNoise = s.listenNoise;
        if (denoises (s) != denoising)
        {
            denoising = ! denoising;
            denoiser.reset();
            if (! snap) resume.value = 0; // le retard change : on revient en fondu
        }
        denoiser.setAmount (s.denoise);
        impact.set (s.shineOn ? s.impact : 0, snap);
        shine.set (s.shineOn ? s.bright : 0, s.shineOn ? s.air : 0, snap);
        // Deux passages, comme chez beaucoup d'ingénieurs : un léger avant la compression, le principal après, parce que la compression fait remonter les S.
        deEsser.set (s.cleanOn, s.sib, s.sibHz, snap, firstPass); finalEsser.set (s.cleanOn, s.sib, s.sibHz, snap, 1 - firstPass);
        vintage = s.compOn && s.compStyle == 1;
        leveller.set (s.compOn, s.comp, s.attackMs, vintage, snap, s.peakReleaseMs, s.parallel);
        if (s.warmType != type)
        {
            flavour (s.warmType);
            for (auto& b : warmIn) b.reset();
            for (auto& b : warmOut) b.reset();
            if (! snap) resume.value = 0; // autre caractère : on y passe en fondu
        }
        for (size_t b = 0; b < 4; ++b) { gains[b].target = s.toneOn ? s.eqDb[b] : 0; freqs[b].target = s.eqHz[b]; }
        drive.target = s.shineOn ? fullDrive * s.warm : 0;
        twinMix.target = s.shineOn ? 0.75f * s.twin : 0;
        if (snap)
        {
            for (auto* g : { &input, &cutFreq, &cutMix, &drive, &twinMix, &output }) g->snap();
            for (size_t b = 0; b < 4; ++b) { gains[b].snap(); freqs[b].snap(); tune (b); }
            tuneCut(); tuneWarmth();
        }
        snap = false;
    }

    Meter process (float* f)
    {
        const auto update = (++tick & 15) == 0;
        for (size_t b = 0; b < 4; ++b)
        {
            if (gains[b].moving() || freqs[b].moving()) { gains[b].next(); freqs[b].next(); dirty[b] = true; }
            if (update && dirty[b]) tune (b);
        }
        if (cutFreq.moving()) { cutFreq.next(); cutDirty = true; }
        if (update && cutDirty) tuneCut();

        const auto in = input.next(), mix = cutMix.next();
        Meter m;
        m.in = in * std::max (std::abs (f[0]), std::abs (f[1]));
        float heard[2] {}; // ce que retirent le débruitage et le de-esser, pour les écouter seuls
        if (denoising)
        {
            denoiser.process (f); // avant l'entrée : le bruit appris reste valable quel que soit le gain
            if (listenNoise) for (int c = 0; c < 2; ++c) heard[c] += in * denoiser.removed[c];
        }
        for (int c = 0; c < 2; ++c)
        {
            const double x = f[c] * in;
            const auto low = cut[1].process (cut[0].process (x, c), c);
            f[c] = (float) (x + mix * (low - x));
        }
        const auto open = 1 - std::min (1.0f, gate.process (f) / 12);
        m.clean = std::max (std::abs (f[0]), std::abs (f[1]));
        const float sibIn[2] { f[0], f[1] };
        m.sib = deEsser.process (f);
        if (listenSib) for (int c = 0; c < 2; ++c) heard[c] += sibIn[c] - f[c];
        for (int c = 0; c < 2; ++c) f[c] = (float) bands[1].process (f[c], c);
        const auto r = leveller.process (f);
        m.peaks = r.peaks; m.body = r.body;
        const float sibLate[2] { f[0], f[1] };
        m.sib += finalEsser.process (f); // avant les boosts de présence et d'aigu
        if (listenSib) for (int c = 0; c < 2; ++c) heard[c] += sibLate[c] - f[c];

        for (int c = 0; c < 2; ++c)
            for (size_t b : { (size_t) 0, (size_t) 2, (size_t) 3 }) f[c] = (float) bands[b].process (f[c], c);
        impact.process (f, open, m.bands.data());
        shine.process (f, open, m.bands.data() + 3);

        if (drive.moving()) { drive.next(); if (update || ! drive.moving()) tuneWarmth(); }
        if (type == 1 && taped) for (int c = 0; c < 2; ++c) f[c] = (float) bump.process (f[c], c);
        // Couleur de la compression Vintage : jusqu'à 1 % d'harmoniques sur une voix pleine, quand les étages travaillent fort.
        const auto grit = vintage ? 2.2f * std::min (1.0f, m.peaks / 12) : 0.0f, glow = vintage ? 0.2f * std::min (1.0f, m.body / 10) : 0.0f;
        const auto coloured = grit > 1.0e-3f || glow > 1.0e-4f;
        const auto clean = std::max (std::min (1.0f, 10 * drive.value), vintage ? 1.0f : 0.0f); // sans saturation, pas de composante continue à retirer
        // La saturation suit le niveau moyen de la voix : même couleur chuchotée ou chantée fort, jamais l'effet d'un micro qui sature.
        const auto e = std::max (f[0] * f[0], f[1] * f[1]);
        voice = std::clamp (e + (e > voice ? voiceUp : voiceDown) * (voice - e), 1.0e-5f, 1.0f);
        const auto fit = std::min (usual / std::sqrt (voice), 12.0f), back = 1 / fit;
        for (int c = 0; c < 2; ++c)
        {
            auto fine = up[(size_t) c].process (f[c]);
            for (auto& v : fine)
            {
                // Seul le corps de la voix est saturé, et les harmoniques s'arrêtent vers 5 kHz : épais, jamais grésillant.
                const auto low = (float) warmIn[1].process (warmIn[0].process (v, c), c);
                auto add = (float) warmOut[1].process (warmOut[0].process (back * warmth (fit * low) - low, c), c);
                if (coloured)
                {
                    const auto x = fit * v;
                    auto h = glow * x * x / (1 + x * x);
                    if (grit > 1.0e-3f) h += std::tanh (grit * x) / grit - x;
                    add += (float) gritOut[1].process (gritOut[0].process (back * h, c), c);
                }
                v += add;
            }
            const auto y = down[(size_t) c].process (fine);
            f[c] = y + clean * ((float) dc.process (y, c) - y);
        }

        const auto ga = twinMix.next(), out = output.next() * resume.next();
        float a[2];
        twin.process (0.5f * (f[0] + f[1]), a, ga != 0); // sans doublure, inutile de lire les deux voix
        for (int c = 0; c < 2; ++c) f[c] = out * (f[c] + ga * a[c]);
        if (listenSib || listenNoise) for (int c = 0; c < 2; ++c) f[c] = resume.value * heard[c];
        guard.process (f);
        return m;
    }

private:
    void tune (size_t b) { bands[b].set (eqCoefs ((int) b, rate, freqs[b].value, gains[b].value)); dirty[b] = false; }
    void tuneCut() { for (size_t i = 0; i < 2; ++i) cut[i].set (Biquad::highPass (rate, cutFreq.value, cutQ[i])); cutDirty = false; }
    void flavour (int t)
    {
        type = t; taste = Flavour::of (t, rate * factor);
        for (size_t i = 0; i < 2; ++i) { warmIn[i].set (taste.in[i]); warmOut[i].set (taste.out[i]); }
        tuneWarmth();
    }
    void tuneWarmth()
    {
        warmth = Warmth::of (taste.drive * drive.value, taste.lean);
        taped = type == 1 && drive.value > 1.0e-3f;
        if (type == 1) bump.set (Biquad::bell (rate, headBumpHz, headBumpDb * drive.value / fullDrive, 0.9));
    }

    double rate = 44100;
    std::array<Biquad, 2> cut;
    std::array<Biquad, 4> bands;
    Biquad dc;
    Denoiser denoiser;
    Gate gate;
    DeEsser deEsser, finalEsser;
    static constexpr float firstPass = 0.3f;
    Leveller leveller;
    Warmth warmth;
    std::array<Upsampler, 2> up;
    std::array<Downsampler, 2> down;
    Impact impact;
    Shine shine;
    std::array<Biquad, 2> warmIn, warmOut, gritOut;
    Biquad bump;
    Flavour taste;
    int type = 0;
    bool vintage = false, taped = false;
    Twin twin;
    PeakGuard guard;
    Glide input, cutFreq, cutMix, drive, twinMix, output, resume;
    std::array<Glide, 4> gains, freqs;
    std::array<bool, 4> dirty {};
    bool cutDirty = false, snap = true, denoising = false, listenSib = false, listenNoise = false;
    static constexpr float usual = 0.14f; // niveau efficace d'une voix à -18 LUFS
    float voice = 0, voiceUp = 0, voiceDown = 0;
    unsigned tick = 0;
};
}
