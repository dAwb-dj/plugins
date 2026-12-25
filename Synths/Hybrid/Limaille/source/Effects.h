#pragma once
#include <atomic>
#include <cstring>
#include <memory>
#include <mutex>
#include <dsp/Oversampling.h>
#include "Fft.h"
#include "Filter.h"

/** Les effets de Limaille, sans dépendance à JUCE. Tout travaille en stéréo par morceaux de 32 échantillons.
    La mémoire et les réponses impulsionnelles se préparent hors du thread audio (Rack::build) ; un effet pas encore prêt laisse passer le son. */
namespace limaille
{
constexpr float tau = 6.28318531f;
inline float dbToGain (float db) { return std::exp (db * 0.115129255f); }
/** Sinus d'une phase en cycles, erreur sous 0,1 %. */
inline float wave (float cycles) { cycles -= std::floor (cycles); const auto x = 2 * cycles - 1, y = 4 * x * (std::abs (x) - 1); return y * (0.775f + 0.225f * std::abs (y)); }
inline f2 toMid (f2 v) { return f2 (0.5f * (v.x + v.y)); }

struct FxFrame { float rate = 48000, bpm = 120; const float* v = nullptr; const float* raw = nullptr; int mode = 0; bool fresh = false; }; // v : valeurs en clair ; fresh : elles ont bougé

/** Cellule à variable d'état stéréo. */
struct Cell
{
    float g = 0, k = 1.41421356f, a1 = 1, a2 = 0, a3 = 0; f2 s1 = f2 (0.0f), s2 = f2 (0.0f), low = f2 (0.0f), band = f2 (0.0f);
    void tune (float hz, float rate, float damping = 1.41421356f, float scale = 1)
    { g = scale * std::tan (3.14159265f * std::clamp (hz, 5.0f, rate * 0.47f) / rate); k = damping; a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    void run (f2 x) { const auto v3 = x - s2; band = f2 (a1) * s1 + f2 (a2) * v3; low = s2 + f2 (a2) * s1 + f2 (a3) * v3; s1 = f2 (2.0f) * band - s1; s2 = f2 (2.0f) * low - s2; }
    f2 lowPass (f2 x) { run (x); return low; }
    f2 highPass (f2 x) { run (x); return x - f2 (k) * band - low; }
    f2 allPass (f2 x) { run (x); return x - f2 (2 * k) * band; }
    void reset() { s1 = s2 = low = band = f2 (0.0f); }
};
/** Un pôle : coupe-haut ou coupe-bas doux. */
struct Pole
{
    f2 s = f2 (0.0f); float c = 1;
    void tune (float hz, float rate) { c = 1 - std::exp (-tau * std::min (hz, rate * 0.49f) / rate); }
    f2 lowPass (f2 x) { s += f2 (c) * (x - s); return s; }
    f2 highPass (f2 x) { return x - lowPass (x); }
    void reset() { s = f2 (0.0f); }
};
/** Séparateur 24 dB par octave : grave + aigu gardent un niveau plat. */
struct Cross
{
    Cell a, b, c;
    void tune (float hz, float rate) { a.tune (hz, rate); b.tune (hz, rate); c.tune (hz, rate); }
    void run (f2 x, f2& low, f2& high) { const auto h = a.highPass (x); low = b.lowPass (a.low); high = c.highPass (h); }
    void reset() { a.reset(); b.reset(); c.reset(); }
};

/** Ligne à retard stéréo, longueur puissance de deux. Le retard se compte depuis le dernier échantillon écrit. */
class Line
{
public:
    void prepare (float samples) { size_t n = 64; while ((float) n < samples + 8) n *= 2; data.assign (n, f2 (0.0f)); mask = (int) n - 1; at = 0; }
    void reset() { std::fill (data.begin(), data.end(), f2 (0.0f)); }
    void write (f2 v) { at = (at + 1) & mask; data[(size_t) at] = v; }
    f2 whole (int d) const { return data[(size_t) ((at - d) & mask)]; }
    f2 read (float d) const { d = std::clamp (d, 0.0f, (float) mask - 4); const auto i = (int) d; const auto f = f2 (d - (float) i), a = whole (i); return a + f * (whole (i + 1) - a); }
    f2 read (f2 d) const { return { read (d.x).x, read (d.y).y }; }
    /** Interpolation à quatre points, pour les retards courts qui bougent. */
    float smooth (float d, int ch) const
    {
        d = std::clamp (d, 1.0f, (float) mask - 4); const auto i = (int) d; const auto f = d - (float) i;
        const auto a = whole (i - 1)[ch], b = whole (i)[ch], c = whole (i + 1)[ch], e = whole (i + 2)[ch];
        return b + 0.5f * f * (c - a + f * (2 * a - 5 * b + 4 * c - e + f * (3 * (b - c) + e - a)));
    }
    f2 smooth (f2 d) const { return { smooth (d.x, 0), smooth (d.y, 1) }; }
private:
    std::vector<f2> data; int mask = 0, at = 0;
};

class Module
{
public:
    virtual ~Module() = default;
    virtual void prepare (float rate) = 0;                         // hors du thread audio
    virtual void attend (const float*, int, float) {}              // idem : réglages en clair, pour ce qui se calcule d'avance
    virtual void reset() = 0;
    virtual void process (const FxFrame&, f2* x, int n) = 0;
    virtual int latency() const { return 0; }
    virtual bool adds() const { return false; }                    // écho ou réverbération : le son direct reste entier jusqu'à 50 %
};

inline float speed (const FxFrame& f, int rate, int sync) { return f.v[sync] > 0.5f ? f.bpm / (60 * divisions[divisionAt (f.raw[rate])].beats) : freeRate (f.raw[rate]); }

//==============================================================================
/** Huit lignes croisées par une matrice orthogonale, précédées de diffuseurs. Chaque mode a ses proportions et sa densité. */
class Reverb final : public Module
{
public:
    void prepare (float r) override
    {
        rate = r; pre.prepare (0.26f * rate);
        for (int i = 0; i < 4; ++i) spread[i].prepare (0.045f * rate);
        for (int i = 0; i < 4; ++i) lines[i].prepare (0.36f * rate);
        reset();
    }
    void reset() override { pre.reset(); for (auto& l : spread) l.reset(); for (auto& l : lines) l.reset(); for (auto& d : damp) d = f2 (0.0f); cut.reset(); settled = false; }
    bool adds() const override { return true; }
    void process (const FxFrame& f, f2* x, int n) override
    {
        enum { size, decay, dampen, lowCut, preDelay, width, motion, build };
        struct Shape { float base[8], from, to, diffuse, sway, top; };
        static constexpr Shape shapes[] {
            { { 0.0531f, 0.0613f, 0.0687f, 0.0761f, 0.0839f, 0.0931f, 0.1013f, 0.1109f }, 0.35f, 1.9f, 0.62f, 0.00045f, 18000 },
            { { 0.0223f, 0.0257f, 0.0311f, 0.0337f, 0.0389f, 0.0431f, 0.0467f, 0.0523f }, 0.5f, 1.8f, 0.72f, 0.0002f, 18000 },
            { { 0.0089f, 0.0113f, 0.0139f, 0.0157f, 0.0181f, 0.0211f, 0.0239f, 0.0271f }, 0.4f, 1.8f, 0.55f, 0.0001f, 18000 },
            { { 0.0797f, 0.0919f, 0.1031f, 0.1187f, 0.1301f, 0.1433f, 0.1583f, 0.1723f }, 0.5f, 1.9f, 0.78f, 0.0014f, 18000 },
            { { 0.0431f, 0.0503f, 0.0577f, 0.0643f, 0.0719f, 0.0797f, 0.0887f, 0.0997f }, 0.5f, 1.8f, 0.5f, 0.0024f, 6500 },    // Vintage : bande étroite, grain clairsemé, ondulation marquée
            { { 0.0967f, 0.1069f, 0.1181f, 0.1279f, 0.1373f, 0.1483f, 0.1597f, 0.1709f }, 1.1f, 2.0f, 0.8f, 0.0008f, 14000 } }; // Huge : un volume qui met du temps à se remplir
        const auto& s = shapes[std::clamp (f.mode, 0, 5)]; const auto scale = (s.from + (s.to - s.from) * f.v[size]) * rate;
        for (int i = 0; i < 8; ++i)
        {
            const auto goal = std::floor (s.base[i] * scale); length[i] = settled ? length[i] + (goal - length[i]) * 0.02f : goal; if (std::abs (goal - length[i]) < 0.01f) length[i] = goal;
            keep[i] = std::pow (10.0f, -3 * length[i] / (1.18f * f.v[decay] * rate));
        }
        settled = true; cut.tune (f.v[lowCut], rate);
        const auto soft = f2 (1 - std::exp (-tau * std::min (s.top * std::exp2 (-5 * f.v[dampen]), rate * 0.45f) / rate));
        const auto before = f.v[preDelay] * rate, sway = f.v[motion] * s.sway * rate, wide = f.v[width]; const auto g = f2 (s.diffuse * f.v[build]);
        // Les balancements : calculés aux bords du morceau, en ligne droite entre les deux.
        f2 now[4], step[4]; const auto turn = 0.31f * (float) n / rate;
        for (int i = 0; i < 4; ++i)
        {
            const auto pair = [&] (float p) { const auto w = (0.7f + 0.23f * (float) i); return f2 { length[2 * i] + sway * (1 + wave (p * w + 0.13f * (float) i)), length[2 * i + 1] + sway * (1 + wave (p * w + 0.5f + 0.19f * (float) i)) }; };
            now[i] = pair (phase); step[i] = (pair (phase + turn) - now[i]) * f2 (1 / (float) n);
        }
        phase += turn; if (phase > 10000) phase -= 10000;
        static constexpr float taps[4] { 0.0047f, 0.0083f, 0.0127f, 0.0191f }; int early[4]; for (int i = 0; i < 4; ++i) early[i] = (int) (taps[i] * rate * (0.6f + f.v[size]));
        const auto pull = f2 (0.35355339f), out = f2 (0.45f);
        for (int t = 0; t < n; ++t)
        {
            pre.write (cut.highPass (x[t])); auto v = pre.read (before);
            for (int i = 0; i < 4; ++i) { const auto old = spread[i].whole (early[i] + (i & 1 ? 0 : 7)); const auto in = v - g * old; spread[i].write (in); v = old + g * in; v = f2 { v.y, v.x }; }
            f2 a[4]; for (int i = 0; i < 4; ++i) { damp[i] += soft * (lines[i].read (now[i]) - damp[i]); a[i] = damp[i] * f2 { keep[2 * i], keep[2 * i + 1] }; now[i] += step[i]; }
            const auto sumL = damp[0].x - damp[1].x + damp[2].x - damp[3].x, sumR = damp[0].y - damp[1].y + damp[2].y - damp[3].y, across = damp[0].y + damp[1].x - damp[2].y - damp[3].x;
            // Matrice de Hadamard 8 x 8, par étages.
            const auto b0 = a[0] + a[1], b1 = a[0] - a[1], b2 = a[2] + a[3], b3 = a[2] - a[3], c0 = b0 + b2, c1 = b1 + b3, c2 = b0 - b2, c3 = b1 - b3;
            const auto cross = [&] (f2 c) { return pull * f2 { c.x + c.y, c.x - c.y }; };
            lines[0].write (cross (c0) + v); lines[1].write (cross (c1) - v); lines[2].write (cross (c2) + f2 { v.y, v.x }); lines[3].write (cross (c3) - f2 { v.y, v.x });
            const auto y = out * f2 { sumL + 0.4f * across, sumR - 0.4f * across }, m = toMid (y); x[t] = m + f2 (wide) * (y - m);
        }
    }
private:
    float rate = 48000, length[8] {}, keep[8] {}, phase = 0; Line pre, spread[4], lines[4]; f2 damp[4] {}; Pole cut; bool settled = false;
};

//==============================================================================
/** Réponses impulsionnelles calculées par formule : aucune n'est un enregistrement. */
inline void buildImpulse (int which, float length, float tilt, float rate, std::vector<float>& left, std::vector<float>& right)
{
    static constexpr float spans[] { 1.6f, 2.0f, 1.3f, 0.35f, 0.9f, 1.4f, 2.0f, 1.2f };
    const auto n = std::max (64, (int) (std::min (2.0f, spans[which] * length) * rate)); const auto span = (float) n / rate;
    for (int ch = 0; ch < 2; ++ch)
    {
        auto& h = ch == 0 ? left : right; h.assign ((size_t) n, 0.0f); Random r; r.s = 0x51ed270bu * (uint32_t) (which * 2 + ch + 1) | 1u;
        const auto noise = [&] { return 2 * r.unit() - 1; };
        // Partiels amortis : le timbre propre d'un objet frappé.
        const auto ring = [&] (int count, float lowest, float highest, float bend, float fall, float level)
        {
            for (int k = 0; k < count; ++k)
            {
                const auto place = ((float) k + r.unit()) / (float) count, hz = lowest * std::pow (highest / lowest, std::pow (place, bend)) * (1 + 0.004f * noise());
                if (hz > rate * 0.45f) continue;
                const auto life = fall * std::pow (lowest / hz, 0.35f) * (0.5f + r.unit()), a = level * (0.3f + r.unit()) / std::sqrt ((float) count);
                const auto shrink = std::exp (-6.9 / (life * rate)); std::complex<double> z = std::polar (1.0, tau * (double) r.unit()); const auto turn = std::polar ((double) shrink, (double) (tau * hz / rate));
                for (int i = 0; i < n; ++i) { h[(size_t) i] += a * (float) z.imag(); z *= turn; }
            }
        };
        // Souffle qui s'éteint, l'aigu plus vite que le grave.
        const auto cloud = [&] (float fall, float bright, float dark, float attack, float level)
        {
            auto s = 0.0f; for (int i = 0; i < n; ++i)
            { const auto t = (float) i / rate, hz = dark + (bright - dark) * std::exp (-3 * t / fall), c = 1 - std::exp (-tau * std::min (hz, rate * 0.45f) / rate); s += c * (noise() - s); h[(size_t) i] += level * s / std::sqrt (c) * std::exp (-6.9f * t / fall) * (attack > 0 ? 1 - std::exp (-t / attack) : 1.0f); }
        };
        const auto echoes = [&] (int count, float within, float fall) { for (int k = 0; k < count; ++k) { const auto t = within * ((float) k + r.unit()) / (float) count; if (const auto i = (int) (t * rate); i < n) h[(size_t) i] += (r.bits() & 1 ? 1.0f : -1.0f) * std::exp (-t / fall) * 1.6f; } };
        switch (which)
        {
            case 0: ring (90, 70, 6500, 0.8f, span * 0.9f, 1.3f); cloud (span * 0.5f, 7000, 900, 0, 0.12f); break;                          // Steel Tank
            case 1: echoes (26, 0.11f, 0.06f); cloud (span * 0.95f, 9000, 700, 0.03f, 0.5f); break;                                        // Stone Nave
            case 2:                                                                                                                         // Coil Spring : l'aigu arrive en retard, l'onde fait des allers-retours
                for (int trip = 0; trip < 9; ++trip)
                { const auto from = 0.031f * (float) (trip + 1) * (ch ? 1.05f : 1.0f), stretch = 0.028f * (float) (trip + 1); auto p = 0.0f; for (int i = 0; i < (int) (stretch * rate); ++i) { const auto u = (float) i / (stretch * rate), hz = 120 + 4300 * std::sqrt (u); p += hz / rate; if (const auto at = (int) (from * rate) + i; at < n) h[(size_t) at] += std::sin (tau * p) * std::pow (0.72f, (float) trip) * std::sin (0.5f * tau * u) * (trip % 2 ? -0.8f : 0.8f); } }
                cloud (span * 0.6f, 3000, 800, 0.02f, 0.05f); break;
            case 3: ring (34, 420, 9000, 1.1f, span * 0.6f, 1.5f); echoes (9, 0.012f, 0.008f); break;                                      // Tin Can
            case 4: for (int k = 1; k < 60; ++k) if (const auto i = (int) (0.0076f * (ch ? 1.013f : 1.0f) * (float) k * rate); i < n) h[(size_t) i] += (k % 2 ? 1.0f : -1.0f) * std::exp (-0.085f * (float) k); // Drain Pipe
                cloud (span * 0.7f, 2600, 500, 0.01f, 0.1f); break;
            case 5: ring (160, 240, 14000, 0.55f, span, 1.4f); cloud (span * 0.6f, 14000, 3000, 0.004f, 0.2f); break;                        // Brass Sheet
            case 6: cloud (span * 1.2f, 8000, 1200, 0.35f, 0.6f); break;                                                                  // Slow Bloom
            default: { cloud (span, 9000, 1200, 0, 0.5f); std::reverse (h.begin(), h.end()); const auto fade = std::min (n, (int) (0.004f * rate)); for (int i = 0; i < fade; ++i) h[(size_t) (n - 1 - i)] *= (float) i / (float) fade; break; } // Backwards
        }
        // Bascule grave / aigu, puis fin en fondu.
        if (std::abs (tilt) > 0.01f) { const auto c = 1 - std::exp (-tau * 1000 / rate); auto s = 0.0f; const auto low = dbToGain (-9 * tilt), high = dbToGain (9 * tilt); for (auto& v : h) { s += c * (v - s); v = low * s + high * (v - s); } }
        if (which != 7) for (int i = 0, fade = n / 5; i < fade; ++i) h[(size_t) (n - 1 - i)] *= (float) i / (float) fade;
    }
    auto energy = 0.0; for (int i = 0; i < n; ++i) energy += (double) left[(size_t) i] * left[(size_t) i] + (double) right[(size_t) i] * right[(size_t) i];
    const auto g = (float) (1 / std::sqrt (0.5 * energy + 1.0e-12)); for (auto* h : { &left, &right }) for (auto& v : *h) v *= g;
}

/** Convolution par blocs de 256 dans le domaine des fréquences ; le son traité sort un bloc plus tard, comme un très court pré-délai. */
class Convolver final : public Module
{
    // Le début de la réponse, 4096 échantillons, se calcule par petits blocs. La queue suit par blocs huit fois plus grands,
    // dont le calcul s'étale sur huit tours : le même son, pour cinq fois moins de multiplications et sans pointe de charge.
    static constexpr int block = 256, bins = block + 1, near = 16, turns = 8, big = turns * block, wide = big + 1;
    struct Response { std::vector<float> re[2], im[2], farRe[2], farIm[2]; int parts = 0, far = 0; int64_t key = -1; };
public:
    void prepare (float r) override
    {
        rate = r; pre.prepare (0.26f * rate); room = near; farRoom = std::max (1, ((int) (2.0f * rate) + big) / big);
        for (int c = 0; c < 2; ++c) { pastRe[c].assign ((size_t) (room * bins), 0); pastIm[c].assign ((size_t) (room * bins), 0); farRe[c].assign ((size_t) (farRoom * wide), 0); farIm[c].assign ((size_t) (farRoom * wide), 0); }
        for (auto& s : responses) s.key = -1; wanted = nullptr; current = nullptr; reset();
    }
    void attend (const float* v, int mode, float) override
    {
        const auto key = (int64_t) std::clamp (mode, 0, 7) * 1000000 + std::lround (v[0] * 50) * 1000 + std::lround (v[5] * 20) + 100;
        if (const auto* w = wanted.load(); w != nullptr && w->key == key) return;
        Response* spot = nullptr; for (auto& s : responses) if (&s != wanted.load() && &s != current.load()) spot = &s;
        std::vector<float> h[2]; buildImpulse (std::clamp (mode, 0, 7), std::round (v[0] * 50) / 50, std::round (v[5] * 20) / 20, rate, h[0], h[1]);
        const auto length = (int) h[0].size(); spot->key = key; spot->parts = std::min (near, (length + block - 1) / block); spot->far = std::clamp ((length - near * block + big - 1) / big, 0, farRoom);
        const auto cut = [&] (const Fft& f, int size, int from, int count, std::vector<float>* toRe, std::vector<float>* toIm)
        {
            std::vector<float> re ((size_t) (2 * size)), im ((size_t) (2 * size)); const auto g = 1.0f / (float) (2 * size); const auto n = size + 1;
            for (int c = 0; c < 2; ++c)
            {
                toRe[c].resize ((size_t) (count * n)); toIm[c].resize ((size_t) (count * n));
                for (int p = 0; p < count; ++p)
                {
                    for (int i = 0; i < 2 * size; ++i) { const auto k = (size_t) (from + p * size + i); re[(size_t) i] = i < size && k < h[c].size() ? h[c][k] * g : 0; im[(size_t) i] = 0; }
                    f.run (re.data(), im.data(), -1); std::copy (re.begin(), re.begin() + n, toRe[c].begin() + p * n); std::copy (im.begin(), im.begin() + n, toIm[c].begin() + p * n);
                }
            }
        };
        cut (fft, block, 0, spot->parts, spot->re, spot->im); cut (large, big, near * block, spot->far, spot->farRe, spot->farIm);
        wanted.store (spot, std::memory_order_release);
    }
    void reset() override
    {
        pre.reset(); low.reset(); high.reset(); at = head = farHead = tick = 0; gain = 1; tail = 0; task = {}; ready = {}; clean = true;
        for (int c = 0; c < 2; ++c) for (auto* v : { &pastRe[c], &pastIm[c], &farRe[c], &farIm[c] }) std::fill (v->begin(), v->end(), 0.0f);
        std::memset (in, 0, sizeof in); std::memset (out, 0, sizeof out); std::memset (farIn, 0, sizeof farIn); std::memset (farOut, 0, sizeof farOut);
    }
    bool adds() const override { return true; }
    void process (const FxFrame& f, f2* x, int n) override
    {
        low.tune (f.v[2], rate); high.tune (f.v[3], rate);
        for (int i = 0; i < n; ++i)
        {
            pre.write (x[i]); const auto v = pre.read (f.v[1] * rate); in[0][block + at] = v.x; in[1][block + at] = v.y;
            const auto y = high.lowPass (low.highPass (f2 { out[0][at], out[1][at] })), m = toMid (y); x[i] = m + f2 (f.v[4]) * (y - m);
            if (++at == block) { at = 0; turn(); }
        }
    }
private:
    /** Deux signaux réels passés ensemble dans une transformée : on les sépare, puis on les réunit. */
    static void apart (const float* re, const float* im, int size, float* lr, float* li, float* rr, float* ri)
    { for (int k = 0; k <= size; ++k) { const auto m = (2 * size - k) & (2 * size - 1); lr[k] = 0.5f * (re[k] + re[m]); li[k] = 0.5f * (im[k] - im[m]); rr[k] = 0.5f * (im[k] + im[m]); ri[k] = 0.5f * (re[m] - re[k]); } }
    static void together (float* re, float* im, int size, const float* lr, const float* li, const float* rr, const float* ri)
    { for (int k = 0; k <= size; ++k) { const auto m = (2 * size - k) & (2 * size - 1); re[k] = lr[k] - ri[k]; im[k] = li[k] + rr[k]; if (m != k) { re[m] = lr[k] + ri[k]; im[m] = rr[k] - li[k]; } } }
    static void pile (const float* __restrict ar, const float* __restrict ai, const float* __restrict br, const float* __restrict bi, float* __restrict yr, float* __restrict yi, int n)
    { for (int k = 0; k < n; ++k) { yr[k] += ar[k] * br[k] - ai[k] * bi[k]; yi[k] += ar[k] * bi[k] + ai[k] * br[k]; } }

    void turn()
    {
        auto* next = wanted.load (std::memory_order_acquire); auto* now = current.load();
        const auto from = gain; if (now != next && (gain <= 0 || now == nullptr)) { current = now = next; gain = 1; ++served; tail = 0; } else gain = now == next ? 1.0f : 0.0f; // l'ancienne réponse s'efface avant la nouvelle
        float re[2 * block], im[2 * block]; std::memcpy (re, in[0], sizeof re); std::memcpy (im, in[1], sizeof im);
        for (int c = 0; c < 2; ++c) std::memcpy (farIn[c] + big + tick * block, in[c] + block, sizeof (float) * block);
        for (auto& c : in) std::memcpy (c, c + block, sizeof (float) * block);
        fft.run (re, im, -1); head = head == 0 ? room - 1 : head - 1; const auto here = (size_t) (head * bins);
        apart (re, im, block, &pastRe[0][here], &pastIm[0][here], &pastRe[1][here], &pastIm[1][here]);
        if (++tick < turns) work (now);
        if (now != nullptr) play (*now, from); else std::memset (out, 0, sizeof out);
        if (tick == turns) { tick = 0; std::memcpy (farOut[0], farOut[1], sizeof farOut[0]); ready = task; begin (now); }
    }
    /** « tick » va ici de 1 à 8 : la sortie a un petit bloc de retard, la queue le suit. */
    void play (const Response& now, float from)
    {
        float re[2 * block], im[2 * block];
        float sr[2][bins] {}, si[2][bins] {};
        for (int c = 0; c < 2; ++c) for (int p = 0; p < now.parts; ++p) { const auto slot = (size_t) ((head + p) % room * bins), part = (size_t) (p * bins); pile (&pastRe[c][slot], &pastIm[c][slot], &now.re[c][part], &now.im[c][part], sr[c], si[c], bins); }
        together (re, im, block, sr[0], si[0], sr[1], si[1]); fft.run (re, im, 1);
        // La queue calculée pour une réponse déjà remplacée ne s'entend pas : la nouvelle entre dès qu'elle est prête.
        auto tailFrom = tail; tail = ready.done && ready.serial == served ? 1.0f : 0.0f; if (ready.clean) tailFrom = tail; /* rien n'avait encore sonné : elle commence d'elle-même */ const auto* far0 = farOut[0][0] + (tick - 1) * block; const auto* far1 = farOut[0][1] + (tick - 1) * block;
        const auto step = (gain - from) / block, rise = (tail - tailFrom) / block;
        for (int i = 0; i < block; ++i) { const auto g = from + step * (float) i, t = tailFrom + rise * (float) i; out[0][i] = g * (re[block + i] + t * far0[i]); out[1][i] = g * (im[block + i] + t * far1[i]); }
    }
    /** Un grand bloc d'entrée est complet : sa transformée, puis la somme par tranches, puis le retour au dernier tour. */
    void begin (const Response* now)
    {
        std::memcpy (farRe2, farIn[0], sizeof farRe2); std::memcpy (farIm2, farIn[1], sizeof farIm2); for (int i = 0; i < big && clean; ++i) clean = farIn[0][i] == 0 && farIn[1][i] == 0;
        for (auto& c : farIn) std::memcpy (c, c + big, sizeof (float) * big);
        large.run (farRe2, farIm2, -1); farHead = farHead == 0 ? farRoom - 1 : farHead - 1; const auto here = (size_t) (farHead * wide);
        apart (farRe2, farIm2, big, &farRe[0][here], &farIm[0][here], &farRe[1][here], &farIm[1][here]);
        std::memset (sum, 0, sizeof sum); task = { served, 0, now == nullptr || now->far == 0, clean }; if (task.done) std::memset (farOut[1], 0, sizeof farOut[1]);
    }
    void work (const Response* now)
    {
        if (task.done || now == nullptr || task.serial != served) return;
        if (tick < turns - 1)
        {
            const auto to = now->far * tick / (turns - 2);
            for (; task.part < to; ++task.part) for (int c = 0; c < 2; ++c) { const auto slot = (size_t) ((farHead + task.part) % farRoom * wide), part = (size_t) (task.part * wide); pile (&farRe[c][slot], &farIm[c][slot], &now->farRe[c][part], &now->farIm[c][part], sum[c][0], sum[c][1], wide); }
            return;
        }
        together (farRe2, farIm2, big, sum[0][0], sum[0][1], sum[1][0], sum[1][1]); large.run (farRe2, farIm2, 1);
        std::memcpy (farOut[1][0], farRe2 + big, sizeof farOut[1][0]); std::memcpy (farOut[1][1], farIm2 + big, sizeof farOut[1][1]); task.done = true;
    }
    struct Task { uint32_t serial = 0; int part = 0; bool done = false, clean = false; }; bool clean = true;
    Fft fft { 2 * block }, large { 2 * big }; float rate = 48000, in[2][2 * block] {}, out[2][block] {}, gain = 1, tail = 0; int at = 0, head = 0, room = near, tick = 0, farHead = 0, farRoom = 1; uint32_t served = 0; Task task, ready;
    float farIn[2][2 * big] {}, farRe2[2 * big] {}, farIm2[2 * big] {}, sum[2][2][wide] {}, farOut[2][2][big] {};
    std::vector<float> pastRe[2], pastIm[2], farRe[2], farIm[2]; Response responses[3]; std::atomic<Response*> wanted { nullptr }, current { nullptr }; Line pre; Pole low, high;
};

//==============================================================================
class Delay final : public Module
{
public:
    void prepare (float r) override { rate = r; line.prepare (2.1f * rate); reset(); }
    void reset() override { line.reset(); low.reset(); high.reset(); time = f2 (-1.0f); }
    bool adds() const override { return true; }
    void process (const FxFrame& f, f2* x, int n) override
    {
        enum { left, right, sync, feedback, lowCut, highCut, wobble, width };
        const auto length = [&] (int k) { return std::min (2.0f, f.v[sync] > 0.5f ? 60 / f.bpm * divisions[divisionAt (f.raw[k])].beats : freeTime (f.raw[k])) * rate; };
        const auto pong = f.mode == 1, tape = f.mode == 2, tap = f.mode == 3; const f2 goal { length (left), length (pong ? left : right) }; if (time.x < 0) time = goal;
        low.tune (f.v[lowCut], rate); high.tune (f.v[highCut], rate); const auto glide = f2 (1 - std::exp (-1 / (0.06f * rate))), back = f2 (f.v[feedback]); const auto wide = f2 (f.v[width]);
        const auto sway = [&] (float p) { const auto d = f.v[wobble] * 0.0022f * rate; return f2 { d * (1 + 0.7f * wave (p) + 0.3f * wave (p * 6.7f)), d * (1 + 0.7f * wave (p + 0.17f) + 0.3f * wave (p * 6.7f + 0.4f)) }; };
        const auto turn = 0.6f * (float) n / rate; auto s = sway (phase); const auto ds = (sway (phase + turn) - s) * f2 (1 / (float) n); phase += turn; if (phase > 1000) phase -= 1000;
        for (int i = 0; i < n; ++i)
        {
            time += glide * (goal - time); s += ds; const auto when = time + s - f2 (1.0f); auto y = line.read (tap ? f2 (when.y) : when); const auto wet = tap ? y + line.read (f2 (when.x)) : y; // Tap : un premier écho seul à Left, puis la répétition à Right
            y = high.lowPass (low.highPass (y)); y = tape ? soften (f2 (1.4f) * y) * f2 (0.75f) : soften (y * f2 (0.5f)) * f2 (2.0f); // borné : la réaction peut dépasser 100 % sans exploser
            line.write (pong ? f2 { x[i].x + x[i].y, 0 } * f2 (0.7f) + back * f2 { y.y, 0 } + f2 { 0, y.x } : x[i] + back * y);
            const auto m = toMid (wet); x[i] = m + wide * (wet - m);
        }
    }
private:
    float rate = 48000, phase = 0; Line line; Pole low, high; f2 time = f2 (-1.0f);
};

//==============================================================================
class Distortion final : public Module
{
public:
    void prepare (float r) override { rate = r; shared::Kernel::get(); reset(); }
    void reset() override { for (auto& u : up) u.reset(); for (auto& d : down) d.reset(); keep.reset(); top.reset(); weight.reset(); ahead.reset(); behind.reset(); mean = f2 (0.0f); held = f2 (0.0f); clock = 0; std::memset (late, 0, sizeof late); std::memset (wait, 0, sizeof wait); at = spot = 0; push = -1; }
    int latency() const override { return shared::taps; }
    void process (const FxFrame& f, f2* x, int n) override
    {
        const auto goal = dbToGain (f.v[0]), bias = f.v[1], grain = f.v[4]; if (push < 0) push = goal; const auto step = (goal - push) / (float) n; const auto makeUp = std::pow (goal, -0.45f);
        const auto split = f.v[2] > 21; if (split) keep.tune (f.v[2], rate); const auto cut = f.v[3] < 19500; if (cut) top.tune (f.v[3], rate);
        const auto pre = f.v[5], post = f.v[6]; const auto before = std::abs (pre) > 0.02f, after = std::abs (post) > 0.02f; if (before) ahead.tune (sweepOf (pre), rate); if (after) behind.tune (sweepOf (post), rate); if (f.mode == overdrive) weight.tune (320, rate);
        for (int i = 0; i < n; ++i)
        {
            push += step; auto v = x[i]; f2 clean = f2 (0.0f), body = v; if (split) keep.run (v, clean, body);
            std::swap (late[at], clean); at = (at + 1) % shared::taps;
            if (before) body = pre < 0 ? ahead.lowPass (body) : ahead.highPass (body);
            body *= f2 (push); if (f.mode == overdrive) body -= f2 (0.75f) * weight.lowPass (body); // le grave entre moins fort : la saturation se concentre dans le médium
            if (smooth (f.mode)) for (int c = 0; c < 2; ++c) { auto four = up[c].process (body[c]); for (auto& s : four) s = shape (f.mode, s, bias); body[c] = down[c].process (four); }
            else
            {
                if (f.mode == 7) { const auto levels = std::exp2 (9 - 7.5f * grain); for (int c = 0; c < 2; ++c) body[c] = std::round ((std::clamp (body[c], -1.0f, 1.0f) + 0.4f * bias) * levels) / levels; }
                else { clock += 0.6f * std::exp2 (-6 * grain) * (48000 / rate); if (clock >= 1) { clock -= std::floor (clock); held = body; } body = soften (held + f2 (bias)); }
                // Même retard que les modes suréchantillonnés, pour que le son direct reste en phase.
                std::swap (wait[spot], body); spot = (spot + 1) % shared::taps;
            }
            mean += f2 (0.0008f) * (body - mean); body = f2 (makeUp) * (body - mean); if (cut) body = top.lowPass (body); if (after) body = post < 0 ? behind.lowPass (body) : behind.highPass (body); // la composante continue du biais s'en va
            x[i] = body + clean;
        }
        push = goal;
    }
    static constexpr int overdrive = 9;
    /** Vrai pour une courbe suréchantillonnée ; faux pour la réduction de bits ou de cadence, dont le repliement fait le son. */
    static bool smooth (int mode) { return mode != 7 && mode != 8; }
    static float soft (float v) { v = std::clamp (v, -3.0f, 3.0f); return v * (27 + v * v) / (27 + 9 * v * v); }
    static float shape (int mode, float v, float bias)
    {
        v += bias;
        switch (mode)
        {
            case 0: return v > 0 ? 1 - std::exp (-v) : -0.8f * (1 - std::exp (1.25f * v * (1 - 0.15f * v)));     // Valve : les deux moitiés s'écrasent autrement
            case 1: return soft (v);
            case 2: return std::clamp (v, -1.0f, 1.0f);
            case 3: { const auto t = 0.25f * v + 0.25f; return 1 - 4 * std::abs (t - std::floor (t) - 0.5f); }
            case 4: return std::sin (1.5707963f * std::clamp (v, -64.0f, 64.0f));
            case 5: return soft (std::abs (v)) * 1.6f - 0.5f;
            case 9: { const auto a = soft (1.4f * v); return a + 0.18f * a * a; }                                // Overdrive : saturation douce, un peu plus ronde d'un côté
            case 10: return 0.45f * std::asinh (3 * v);                                                          // Diode : ne plafonne jamais tout à fait
            case 11: return 1.5f * soft (std::max (0.0f, v)) - 0.4f;                                             // Une seule moitié de l'onde passe
            case 12: return soft (1.3f * std::copysign (std::max (0.0f, std::abs (v) - 0.12f), v));              // Un trou au passage par zéro
            case 13: { const auto a = soft (v); return 0.35f * a + 0.75f * a * (4 * a * a - 3); }                 // Troisième harmonique, par le polynôme de Tchebychev
            case 14: return v - 2 * std::floor (0.5f * v + 0.5f);                                                // Débordement numérique : ce qui dépasse revient par l'autre côté
            default: { const auto a = std::abs (v); return (v > 0 ? 1.0f : -0.65f) * a * a / (0.12f + a * a); }   // Scorch : zone morte au centre, puis tout ou rien
        }
    }
private:
    float rate = 48000, clock = 0, push = -1; shared::Upsampler up[2]; shared::Downsampler down[2]; Cross keep; Pole top, weight; Cell ahead, behind; f2 mean, held, late[shared::taps] {}, wait[shared::taps] {}; int at = 0, spot = 0;
};

//==============================================================================
/** Compresseur, avec une remontée des passages faibles (« Lift »), en une ou trois bandes. */
class Compressor final : public Module
{
public:
    void prepare (float r) override { rate = r; reset(); }
    void reset() override { first.reset(); second.reset(); align.reset(); for (auto& b : bands) b = {}; }
    void process (const FxFrame& f, f2* x, int n) override
    {
        enum { threshold, ratio, attack, release, gain, lift, lowGain, highGain };
        const auto slope = 1 - 1 / f.v[ratio]; const auto group = 4; const auto up = 1 - std::exp (-group / (f.v[release] * rate)), down = 1 - std::exp (-group / (f.v[attack] * rate));
        const auto squash = [&] (Band& b, f2* v, float extra)
        {
            for (int i = 0; i < n; i += group)
            {
                const auto end = std::min (n, i + group); auto top = 1.0e-6f; for (int k = i; k < end; ++k) top = std::max ({ top, std::abs (v[k].x), std::abs (v[k].y) });
                b.hold = std::max (top, b.hold * b.fall); const auto level = 8.6858896f * std::log (b.hold), over = level - f.v[threshold];
                auto goal = over <= -3 ? 0.0f : over < 3 ? -slope * (over + 3) * (over + 3) / 12 : -slope * over; // coude de 6 dB
                if (over < 0 && f.v[lift] > 0) goal += std::min (24.0f, -over * slope) * f.v[lift] * std::clamp ((level + 80) / 20, 0.0f, 1.0f); // le quasi-silence ne remonte pas
                b.db += (goal < b.db ? down : up) * (goal - b.db);
                const auto next = dbToGain (b.db + f.v[gain] + extra), step = (next - b.now) / (float) (end - i); for (int k = i; k < end; ++k) { b.now += step; v[k] *= f2 (b.now); }
                b.now = next;
            }
        };
        const auto fall = std::exp (-4 / (0.02f * rate)); for (auto& b : bands) b.fall = fall;
        if (f.mode == 0) { squash (bands[0], x, 0); return; }
        first.tune (130, rate); second.tune (2400, rate); align.tune (2400, rate);
        f2 a[chunk], b[chunk], c[chunk]; for (int i = 0; i < n; ++i) { f2 rest; first.run (x[i], a[i], rest); second.run (rest, b[i], c[i]); a[i] = align.allPass (a[i]); }
        squash (bands[0], a, f.v[lowGain]); squash (bands[1], b, 0); squash (bands[2], c, f.v[highGain]);
        for (int i = 0; i < n; ++i) x[i] = a[i] + b[i] + c[i];
    }
private:
    struct Band { float hold = 0, db = 0, now = 1, fall = 0; }; float rate = 48000; Cross first, second; Cell align; Band bands[3];
};

//==============================================================================
class Chorus final : public Module
{
public:
    void prepare (float r) override { rate = r; line.prepare (0.09f * rate); reset(); }
    void reset() override { line.reset(); low.reset(); last = f2 (0.0f); fresh = true; }
    void process (const FxFrame& f, f2* x, int n) override
    {
        enum { rateKnob, sync, depth, delay, feedback, lowCut, width };
        const auto taps = f.mode == 0 ? 2 : f.mode == 1 ? 4 : 6; low.tune (f.v[lowCut], rate); phase += speed (f, rateKnob, sync) * (float) n / rate; phase -= std::floor (phase);
        const auto base = f.v[delay] * rate, swing = std::min (f.v[depth] * 0.006f * rate, base * 0.9f); float now[6], step[6], pan[6];
        for (int k = 0; k < taps; ++k)
        { const auto goal = base * (1 + 0.21f * (float) k) + swing * wave (phase + (float) k / (float) taps); now[k] = fresh || k >= shown ? goal : tapAt[k]; step[k] = (goal - now[k]) / (float) n; tapAt[k] = goal; pan[k] = (k % 2 ? 0.5f : -0.5f) * f.v[width]; }
        fresh = false; shown = taps; const auto g = f2 (1.1f / std::sqrt ((float) taps)), back = f2 (f.v[feedback]);
        for (int i = 0; i < n; ++i)
        {
            line.write (low.highPass (x[i]) + soften (back * last)); auto sum = f2 (0.0f);
            for (int k = 0; k < taps; ++k) { now[k] += step[k]; sum += f2 { 0.5f - pan[k], 0.5f + pan[k] } * f2 { line.smooth (now[k], 0), line.smooth (now[k], 1) } * f2 (1.41421356f); }
            last = g * sum; x[i] = last;
        }
    }
private:
    float rate = 48000, phase = 0, tapAt[6] {}; int shown = 0; bool fresh = true; Line line; Pole low; f2 last = f2 (0.0f);
};

class Flanger final : public Module
{
public:
    void prepare (float r) override { rate = r; line.prepare (0.03f * rate); reset(); }
    void reset() override { line.reset(); last = f2 (0.0f); now = f2 (-1.0f); }
    void process (const FxFrame& f, f2* x, int n) override
    {
        enum { rateKnob, sync, depth, delay, feedback, width };
        phase += speed (f, rateKnob, sync) * (float) n / rate; phase -= std::floor (phase); const auto base = f.v[delay] * rate, d = f.v[depth];
        // En logarithme : le balayage passe autant de temps dans chaque octave. À travers zéro, le son direct attend au milieu.
        const auto place = [&] (float p) { return 1 + base * std::exp2 (2.2f * d * wave (p)); }; const f2 goal { place (phase), place (phase + 0.5f * f.v[width]) }; if (now.x < 0) now = goal;
        const auto step = (goal - now) * f2 (1 / (float) n), back = f2 (f.v[feedback]);
        for (int i = 0; i < n; ++i) { now += step; line.write (x[i] + soften (back * last)); last = line.smooth (now); x[i] = f.mode == 1 ? f2 (0.7f) * (line.smooth (f2 (1 + base)) - last) : last; }
        now = goal;
    }
private:
    float rate = 48000, phase = 0; Line line; f2 last = f2 (0.0f), now = f2 (-1.0f);
};

class Phaser final : public Module
{
public:
    void prepare (float r) override { rate = r; reset(); }
    void reset() override { for (auto& s : z) s = f2 (0.0f); last = f2 (0.0f); now = f2 (-1.0f); }
    void process (const FxFrame& f, f2* x, int n) override
    {
        enum { rateKnob, sync, depth, centre, feedback, width };
        const auto stages = f.mode == 0 ? 4 : f.mode == 1 ? 8 : 12; phase += speed (f, rateKnob, sync) * (float) n / rate; phase -= std::floor (phase);
        const auto place = [&] (float p) { const auto g = std::tan (3.14159265f * std::clamp (f.v[centre] * std::exp2 (2.5f * f.v[depth] * wave (p)), 20.0f, rate * 0.45f) / rate); return g / (1 + g); };
        const f2 goal { place (phase), place (phase + 0.5f * f.v[width]) }; if (now.x < 0) now = goal; const auto step = (goal - now) * f2 (1 / (float) n), back = f2 (f.v[feedback]);
        for (int i = 0; i < n; ++i)
        { now += step; auto v = x[i] + soften (back * last); for (int k = 0; k < stages; ++k) { const auto d = now * (v - z[k]), low = d + z[k]; z[k] = low + d; v = f2 (2.0f) * low - v; } last = v; x[i] = v; }
        now = goal;
    }
private:
    float rate = 48000, phase = 0; f2 z[12] {}, last = f2 (0.0f), now = f2 (-1.0f);
};

//==============================================================================
class Equaliser final : public Module
{
public:
    void prepare (float r) override { rate = r; reset(); }
    void reset() override { for (auto& c : cells) c.reset(); fresh = true; }
    void process (const FxFrame& f, f2* x, int n) override
    {
        if (f.fresh || fresh)
        {
            fresh = false; const auto cutLow = f.mode == 1 || f.mode == 3, cutHigh = f.mode >= 2; const auto amp = [] (float db) { return std::exp (db * 0.0575646f); };
            const auto a = amp (f.v[1]), b = amp (f.v[3]), c = amp (f.v[6]);
            if (cutLow) { cells[0].tune (f.v[0], rate); mix[0] = { 1, -cells[0].k, -1 }; } else { cells[0].tune (f.v[0], rate, 1.41421356f, 1 / std::sqrt (a)); mix[0] = { 1, cells[0].k * (a - 1), a * a - 1 }; }
            cells[1].tune (f.v[2], rate, 1 / (f.v[4] * b)); mix[1] = { 1, cells[1].k * (b * b - 1), 0 };
            if (cutHigh) { cells[2].tune (f.v[5], rate); mix[2] = { 0, 0, 1 }; } else { cells[2].tune (f.v[5], rate, 1.41421356f, std::sqrt (c)); mix[2] = { c * c, cells[2].k * (1 - c) * c, 1 - c * c }; }
        }
        for (int k = 0; k < 3; ++k) { auto& c = cells[k]; const auto a = f2 (mix[k].in), b = f2 (mix[k].band), l = f2 (mix[k].low); for (int i = 0; i < n; ++i) { c.run (x[i]); x[i] = a * x[i] + b * c.band + l * c.low; } }
    }
private:
    struct Blend { float in = 1, band = 0, low = 0; }; float rate = 48000; Cell cells[3]; Blend mix[3]; bool fresh = true;
};

class FilterModule final : public Module
{
public:
    void prepare (float r) override { inner.prepare (r); }
    void reset() override { inner.reset(); }
    void process (const FxFrame& f, f2* x, int n) override
    {
        float p[filter::count] {}; p[filter::type] = (float) std::clamp (f.mode, 0, (int) filterNames.size() - 1); p[filter::res] = f.v[1]; p[filter::drive] = f.v[2]; p[filter::shape] = f.v[3]; p[filter::split] = f.v[4]; p[filter::mix] = p[filter::level] = 1;
        float l[chunk], r[chunk]; for (int i = 0; i < n; ++i) { l[i] = x[i].x; r[i] = x[i].y; } inner.process (p, f.v[0], n, l, r); for (int i = 0; i < n; ++i) x[i] = { l[i], r[i] };
    }
private:
    VoiceFilter inner;
};

/** Décale toutes les fréquences du même nombre de hertz, par une paire de passe-tout en quadrature. */
class Shifter final : public Module
{
public:
    void prepare (float r) override { rate = r; line.prepare (0.52f * rate); reset(); }
    void reset() override { line.reset(); std::memset (a, 0, sizeof a); std::memset (b, 0, sizeof b); before = last = f2 (0.0f); time = -1; }
    void process (const FxFrame& f, f2* x, int n) override
    {
        const auto hz = f.v[0] + f.v[1], goal = f.v[3] * rate; if (time < 0) time = goal; const auto turn = std::polar (1.0, (double) (tau * hz / rate)); const auto back = f2 (f.v[2]), side = f2 { 1, f.mode == 1 ? -1.0f : 1.0f };
        for (int i = 0; i < n; ++i)
        {
            time += 0.0005f * (goal - time); auto in = x[i]; if (f.v[2] > 0) in += soften (back * line.read (time));
            const auto re = before, im = chain (b, odd, in); before = chain (a, even, in); spin *= turn;
            const auto c = f2 ((float) spin.real()), s = f2 ((float) spin.imag()); last = f.mode == 2 ? f2 (1.41421356f) * c * re : c * re + side * s * im; line.write (last); x[i] = last;
        }
        spin /= std::abs (spin);
    }
private:
    struct Stage { f2 x1, x2, y1, y2; };
    static constexpr float even[4] { 0.6923878f, 0.9360654322959f, 0.9882295226860f, 0.9987488452737f }, odd[4] { 0.4021921162426f, 0.8561710882420f, 0.9722909545651f, 0.9952884791278f };
    static f2 chain (Stage* s, const float* c, f2 v) { for (int k = 0; k < 4; ++k) { auto& q = s[k]; const auto y = f2 (c[k] * c[k]) * (v + q.y2) - q.x2; q.x2 = q.x1; q.x1 = v; q.y2 = q.y1; q.y1 = y; v = y; } return v; }
    float rate = 48000, time = -1; Line line; Stage a[4] {}, b[4] {}; f2 before = f2 (0.0f), last = f2 (0.0f); std::complex<double> spin { 1, 0 };
};

/** Copies légèrement désaccordées, réparties à gauche et à droite. Chacune relit le son un peu trop vite ou trop lentement, deux têtes se relayant. */
class Widener final : public Module
{
public:
    void prepare (float r) override { rate = r; line.prepare (0.12f * rate); reset(); }
    void reset() override { line.reset(); mono.reset(); for (int k = 0; k < 8; ++k) head[k] = (float) ((k * 5) % 8) / 8.0f; }
    void process (const FxFrame& f, f2* x, int n) override
    {
        const auto voices = std::clamp ((int) f.v[0], 1, 8); const auto window = 0.045f * rate, base = f.v[2] * rate + 2, wide = f.v[3]; mono.tune (f.v[4], rate); float step[8], pan[8], late[8];
        for (int k = 0; k < voices; ++k)
        { const auto place = voices == 1 ? 1.0f : 2 * (float) k / (float) (voices - 1) - 1; step[k] = (1 - std::exp2 (place * f.v[1] / 1200)) / window; pan[k] = 0.5f * wide * (k % 2 ? 1.0f : -1.0f) * (0.55f + 0.45f * std::abs (place)); late[k] = base * (1 + 0.17f * (float) k); }
        const auto g = 1.41421356f / std::sqrt ((float) voices);
        for (int i = 0; i < n; ++i)
        {
            line.write (mono.highPass (x[i])); auto sum = f2 (0.0f);
            for (int k = 0; k < voices; ++k)
            {
                auto& h = head[k]; h += step[k]; h -= std::floor (h); const auto other = h < 0.5f ? h + 0.5f : h - 0.5f, up = 1 - std::abs (2 * h - 1), fade = up * up * (3 - 2 * up);
                const auto v = f2 (fade) * line.read (late[k] + h * window) + f2 (1 - fade) * line.read (late[k] + other * window); sum += v * f2 { 0.5f - pan[k], 0.5f + pan[k] };
            }
            x[i] = f2 (g) * sum;
        }
    }
private:
    float rate = 48000, head[8] {}; Line line; Pole mono;
};

class Utility final : public Module
{
public:
    void prepare (float r) override { rate = r; reset(); }
    void reset() override { low.reset(); high.reset(); mono.reset(); wide = -1; }
    void process (const FxFrame& f, f2* x, int n) override
    {
        const auto left = f2 { f.mode == 1 ? -1.0f : 1.0f, f.mode == 2 ? -1.0f : 1.0f }; const auto pan = f.v[0]; const f2 goal { pan > 0 ? 1 - pan : 1.0f, pan < 0 ? 1 + pan : 1.0f };
        if (wide < 0) { wide = f.v[1]; side = goal; } const auto dw = (f.v[1] - wide) / (float) n; const auto dp = (goal - side) * f2 (1 / (float) n);
        const auto lows = f.v[3] > 21, highs = f.v[4] < 19500, one = f.v[2] > 21; if (lows) low.tune (f.v[3], rate); if (highs) high.tune (f.v[4], rate); if (one) mono.tune (f.v[2], rate);
        for (int i = 0; i < n; ++i)
        {
            auto v = left * x[i]; if (f.mode == 3) v = f2 { v.y, v.x }; if (lows) v = low.highPass (v); if (highs) v = high.lowPass (v);
            const auto m = toMid (v); auto s = v - m; if (one) s = mono.highPass (s); wide += dw; side += dp; x[i] = side * (m + f2 (wide) * s);
        }
        wide = f.v[1]; side = goal;
    }
private:
    float rate = 48000, wide = -1; f2 side = f2 (1.0f); Cell low, high; Cell mono;
};

/** Les trois séparateurs. La somme des bandes redonne le son d'origine, à une rotation de phase près. */
class Splitter final
{
public:
    void reset() { one.reset(); two.reset(); align.reset(); }
    int run (Fx kind, const FxFrame& f, const f2* x, f2 (&lane)[3][chunk], int n)
    {
        const auto gain = [&] (int k) { return f2 (f.v[k] <= -23.9f ? 0.0f : dbToGain (f.v[k])); };
        if (kind == Fx::splitSides) { const auto a = gain (0), b = gain (1); for (int i = 0; i < n; ++i) { const auto m = toMid (x[i]); lane[0][i] = a * m; lane[1][i] = b * (x[i] - m); } return 2; }
        one.tune (f.v[0], f.rate);
        if (kind == Fx::splitTwo) { const auto a = gain (1), b = gain (2); for (int i = 0; i < n; ++i) { one.run (x[i], lane[0][i], lane[1][i]); lane[0][i] *= a; lane[1][i] *= b; } return 2; }
        two.tune (f.v[1], f.rate); align.tune (f.v[1], f.rate); const auto a = gain (2), b = gain (3), c = gain (4);
        for (int i = 0; i < n; ++i) { f2 rest; one.run (x[i], lane[0][i], rest); two.run (rest, lane[1][i], lane[2][i]); lane[0][i] = a * align.allPass (lane[0][i]); lane[1][i] *= b; lane[2][i] *= c; }
        return 3;
    }
private:
    Cross one, two; Cell align;
};

inline std::unique_ptr<Module> makeModule (Fx f)
{
    switch (f)
    {
        case Fx::reverb: return std::make_unique<Reverb>();
        case Fx::convolver: return std::make_unique<Convolver>();
        case Fx::delay: return std::make_unique<Delay>();
        case Fx::distortion: return std::make_unique<Distortion>();
        case Fx::compressor: return std::make_unique<Compressor>();
        case Fx::chorus: return std::make_unique<Chorus>();
        case Fx::flanger: return std::make_unique<Flanger>();
        case Fx::phaser: return std::make_unique<Phaser>();
        case Fx::eq: return std::make_unique<Equaliser>();
        case Fx::filter: return std::make_unique<FilterModule>();
        case Fx::shifter: return std::make_unique<Shifter>();
        case Fx::widener: return std::make_unique<Widener>();
        case Fx::utility: return std::make_unique<Utility>();
        default: return {};
    }
}

//==============================================================================
/** Une place d'un rack : l'effet choisi, son dosage, et ce qu'il faut pour l'allumer sans clic. */
class Unit
{
public:
    void prepare (float r) { rate = r; for (auto& m : own) if (m != nullptr) m->prepare (r); reset(); }
    void reset() { active = Fx::none; }
    /** Hors du thread audio : crée l'effet voulu s'il manque. « p » : le bloc fx:: de cette place, en clair. */
    void build (const float* p)
    {
        const auto kind = (Fx) (int) p[fx::type]; if (kind == Fx::none || isSplit (kind)) return;
        auto& m = own[(size_t) kind]; const auto missing = m == nullptr; if (missing) { m = makeModule (kind); m->prepare (rate); }
        float v[knobCount]; read (kind, p + fx::knob, v); m->attend (v, (int) p[fx::mode], rate);
        if (missing) ready[(size_t) kind].store (m.get(), std::memory_order_release);
    }
    static bool wanted (const float* p) { return p[fx::type] > 0.5f && p[fx::on] > 0.5f; }
    bool alive (const float* p) const { return wanted (p) || presence > 0; }

    /** Fait passer la place dans la chaîne. « lane » et « lanes » décrivent les bandes ouvertes par un séparateur. */
    void process (const float* p, float bpm, f2* x, f2 (&lane)[3][chunk], int& lanes, int n)
    {
        const auto kind = (Fx) (int) p[fx::type]; if (kind == Fx::none) { active = kind; presence = 0; return; }
        auto fresh = false;
        if (kind != active) { active = kind; presence = 0; splitter.reset(); if (auto* m = ready[(size_t) kind].load (std::memory_order_acquire)) m->reset(); else if (! isSplit (kind)) active = Fx::none; std::memset (held, 0, sizeof held); level = -1; fresh = true; }
        if (active == Fx::none) return;
        if (fresh || std::memcmp (raw, p + fx::knob, sizeof raw) != 0) { std::memcpy (raw, p + fx::knob, sizeof raw); read (kind, raw, value); fresh = true; }
        const auto on = p[fx::on] > 0.5f; if (! on && presence <= 0) return;
        const auto merge = [&] { if (lanes > 1) { for (int i = 0; i < n; ++i) { x[i] = lane[0][i] + lane[1][i]; if (lanes > 2) x[i] += lane[2][i]; } lanes = 1; } };
        const FxFrame f { rate, bpm, value, raw, (int) p[fx::mode], fresh };
        if (isSplit (kind)) { merge(); if (on) { lanes = splitter.run (kind, f, x, lane, n); presence = 1; } else presence = 0; return; }
        auto* m = ready[(size_t) kind].load (std::memory_order_acquire); if (presence <= 0) m->reset();
        const auto want = (int) p[fx::lane]; if (want == 0) merge(); const auto which = lanes > 1 ? std::min (want, lanes) - 1 : -1; auto* target = which < 0 ? x : lane[which];

        f2 dry[chunk]; std::memcpy (dry, target, sizeof (f2) * (size_t) n);
        m->process (f, target, n);
        if (const auto late = m->latency(); late > 0) { hold (0, dry, n, late); if (which >= 0) for (int l = 0, slot = 1; l < lanes; ++l) if (l != which) hold (slot++, lane[l], n, late); }
        const auto mix = p[fx::mix], next = dbToGain (p[fx::level]), wetTo = next * (m->adds() ? std::min (1.0f, 2 * mix) : mix), dryTo = next * (m->adds() ? std::min (1.0f, 2 - 2 * mix) : 1 - mix);
        const auto to = std::clamp (presence + (on ? 1 : -1) * (float) n / (0.008f * rate), 0.0f, 1.0f);
        const auto a1 = to * wetTo, b1 = to * dryTo + 1 - to; if (level < 0) { wet = presence * wetTo; through = presence * dryTo + 1 - presence; level = 1; }
        const auto da = (a1 - wet) / (float) n, db = (b1 - through) / (float) n; for (int i = 0; i < n; ++i) { wet += da; through += db; target[i] = f2 (wet) * target[i] + f2 (through) * dry[i]; }
        wet = a1; through = b1; presence = to;
    }
private:
    static void read (Fx kind, const float* raw, float* v) { const auto& knobs = kindOf (kind).knobs; for (size_t i = 0; i < knobCount; ++i) { v[i] = i < knobs.size() ? knobs[i].toPlain (raw[i]) : 0; if (i < knobs.size() && knobs[i].step > 0) v[i] = std::round (v[i]); } }
    void hold (int slot, f2* x, int n, int late) { auto* h = held[slot]; auto at = spot[slot]; for (int i = 0; i < n; ++i) { const auto old = h[(at - late) & 63]; h[at] = x[i]; at = (at + 1) & 63; x[i] = old; } spot[slot] = at; }
    float rate = 48000, raw[knobCount] {}, value[knobCount] {}, presence = 0, level = -1, wet = 0, through = 1; Fx active = Fx::none; Splitter splitter;
    f2 held[3][64] {}; int spot[3] {};
    std::array<std::unique_ptr<Module>, (size_t) Fx::count> own; std::array<std::atomic<Module*>, (size_t) Fx::count> ready {};
};

/** Les trois racks. Un rack vide, ou dont l'écho s'est éteint, ne calcule rien. */
class Racks
{
public:
    void prepare (float r) { const std::lock_guard<std::mutex> lock (building); for (auto& u : units) u.prepare (r); rate = r; for (auto& q : quiet) q = 0; }
    void reset() { for (auto& u : units) u.reset(); for (auto& q : quiet) q = 0; }
    void build (const float* plain) { const std::lock_guard<std::mutex> lock (building); for (int u = 0; u < fxCount; ++u) units[u].build (plain + fxParam (u, 0)); }
    bool resting (int rack) const { return quiet[rack] > 3.0f * rate; }

    /** x : le son du rack, traité sur place. Rend faux si le rack dort. */
    bool process (int rack, const float* base, float bpm, float* left, float* right, int n)
    {
        auto any = false; for (int u = rackStart[rack]; u < rackStart[rack + 1]; ++u) any |= units[u].alive (base + fxParam (u, 0));
        if (! any) return true;
        const auto loudest = [&] { auto m = 0.0f; for (int i = 0; i < n; ++i) m = std::max (m, std::abs (left[i]) + std::abs (right[i])); return m; };
        const auto fed = loudest() > 1.0e-6f; if (! fed && resting (rack)) return false;
        f2 x[chunk], lane[3][chunk]; auto lanes = 1; for (int i = 0; i < n; ++i) x[i] = { left[i], right[i] };
        for (int u = rackStart[rack]; u < rackStart[rack + 1]; ++u) units[u].process (base + fxParam (u, 0), bpm, x, lane, lanes, n);
        for (int i = 0; i < n; ++i) { if (lanes > 1) { x[i] = lane[0][i] + lane[1][i]; if (lanes > 2) x[i] += lane[2][i]; } left[i] = x[i].x; right[i] = x[i].y; }
        if (fed || loudest() > 3.0e-5f) quiet[rack] = 0; else quiet[rack] += (float) n;
        return true;
    }
private:
    Unit units[fxCount]; float rate = 48000, quiet[3] {}; std::mutex building;
};
}
