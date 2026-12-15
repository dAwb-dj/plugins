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
    float cutHz = 80, gateDb = Gate::off, gateDepth = 40; // -80 : coupée
    float denoise = 0;                               // 0..1

    float sib = 0.45f, sibHz = 8000;                  // 0..1

    bool compOn = true;
    float comp = 0.4f, attackMs = 5;                 // 0..1

    bool toneOn = true;
    std::array<float, 4> eqHz { 180, 350, 3500, 11000 };
    std::array<float, 4> eqDb { 0, -2, 1, 0 };
    float warm = 0.2f;                               // 0..1

    bool shineOn = true;
    float impact = 0.2f, bright = 0.2f, air = 0.35f, twin = 0; // 0..1

    float outputDb = 0;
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

/** Saturation légèrement dissymétrique, comme une lampe. Les sons faibles gardent leur niveau. */
struct Warmth
{
    float drive = 0, bias = 0, offset = 0, scale = 1;
    static Warmth of (float drive)
    {
        Warmth w { drive, 0.25f * std::min (1.0f, drive), 0, 1 };
        w.offset = std::tanh (w.bias);
        if (drive > 1.0e-3f) w.scale = 1 / (drive * (1 - w.offset * w.offset));
        return w;
    }
    float operator() (float x) const { return drive < 1.0e-3f ? x : scale * (std::tanh (drive * x + bias) - offset); }
};
inline constexpr float fullDrive = 2.2f;

/** Garde la sortie sous -1 dB. Elle voit les pointes arriver et s'efface avant elles : la piste ne sature jamais la suite. */
class PeakGuard
{
public:
    static constexpr int ahead = 96; // 2 ms à 48 kHz
    static constexpr float ceiling = 0.891f;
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

/** La chaîne complète : nettoyage, sifflantes, compression, tonalité, éclat, chaleur, doublage.
    La boue est retirée avant la compression, pour qu'elle ne la déclenche pas ; le reste de la tonalité vient après. */
class VoiceEngine
{
public:
    /** Réductions en dB, positives. */
    struct Meter { float sib = 0, peaks = 0, body = 0, in = 0, clean = 0; std::array<float, 5> bands {}; };

    void prepare (double newRate)
    {
        rate = newRate;
        denoiser.prepare (rate); gate.prepare (rate); impact.prepare (rate); shine.prepare (rate); deEsser.prepare (rate); leveller.prepare (rate);
        twin.prepare (rate); guard.prepare (rate);
        for (auto* g : { &input, &cutFreq, &cutMix, &drive, &twinMix, &output }) g->prepare (rate);
        for (auto& g : gains) g.prepare (rate);
        for (auto& g : freqs) g.prepare (rate);
        dc.set (Biquad::highPass (rate, 8));
        for (size_t i = 0; i < 2; ++i) { warmIn[i].set (Biquad::lowPass (rate * factor, 1800, cutQ[i])); warmOut[i].set (Biquad::lowPass (rate * factor, 5000, cutQ[i])); }
        voiceUp = coefficient (0.150, rate); voiceDown = coefficient (1.2, rate);
        resume.prepare (rate, 0.010);
        reset();
    }
    /** Environ 3 ms, plus 21 ms quand la réduction de bruit travaille. */
    int latency() const { return fixedLatency + (denoising ? denoiser.latency() : 0); }
    static constexpr int fixedLatency = 2 * interpolatorDelay + PeakGuard::ahead;
    int longestLatency() const { return fixedLatency + denoiser.latency(); }
    static bool denoises (const Settings& s) { return s.cleanOn && s.denoise > 0.005f; }
    void setProfile (const NoiseProfile& p) { denoiser.setProfile (p); }

    void reset()
    {
        denoiser.reset(); gate.reset(); deEsser.reset(); leveller.reset(); impact.reset(); shine.reset(); twin.reset(); dc.reset(); guard.reset();
        for (auto& b : warmIn) b.reset();
        for (auto& b : warmOut) b.reset();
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
        gate.set (s.cleanOn, s.gateDb, s.gateDepth);
        if (denoises (s) != denoising)
        {
            denoising = ! denoising;
            denoiser.reset();
            if (! snap) resume.value = 0; // le retard change : on revient en fondu
        }
        denoiser.setAmount (s.denoise);
        impact.set (s.shineOn ? s.impact : 0, snap);
        shine.set (s.shineOn ? s.bright : 0, s.shineOn ? s.air : 0, snap);
        deEsser.set (s.cleanOn, s.sib, s.sibHz, snap);
        leveller.set (s.compOn, s.comp, s.attackMs, snap);
        for (size_t b = 0; b < 4; ++b) { gains[b].target = s.toneOn ? s.eqDb[b] : 0; freqs[b].target = s.eqHz[b]; }
        drive.target = s.shineOn ? fullDrive * s.warm : 0;
        twinMix.target = s.shineOn ? 0.75f * s.twin : 0;
        if (snap)
        {
            for (auto* g : { &input, &cutFreq, &cutMix, &drive, &twinMix, &output }) g->snap();
            for (size_t b = 0; b < 4; ++b) { gains[b].snap(); freqs[b].snap(); tune (b); }
            tuneCut(); warmth = Warmth::of (drive.value);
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
        if (denoising) denoiser.process (f); // avant l'entrée : le bruit appris reste valable quel que soit le gain
        for (int c = 0; c < 2; ++c)
        {
            const double x = f[c] * in;
            const auto low = cut[1].process (cut[0].process (x, c), c);
            f[c] = (float) (x + mix * (low - x));
        }
        const auto open = 1 - std::min (1.0f, gate.process (f) / 12);
        m.clean = std::max (std::abs (f[0]), std::abs (f[1]));
        m.sib = deEsser.process (f);
        for (int c = 0; c < 2; ++c) f[c] = (float) bands[1].process (f[c], c);
        const auto r = leveller.process (f);
        m.peaks = r.peaks; m.body = r.body;

        for (int c = 0; c < 2; ++c)
            for (size_t b : { (size_t) 0, (size_t) 2, (size_t) 3 }) f[c] = (float) bands[b].process (f[c], c);
        impact.process (f, open, m.bands.data());
        shine.process (f, open, m.bands.data() + 3);

        if (drive.moving()) warmth = Warmth::of (drive.next());
        const auto clean = std::min (1.0f, 10 * drive.value); // sans saturation, pas de composante continue à retirer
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
                v += (float) warmOut[1].process (warmOut[0].process (back * warmth (fit * low) - low, c), c);
            }
            const auto y = down[(size_t) c].process (fine);
            f[c] = y + clean * ((float) dc.process (y, c) - y);
        }

        const auto ga = twinMix.next(), out = output.next() * resume.next();
        float a[2];
        twin.process (0.5f * (f[0] + f[1]), a, ga != 0); // sans doublure, inutile de lire les deux voix
        for (int c = 0; c < 2; ++c) f[c] = out * (f[c] + ga * a[c]);
        guard.process (f);
        return m;
    }

private:
    void tune (size_t b) { bands[b].set (eqCoefs ((int) b, rate, freqs[b].value, gains[b].value)); dirty[b] = false; }
    void tuneCut() { for (size_t i = 0; i < 2; ++i) cut[i].set (Biquad::highPass (rate, cutFreq.value, cutQ[i])); cutDirty = false; }

    double rate = 44100;
    std::array<Biquad, 2> cut;
    std::array<Biquad, 4> bands;
    Biquad dc;
    Denoiser denoiser;
    Gate gate;
    DeEsser deEsser;
    Leveller leveller;
    Warmth warmth;
    std::array<Upsampler, 2> up;
    std::array<Downsampler, 2> down;
    Impact impact;
    Shine shine;
    std::array<Biquad, 2> warmIn, warmOut;
    Twin twin;
    PeakGuard guard;
    Glide input, cutFreq, cutMix, drive, twinMix, output, resume;
    std::array<Glide, 4> gains, freqs;
    std::array<bool, 4> dirty {};
    bool cutDirty = false, snap = true, denoising = false;
    static constexpr float usual = 0.14f; // niveau efficace d'une voix à -18 LUFS
    float voice = 0, voiceUp = 0, voiceDown = 0;
    unsigned tick = 0;
};
}
