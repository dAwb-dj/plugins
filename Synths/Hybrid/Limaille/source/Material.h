#pragma once
#include <dsp/Simd.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include "Fft.h"
#include "Spec.h"

/** Les sons enregistrés que lisent les moteurs Sample, Multisample, Granular et Spectral. Sans JUCE.
    Tout est préparé hors du thread audio ; une fois montré au moteur, plus rien ne change. */
namespace limaille
{
using namespace shared::simd;

/** Un enregistrement, avec des versions de moins en moins aiguës (une par octave) pour le lire vite sans repliement. */
struct Clip
{
    static constexpr int pad = 8, most = 7;
    std::vector<f2> level[most]; int levels = 0, length = 0; float rate = 48000; bool mono = true;

    const f2* data (int l) const { return level[l].data() + pad; }
    int lengthOf (int l) const { return (int) level[l].size() - 2 * pad; }
    /** Version à lire pour avancer de « step » échantillons d'origine par échantillon rendu. */
    int levelFor (float step) const { step = std::abs (step); auto l = 0; while (step > 1.35f && l + 1 < levels) { step *= 0.5f; ++l; } return l; }

    static std::shared_ptr<const Clip> make (const std::vector<f2>& sound, double sampleRate, int versions = most)
    {
        auto c = std::make_shared<Clip>(); c->rate = (float) sampleRate; c->length = (int) sound.size();
        for (const auto& s : sound) if (s.x != s.y) { c->mono = false; break; }
        const auto keep = [&] (const std::vector<f2>& v) { auto& to = c->level[c->levels++]; to.assign (v.size() + 2 * pad, f2 (0.0f)); std::copy (v.begin(), v.end(), to.begin() + pad); };
        keep (sound); auto from = sound;
        // Demi-bande : sinus cardinal fenêtré, 47 points, dont la moitié sont nuls.
        constexpr int half = 23; float taps[half + 1]; auto total = 0.0;
        for (int k = 0; k <= half; ++k) { const auto x = 1.5707963 * k; const auto w = 0.42 + 0.5 * std::cos (3.14159265 * k / (half + 1)) + 0.08 * std::cos (6.2831853 * k / (half + 1)); taps[k] = (float) ((k == 0 ? 1.0 : std::sin (x) / x) * w); total += (k == 0 ? 1 : 2) * taps[k]; }
        for (auto& t : taps) t = (float) (t / total);
        while (c->levels < versions && from.size() > 256)
        {
            std::vector<f2> next ((from.size() + 1) / 2); const auto n = (int) from.size(); const auto at = [&] (int i) { return i < 0 || i >= n ? f2 (0.0f) : from[(size_t) i]; };
            for (int i = 0; i < (int) next.size(); ++i) { auto sum = f2 (taps[0]) * at (2 * i); for (int k = 1; k <= half; k += 2) sum += f2 (taps[k]) * (at (2 * i - k) + at (2 * i + k)); next[(size_t) i] = sum; }
            keep (next); from = std::move (next);
        }
        return c;
    }
};

/** Quatre points, courbe d'Hermite. « x » en échantillons de cette version ; hors du son, le silence. */
inline f2 readSmooth (const f2* d, int length, double x)
{
    if (! (x > -3.0 && x < (double) length + 2.0)) return f2 (0.0f);
    const auto i = (int) std::floor (x); const auto f = f2 ((float) (x - i));
    const auto a = d[i - 1], b = d[i], c = d[i + 1], e = d[i + 2];
    const auto c1 = f2 (0.5f) * (c - a), c2 = a - f2 (2.5f) * b + f2 (2.0f) * c - f2 (0.5f) * e, c3 = f2 (0.5f) * (e - a) + f2 (1.5f) * (b - c);
    return ((c3 * f + c2) * f + c1) * f + b;
}

/** Une zone : quelles notes et quelles vélocités jouent quel enregistrement, et comment. */
struct Zone
{
    std::shared_ptr<const Clip> clip;
    int lowKey = 0, highKey = 127, lowVelocity = 0, highVelocity = 127, turn = 1, turns = 1;
    float root = 60, gain = 1, pan = 0, track = 1, lowChance = 0, highChance = 1;
    int start = 0, end = 0, loopStart = 0, loopEnd = 0; bool loop = false;
};

/** Analyse spectrale : une image tous les 512 échantillons. Autour de chaque sommet du spectre, une région qui se déplace d'un bloc. */
struct Spectrum
{
    static constexpr int size = 2048, bins = size / 2 + 1, hop = 512, bands = 129;
    struct Peak { uint16_t bin, low, high; float omega, phase, level; };
    int frames = 0; bool mono = true, cut = false; float rate = 48000;
    std::vector<f2> left, right; std::vector<Peak> peaks; std::vector<int> first; std::vector<float> envelope; std::vector<uint8_t> strikes;

    static const Fft& fft() { static const Fft f (size); return f; }
    static const std::vector<float>& window() { static const auto w = [] { std::vector<float> v ((size_t) size); for (int i = 0; i < size; ++i) v[(size_t) i] = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / size); return v; }(); return w; }

    static std::unique_ptr<const Spectrum> make (const Clip& clip)
    {
        auto s = std::make_unique<Spectrum>(); constexpr double longest = 30; const auto limit = (int) (longest * clip.rate);
        s->cut = clip.length > limit; const auto length = std::min (clip.length, limit); s->rate = clip.rate; s->mono = clip.mono; s->frames = length / hop + 1;
        const auto count = (size_t) s->frames * bins; s->left.resize (count); if (! s->mono) s->right.resize (count);
        s->envelope.resize ((size_t) s->frames * bands); s->strikes.assign ((size_t) s->frames, 0); s->first.push_back (0);
        const auto* d = clip.data (0); const auto& w = window(); std::vector<float> re (size), im (size), power (bins), before (bins, 0.0f), sum (bins + 1);
        std::vector<f2> later (bins); std::vector<float> flux;
        const auto transform = [&] (int centre) { for (int i = 0; i < size; ++i) { const auto at = centre - size / 2 + i; const auto v = at < 0 || at >= length ? f2 (0.0f) : d[at]; re[(size_t) i] = v.x * w[(size_t) i]; im[(size_t) i] = v.y * w[(size_t) i]; } fft().run (re.data(), im.data(), -1); };
        // Les deux canaux passent dans une seule transformée complexe, puis se séparent par symétrie.
        const auto split = [&] (int k, f2& l, f2& r) { const auto m = (size - k) & (size - 1); const float a = re[(size_t) k], b = im[(size_t) k], c = re[(size_t) m], e = im[(size_t) m]; l = f2 { 0.5f * (a + c), 0.5f * (b - e) }; r = f2 { 0.5f * (b + e), 0.5f * (c - a) }; };
        for (int f = 0; f < s->frames; ++f)
        {
            constexpr int gap = 128; auto* l = s->left.data() + (size_t) f * bins; auto* r = s->mono ? nullptr : s->right.data() + (size_t) f * bins;
            transform (f * hop + gap); for (int k = 0; k < bins; ++k) { f2 a, b; split (k, a, b); later[(size_t) k] = a + b; }
            transform (f * hop); auto top = 0.0f, rise = 0.0f, all = 1.0e-9f;
            for (int k = 0; k < bins; ++k)
            {
                // La fenêtre est centrée : ce demi-tour par case remet la phase au centre de l'image.
                f2 a, b; split (k, a, b); if (k & 1) { a = -a; b = -b; later[(size_t) k] = -later[(size_t) k]; }
                l[k] = a; if (r != nullptr) r[k] = b;
                const auto p = a.x * a.x + a.y * a.y + b.x * b.x + b.y * b.y; power[(size_t) k] = p; top = std::max (top, p); const auto m = std::sqrt (p); rise += std::max (0.0f, m - before[(size_t) k]); all += m; before[(size_t) k] = m;
            }
            flux.push_back (rise / all);
            // Enveloppe du timbre : énergie moyenne autour de chaque bande, en octaves.
            sum[0] = 0; for (int k = 0; k < bins; ++k) sum[(size_t) k + 1] = sum[(size_t) k] + power[(size_t) k];
            for (int b = 0; b < bands; ++b) { const auto k = b * 8, lo = std::max (0, k - 11), hi = std::min (bins, k + 12); s->envelope[(size_t) (f * bands + b)] = 0.5f * std::log2 ((sum[(size_t) hi] - sum[(size_t) lo]) / (float) (hi - lo) + 1.0e-9f); }
            // Sommets et leurs régions, coupées au creux entre deux sommets.
            const auto begin = s->peaks.size(); const auto least = std::max (top * 1.0e-9f, 1.0e-10f);
            for (int k = 1; k < bins - 2; ++k)
            {
                const auto p = power[(size_t) k]; if (p < least || p < power[(size_t) k - 1] || p <= power[(size_t) k + 1] || (k > 1 && p < power[(size_t) k - 2]) || p <= power[(size_t) k + 2]) continue;
                const auto x = l[k] + (r != nullptr ? r[k] : l[k]), y = later[(size_t) k]; const auto now = std::atan2 (x.y, x.x), next = std::atan2 (y.y, y.x);
                const auto centre = 6.2831853f * (float) k / size, expected = centre * gap; auto away = next - now - expected; away -= 6.2831853f * std::round (away / 6.2831853f);
                s->peaks.push_back ({ (uint16_t) k, 0, 0, centre + away / gap, now, std::sqrt (p) });
            }
            for (auto i = begin; i < s->peaks.size(); ++i)
            {
                auto& p = s->peaks[i]; if (i == begin) p.low = 0;
                if (i + 1 == s->peaks.size()) p.high = bins - 1;
                else { auto& q = s->peaks[i + 1]; auto valley = (int) p.bin; for (int k = p.bin; k < q.bin; ++k) if (power[(size_t) k] < power[(size_t) valley]) valley = k; p.high = (uint16_t) valley; q.low = (uint16_t) (valley + 1); }
            }
            s->first.push_back ((int) s->peaks.size());
        }
        for (size_t f = 1; f + 1 < flux.size(); ++f) s->strikes[f] = flux[f] > 0.45f && flux[f] >= flux[f - 1] && flux[f] > flux[f + 1];
        s->strikes[0] = 1; return s;
    }
};

/** Ce qu'un oscillateur a chargé : une zone pour Sample, plusieurs pour un instrument, et l'analyse si le moteur Spectral la demande. */
class Material
{
public:
    const uint32_t serial = [] { static std::atomic<uint32_t> next { 0 }; return ++next; }(); // une adresse mémoire peut resservir, pas ce numéro
    std::string name; std::vector<Zone> zones; bool instrument = false;
    // Lu dans le fichier : proposé aux réglages au moment de l'import.
    float root = 60; bool hasLoop = false; float loopStart = 0, loopEnd = 1;
    std::string note;                                       // ce que l'utilisateur doit savoir (son coupé, zones absentes)
    std::vector<int> hits;                                  // attaques trouvées dans le premier son
    static constexpr int columns = 512; std::vector<f2> overview; // creux et sommet par colonne

    const Clip& clip() const { return *zones[0].clip; }
    const Spectrum* spectrum() const { return shown.load (std::memory_order_acquire); }
    void analyse() const { const std::lock_guard<std::mutex> lock (working); if (analysis == nullptr && ! zones.empty()) { analysis = Spectrum::make (clip()); shown.store (analysis.get(), std::memory_order_release); } }

    /** À appeler une fois les zones posées. */
    void finish()
    {
        for (auto& z : zones) { if (z.end <= 0 || z.end > z.clip->length) z.end = z.clip->length; z.start = std::clamp (z.start, 0, std::max (0, z.end - 1)); if (z.loopEnd <= z.loopStart || z.loopEnd > z.clip->length) z.loop = false; }
        const auto& c = clip(); const auto* d = c.data (0); overview.assign (columns, f2 (0.0f)); auto top = 1.0e-6f;
        for (int k = 0; k < columns; ++k) { auto low = 0.0f, high = 0.0f; for (auto i = (int64_t) k * c.length / columns, e = std::max (i + 1, (int64_t) (k + 1) * c.length / columns); i < e && i < c.length; ++i) { const auto m = 0.5f * (d[i].x + d[i].y); low = std::min (low, m); high = std::max (high, m); } overview[(size_t) k] = { low, high }; top = std::max ({ top, high, -low }); }
        for (auto& o : overview) o /= f2 (top);
        findHits();
    }

private:
    /** Attaques : l'énergie d'une tranche de 5 ms bondit par rapport aux 40 ms d'avant. */
    void findHits()
    {
        hits.assign (1, 0); const auto& c = clip(); const auto* d = c.data (0); const auto step = std::max (32, (int) (0.005f * c.rate)); std::vector<float> loud; auto last = f2 (0.0f); auto most = 1.0e-9f;
        for (int at = 0; at + step <= c.length; at += step) { auto e = 0.0f; for (int i = 0; i < step; ++i) { const auto v = d[at + i] - f2 (0.7f) * last; last = d[at + i]; e += v.x * v.x + v.y * v.y; } loud.push_back (e / (float) step); most = std::max (most, loud.back()); }
        auto since = 0;
        for (size_t i = 1; i < loud.size() && hits.size() < 64; ++i)
        {
            auto before = 0.0f; const auto from = i > 8 ? i - 8 : 0; for (auto k = from; k < i; ++k) before += loud[k] / (float) (i - from);
            if ((int) i - since > 10 && loud[i] > 1.0e-4f * most && loud[i] > 6 * before) { hits.push_back (std::max (0, (int) i * step - step / 2)); since = (int) i; }
        }
    }
    mutable std::mutex working; mutable std::unique_ptr<const Spectrum> analysis; mutable std::atomic<const Spectrum*> shown { nullptr };
};
}
