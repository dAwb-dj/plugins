#pragma once
#include <dsp/Loudness.h>
#include "Denoiser.h"
#include "Dynamics.h"

namespace luette
{
/** Ce que l'écoute apprend d'un extrait. Une valeur à zéro n'a pas pu être mesurée. */
struct VoiceFacts
{
    float lufs = silence;      // volume perçu
    float lowestNoteHz = 0;    // note grave de la voix
    float sibilantHz = 0;      // hauteur moyenne des sifflantes
    float floorDb = 0;         // bruit entre les phrases, même échelle que les seuils ; 0 si aucun silence entendu
    float gapDb = 0;           // écart entre la voix et ce bruit
    NoiseProfile noise;        // couleur de ce bruit
    float hissDb = 0;          // force des sifflantes par rapport à la voix ; 0 si aucune entendue
    float spreadDb = 0;        // écart entre les passages forts et faibles de la voix

    /** Timbre moyen de la voix, par sixième d'octave à partir de 100 Hz, en puissance. */
    static constexpr int tones = 44;
    std::array<double, tones> timbre {};
    static double toneHz (int i) { return 100 * std::pow (2.0, i / 6.0); }
    /** Niveau moyen par tiers d'octave entre deux fréquences. */
    float band (double low, double high) const
    {
        double sum = 0; auto n = 0;
        for (int i = 0; i < tones; ++i) if (const auto hz = toneHz (i); hz >= low && hz <= high) { sum += timbre[(size_t) i]; ++n; }
        return n > 0 && sum > 0 ? (float) (10 * std::log10 (2 * sum / n)) : -200.0f;
    }
    bool hasTimbre() const { return band (500, 1600) > -150; }
};

inline float percentile (std::vector<float>& v, double share)
{
    if (v.empty()) return 0;
    const auto at = v.begin() + (long) ((double) (v.size() - 1) * share);
    std::nth_element (v.begin(), at, v.end());
    return *at;
}

/** Cherche les pauses : des passages de 200 ms dont même la tranche la plus forte est faible.
    Les plus calmes donnent le bruit de fond et sa couleur. Un silence numérique n'apprend rien. */
inline void learnNoise (VoiceFacts& facts, const std::vector<float>& x, const std::vector<float>& levels, float loud, size_t hop, double rate)
{
    constexpr size_t span = 8;
    if (levels.size() < span) return;
    auto quietest = 200.0f;
    std::vector<float> tops (levels.size() - span + 1, 200.0f);
    for (size_t i = 0; i < tops.size(); ++i)
    {
        const auto [low, high] = std::minmax_element (levels.begin() + (long) i, levels.begin() + (long) (i + span));
        if (*low > -95) { tops[i] = *high; quietest = std::min (quietest, *high); }
    }
    if (quietest > 100 || loud - quietest < 9) return;
    facts.floorDb = quietest; facts.gapDb = loud - quietest;

    const auto size = denoiserSize (rate); const auto n = (size_t) size;
    Fourier fft; fft.prepare (size);
    std::vector<std::complex<float>> work (n);
    std::vector<double> sum (n / 2 + 1, 0.0);
    auto frames = 0; auto next = (size_t) 0;
    for (size_t i = 0; i < tops.size(); ++i)
    {
        if (tops[i] > quietest + 3) continue;
        for (auto start = std::max (next, i * hop); start + n <= (i + span) * hop && start + n <= x.size(); start += n / 2)
        {
            for (size_t k = 0; k < n; ++k) work[k] = x[start + k] * (float) std::sin (pi * ((double) k + 0.5) / size);
            fft.run (work.data(), false);
            for (size_t k = 0; k < sum.size(); ++k) sum[k] += std::norm (work[k]);
            ++frames; next = start + n / 2;
        }
    }
    if (frames < 4) return;
    std::array<double, NoiseProfile::points> total {}; std::array<int, NoiseProfile::points> hits {};
    for (size_t k = 1; k < sum.size(); ++k)
    {
        const auto p = (size_t) std::clamp ((int) std::lround (NoiseProfile::position ((double) k * rate / size)), 0, NoiseProfile::points - 1);
        total[p] += sum[k] / frames; ++hits[p];
    }
    auto last = NoiseProfile::none;
    for (size_t p = 0; p < total.size(); ++p)
    {
        if (hits[p] > 0) last = (float) (10 * std::log10 (total[p] / hits[p] / (size / 2 * rate) + 1.0e-20));
        facts.noise.db[p] = last;
    }
    const auto first = std::find_if (hits.begin(), hits.end(), [] (int h) { return h > 0; }) - hits.begin();
    for (long p = 0; p < first; ++p) facts.noise.db[(size_t) p] = facts.noise.db[(size_t) first];
}

/** Timbre moyen pendant que la voix chante ou parle, et écart entre ses passages forts et faibles. */
inline void learnVoice (VoiceFacts& facts, const std::vector<float>& x, size_t length, const std::vector<float>& levels, float loud, size_t hop, double rate)
{
    const auto size = 4 * denoiserSize (rate); const auto n = (size_t) size;
    Fourier fft; fft.prepare (size);
    std::vector<std::complex<float>> work (n);
    auto frames = 0;
    for (size_t start = 0; start + n <= length; start += n / 2)
    {
        if (levels[std::min (levels.size() - 1, (start + n / 2) / hop)] < loud - 22) continue;
        for (size_t k = 0; k < n; ++k) work[k] = x[start + k] * (float) std::sin (pi * ((double) k + 0.5) / size);
        fft.run (work.data(), false);
        // Les sifflantes ont leur propre traitement : elles ne comptent pas dans le timbre.
        auto body = 0.0, hiss = 0.0;
        for (size_t k = 1; k < n / 2; ++k) ((double) k * rate / size < 4000 ? body : hiss) += std::norm (work[k]);
        if (hiss > 0.5 * body) continue;
        ++frames;
        for (int i = 0; i < VoiceFacts::tones; ++i)
        {
            const auto edge = [&] (double at) { return VoiceFacts::toneHz (0) * std::pow (2.0, at / 6) * size / rate; };
            const auto from = (size_t) std::lround (edge (i - 0.5)), to = std::max (from + 1, (size_t) std::lround (edge (i + 0.5)));
            for (auto k = from; k < to && k < n / 2; ++k) facts.timbre[(size_t) i] += std::norm (work[k]);
        }
    }
    for (auto& t : facts.timbre) t /= std::max (1, frames);

    std::vector<float> steps;
    for (size_t i = 0; i + 8 <= levels.size(); i += 4)
        if (const auto top = *std::max_element (levels.begin() + (long) i, levels.begin() + (long) (i + 8)); top > loud - 22) steps.push_back (top);
    facts.spreadDb = percentile (steps, 0.92) - percentile (steps, 0.2);
}

/** Analyse hors temps réel d'un extrait mono. */
inline VoiceFacts analyseVoice (const std::vector<float>& x, size_t length, double rate)
{
    VoiceFacts facts;
    length = std::min (length, x.size());
    const auto hop = (size_t) (rate * 0.025);
    if (length < hop * 40) return facts;

    LoudnessMeter meter; meter.prepare (rate);
    for (size_t i = 0; i < length; ++i) meter.process (x[i], x[i]);
    facts.lufs = meter.integrated();

    // Niveau par tranche de 25 ms, graves de manipulation retirés. Les silences numériques ne comptent pas comme du bruit.
    Biquad rumble, treble, top; rumble.set (Biquad::highPass (rate, 70)); treble.set (Biquad::highPass (rate, 3500)); top.set (Biquad::lowPass (rate, 13000));
    std::vector<float> levels, heard, hiss, hissLevels;
    for (size_t start = 0; start + hop <= length; start += hop)
    {
        double all = 0, high = 0, next = 0; auto last = 0.0;
        for (size_t i = start; i < start + hop; ++i)
        {
            const auto v = rumble.process (x[i], 0), h = top.process (treble.process (x[i], 0), 0);
            all += v * v; high += h * h; next += h * last; last = h;
        }
        const auto db = powerDb ((float) (all / (double) hop));
        levels.push_back (db);
        if (db > -95) heard.push_back (db);
        // Une sifflante a l'essentiel de son énergie dans l'aigu ; sa hauteur se lit sur la ressemblance entre échantillons voisins.
        if (db > facts.lufs - 25 && high > 0.4 * all && high > 0)
        {
            hissLevels.push_back (db);
            hiss.push_back ((float) (std::acos (std::clamp (next / high, -1.0, 1.0)) * rate / (2 * pi)));
        }
    }
    const auto loud = percentile (heard, 0.9);
    learnNoise (facts, x, levels, loud, hop, rate);
    learnVoice (facts, x, length, levels, loud, hop, rate);
    if (hiss.size() >= 5) { facts.sibilantHz = percentile (hiss, 0.5); facts.hissDb = std::min (-0.1f, percentile (hissLevels, 0.75) - loud); }

    // Note chantée ou parlée : méthode YIN sur le signal ramené à environ 4 kHz.
    const auto step = (size_t) std::max (1.0, std::floor (rate / 4000)); const auto slow = rate / (double) step;
    Biquad smooth[2]; for (auto& s : smooth) s.set (Biquad::lowPass (rate, 800));
    std::vector<float> y; y.reserve (length / step + 1);
    for (size_t i = 0; i < length; ++i) { const auto v = smooth[1].process (smooth[0].process (x[i], 0), 0); if (i % step == 0) y.push_back ((float) v); }
    const auto window = (size_t) (0.035 * slow), shortest = (size_t) (slow / 600), longest = (size_t) (slow / 65);
    std::vector<float> notes, d (longest + 2);
    for (size_t start = 0; start + window + longest + 2 < y.size(); start += (size_t) (0.03 * slow))
    {
        const auto frame = (size_t) ((double) (start * step) / (double) hop);
        if (frame >= levels.size() || levels[frame] < loud - 15) continue;
        double running = 0; d[0] = 1;
        for (size_t lag = 1; lag <= longest + 1; ++lag)
        {
            double sum = 0;
            for (size_t i = 0; i < window; ++i) { const double e = y[start + i] - y[start + i + lag]; sum += e * e; }
            running += sum; d[lag] = running > 0 ? (float) (sum * (double) lag / running) : 1.0f;
        }
        for (size_t lag = std::max<size_t> (2, shortest); lag <= longest; ++lag)
            if (d[lag] < 0.12f && d[lag] <= d[lag + 1]) { notes.push_back ((float) (slow / (double) lag)); break; }
    }
    if (notes.size() >= 15) facts.lowestNoteHz = percentile (notes, 0.1);
    return facts;
}

/** Réglages propres à une voix, déduits de l'analyse. */
struct VoiceFit { float inputDb, cutHz, sibHz, gateDb, denoise; };
inline constexpr float referenceLufs = -18; // niveau pour lequel les presets sont faits

inline VoiceFit fitVoice (const VoiceFacts& f, const VoiceFit& now)
{
    auto fit = now;
    fit.inputDb = std::clamp (referenceLufs - f.lufs, -24.0f, 36.0f);
    if (f.lowestNoteHz > 0) fit.cutHz = std::clamp (0.72f * f.lowestNoteHz, 50.0f, 180.0f);
    if (f.sibilantHz > 0) fit.sibHz = std::clamp (f.sibilantHz, 5000.0f, 10500.0f);
    // Le débruitage n'arrive que si le bruit s'entend sous la voix : il coûte 21 ms de retard.
    fit.denoise = f.noise.known() && f.gapDb < 52 ? std::clamp ((62 - f.gapDb) / 45, 0.3f, 0.85f) : 0.0f;
    // Seuil de la gate juste au-dessus du bruit. Débruité, il peut rester plus bas et mieux respecter les fins de mots.
    const auto margin = fit.denoise > 0 ? 4.0f : 9.0f;
    fit.gateDb = f.gapDb > 0 ? std::clamp (f.floorDb + fit.inputDb + std::min (margin, 0.45f * f.gapDb), Gate::off, -20.0f) : Gate::off;
    return fit;
}

/** Mode auto : tonalité, compression et de-ess déduits de la voix. La couleur reste une affaire de goût. */
struct VoiceMix
{
    std::array<float, 4> hz, db; // corps, boue, présence, aigus
    float comp, attackMs, sib;
};

inline VoiceMix mixVoice (const VoiceFacts& f)
{
    VoiceMix m { { 150, 350, 3200, 10000 }, { 0, -1.5f, 1, 0 }, 0.4f, 4, 0.45f };
    const auto half = [] (float v) { return std::round (2 * v) / 2; };
    if (f.hasTimbre())
    {
        // Repère : l'équilibre habituel d'une voix mixée, par rapport à son médium. On ne corrige que les deux tiers de l'écart.
        const auto middle = f.band (560, 1800);
        const auto gap = [&] (double low, double high, float usual) { return 0.65f * (middle + usual - f.band (low, high)); };
        const auto deep = f.lowestNoteHz < 200; // plus haut, la note elle-même vit dans ces bandes
        const auto lift = std::clamp ((f.lowestNoteHz - 110) / 18, 0.0f, 5.0f);
        m.db[0] = deep ? half (std::clamp (gap (std::max (105.0, 0.95 * f.lowestNoteHz), 230, 3 + lift), -4.0f, 3.5f)) : 0;
        m.db[1] = half (std::clamp (gap (250, 520, 3 + 0.7f * lift), deep ? -5.0f : -2.5f, 0.0f));
        m.db[2] = half (std::clamp (gap (2300, 5200, -8), -3.0f, 4.0f));
        m.db[3] = half (std::clamp (gap (8500, 13000, -12), -3.0f, 3.5f));
        // La bosse la plus marquée donne l'endroit exact où creuser.
        const auto bump = [&] (double low, double high, float otherwise)
        {
            auto best = -200.0f, where = otherwise;
            for (int i = 1; i + 1 < VoiceFacts::tones; ++i)
                if (const auto at = VoiceFacts::toneHz (i); at >= low && at <= high)
                    if (const auto v = f.band (at * 0.85, at * 1.18) + 1.5f * (float) std::log2 (at / low); v > best) { best = v; where = (float) at; }
            return where;
        };
        if (deep && m.db[1] < -0.5f) m.hz[1] = bump (270, 520, m.hz[1]);
        if (m.db[2] < -0.5f) m.hz[2] = bump (2300, 5000, m.hz[2]);
        // Un aigu noyé dans le souffle ne se remonte pas.
        if ((f.gapDb > 0 && f.gapDb < 35) || f.band (8500, 13000) < middle - 35) m.db[3] = std::min (m.db[3], 0.0f);
    }
    if (f.spreadDb > 0) m.comp = std::round (100 * std::clamp (0.40f + 0.03f * (f.spreadDb - 6), 0.35f, 0.65f)) / 100;
    if (f.hissDb < 0) m.sib = std::round (100 * std::clamp (0.45f + 0.03f * (f.hissDb + 10 + std::max (0.0f, m.db[2]) + std::max (0.0f, m.db[3])), 0.2f, 0.8f)) / 100;
    return m;
}
}
