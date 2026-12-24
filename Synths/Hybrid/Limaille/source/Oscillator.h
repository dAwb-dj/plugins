#pragma once
#include <dsp/Simd.h>
#include "Random.h"
#include "Tables.h"

namespace limaille
{
using namespace shared::simd;
constexpr int chunk = 32; // le moteur avance par morceaux de 32 échantillons au plus

inline void panGains (float pan, float& l, float& r) { l = std::sqrt (0.5f * (1 - pan)) * 1.41421356f; r = std::sqrt (0.5f * (1 + pan)) * 1.41421356f; }

/** Répartition des voix d'unison : désaccord, poids centre/côtés, panoramique alterné. Puissance constante quel que soit leur nombre.
    La même pour tous les moteurs. */
struct Fan
{
    alignas (16) float ratio[16] {}, gl[16] {}, gr[16] {}, spreads[16] {};
    float power = 0;

    Fan (const float* p, int count, const float* scatter)
    {
        const auto stack = (int) p[osc::stack];
        const auto law = (Spread) (int) p[osc::spread];
        for (int v = 0; v < count; ++v)
        {
            const auto spread = count == 1 ? 0.0f : 2.0f * (float) v / (float) (count - 1) - 1.0f;
            const auto central = count == 1 || std::abs (spread) <= 1.01f / (float) (count - 1);
            const auto g = central ? 1.0f : p[osc::blend];
            power += g * g;
            // Loi de désaccord : où chaque voix se place entre le centre et les bords.
            const auto far = std::abs (spread);
            auto bent = far;
            switch (law)
            {
                case Spread::super: bent = far * (0.45f + 0.55f * far * far); break;
                case Spread::exponential: bent = far * far * far; break;
                case Spread::inverse: bent = far > 0 ? std::sqrt (far) : 0.0f; break;
                case Spread::random: bent = far > 0 ? std::abs (scatter[v]) : 0.0f; break;
                default: break;
            }
            const auto x = (spread < 0 ? -bent : bent) * p[osc::detune] * (0.69314718f / 1200.0f);
            ratio[v] = 1 + x * (1 + x * (0.5f + x * 0.1666667f));
            // Empilement : une voix sur deux ou sur trois monte d'une octave ou d'une quinte.
            if (count > 1 && stack > 0)
            {
                if (stack == 1) ratio[v] *= v % 2 ? 2.0f : 1.0f;
                else if (stack == 2) ratio[v] *= v % 2 ? 1.5f : 1.0f;
                else ratio[v] *= v % 3 == 1 ? 2.0f : v % 3 == 2 ? 1.5f : 1.0f;
            }
            spreads[v] = spread;
            const auto side = count == 1 ? 0.0f : (v % 2 ? -1.0f : 1.0f) * std::abs (spread) * (spread < 0 && count % 2 ? -1.0f : 1.0f);
            panGains (std::clamp (p[osc::pan] + side * p[osc::width], -1.0f, 1.0f), gl[v], gr[v]);
            gl[v] *= g; gr[v] *= g;
        }
    }
};

/** Oscillateur à table d'ondes, jusqu'à 16 voix d'unison par groupes de 4.
    Chaque étape (phase, déformations, lecture, amplitude) est une passe courte sur le morceau : le choix de la
    déformation se fait une fois par passe, jamais par échantillon. */
class WavetableOscillator
{
public:
    void start (const float* p, Random& random)
    {
        for (auto& x : scatter) x = 2 * random.unit() - 1;
        for (auto& group : phase) for (int k = 0; k < 4; ++k)
        { const auto x = p[osc::phase] + p[osc::random] * random.unit(); group[k] = (uint32_t) ((double) (x - std::floor (x)) * 4294967295.0); }
        fresh = true;
    }

    /** « increment » : cycles par échantillon. « modulators » : pour chaque déformation, signal mono de la source que FM, PD, AM et RM écoutent.
        Ajoute à left/right le son au niveau demandé, et écrit dans « mono » le son nu qui peut moduler un autre oscillateur. */
    void render (const Wavetable& table, const float* p, float increment, const float* const (&modulators)[2], int n, float* left, float* right, float* mono)
    {
        const auto count = std::clamp ((int) p[osc::unison], 1, 16), groups = (count + 3) / 4;
        const Warp warps[2] { (Warp) (int) p[osc::warp1], (Warp) (int) p[osc::warp2] };
        const float amounts[2] { p[osc::amount1], p[osc::amount2] };
        const auto fan = count > 1 ? p[osc::warpSpread] : 0.0f, posFan = count > 1 ? p[osc::posSpread] : 0.0f;
        const auto active = [&] (int w) { return warps[w] != Warp::off && amounts[w] + fan > 0.0005f; };
        auto slope = 1.0f;
        for (int w = 0; w < 2; ++w) if (active (w)) slope *= slopeOf (warps[w], std::min (1.0f, amounts[w] + 0.5f * fan));

        const auto stack = (int) p[osc::stack];
        const auto highest = count == 1 ? 1.0f : stack == 0 ? 1.0f : stack == 2 ? 1.5f : 2.0f;
        const auto level = Wavetable::levelFor (increment * slope * highest);
        const auto length = (float) table.lengthOf (level);
        const auto where = std::clamp (p[osc::pos], 0.0f, 1.0f) * (float) (table.frameCount() - 1);
        const auto first = std::min ((int) where, table.frameCount() - 2);
        const auto* a = table.frame (level, first); const auto* b = table.frame (level, first + 1);
        const auto morph = where - (float) first;

        const Fan fan16 (p, count, scatter); const auto& ratio = fan16.ratio; const auto& gl = fan16.gl; const auto& gr = fan16.gr; const auto& spreads = fan16.spreads; const auto power = fan16.power;
        const auto scale = p[osc::level] * p[osc::level] / std::sqrt (power), bare = 1 / std::sqrt (power * (float) std::max (1, count));
        for (int s = 0; s < n; ++s) mono[s] = 0;

        f4 x[chunk], amp[chunk], y[chunk];
        const auto step = f4 (1.0f / (float) n);
        for (int g = 0; g < groups; ++g)
        {
            const auto k = 4 * g;
            const auto inc = f4 (increment) * f4 { ratio[k], ratio[k + 1], ratio[k + 2], ratio[k + 3] };
            auto windowed = false;
            const auto lane = f4 { spreads[k], spreads[k + 1], spreads[k + 2], spreads[k + 3] };
            f4 depth[2]; for (int w = 0; w < 2; ++w) depth[w] = minOf (maxOf (f4 (amounts[w]) + lane * f4 (0.5f * fan), f4 (0.0f)), f4 (1.0f));

            // 1. Phase, avec la modulation de fréquence qui agit sur l'avance elle-même.
            f4 fm[2] {}; bool wobbles[2] {};
            for (int w = 0; w < 2; ++w) if (active (w) && warps[w] == Warp::fm) { const auto into = w == 1 && wobbles[0] && modulators[0] == modulators[1] ? 0 : w; fm[into] += f4 (24.0f) * depth[w] * depth[w]; wobbles[into] = true; }
            auto ph = phase[g];
            if (wobbles[0] && wobbles[1]) for (int s = 0; s < n; ++s) { x[s] = unit (ph); ph += cycles (fraction (inc * (f4 (1.0f) + fm[0] * f4 (modulators[0][s]) + fm[1] * f4 (modulators[1][s])))); }
            else if (wobbles[0] || wobbles[1])
            {
                const auto one = wobbles[0] ? 0 : 1; const auto deep = fm[one]; const auto* m = modulators[one];
                for (int s = 0; s < n; ++s) { x[s] = unit (ph); ph += cycles (fraction (inc * (f4 (1.0f) + deep * f4 (m[s])))); }
            }
            else { const auto d = cycles (inc); for (int s = 0; s < n; ++s) { x[s] = unit (ph); ph += d; } }
            phase[g] = ph;

            // 2. Déformations de la phase.
            for (int w = 0; w < 2; ++w) if (active (w)) bendPhase (warps[w], depth[w], modulators[w], x, amp, windowed, n);

            // 3. Lecture : deux échantillons voisins dans deux images voisines.
            const auto mix = f4 (morph);
            if (posFan > 0.0005f)
            {
                // Chaque voix lit à sa propre position dans la table.
                const float *from[4], *to[4]; auto between = f4 (0.0f);
                for (int v = 0; v < 4; ++v)
                {
                    const auto here = std::clamp (p[osc::pos] + 0.5f * posFan * spreads[k + v], 0.0f, 1.0f) * (float) (table.frameCount() - 1);
                    const auto at = std::min ((int) here, table.frameCount() - 2);
                    from[v] = table.frame (level, at); to[v] = table.frame (level, at + 1); between[v] = here - (float) at;
                }
                for (int s = 0; s < n; ++s) y[s] = read (from, to, between, x[s] * f4 (length));
            }
            else if (morph < 0.0005f) for (int s = 0; s < n; ++s) y[s] = read (a, x[s] * f4 (length));
            else for (int s = 0; s < n; ++s) { const auto at = x[s] * f4 (length); y[s] = read (a, b, mix, at); }

            // 4. Déformations de l'amplitude.
            if (windowed) for (int s = 0; s < n; ++s) y[s] *= amp[s];
            for (int w = 0; w < 2; ++w) if (active (w)) bendLevel (warps[w], depth[w], modulators[w], y, n);

            // 5. Mélange, avec des gains qui glissent d'un morceau à l'autre.
            const auto toL = f4 (scale) * f4 { gl[k], gl[k + 1], gl[k + 2], gl[k + 3] }, toR = f4 (scale) * f4 { gr[k], gr[k + 1], gr[k + 2], gr[k + 3] };
            auto l = fresh ? toL : gainL[g], r = fresh ? toR : gainR[g];
            const auto dl = (toL - l) * step, dr = (toR - r) * step;
            const auto keep = f4 { k < count ? bare : 0, k + 1 < count ? bare : 0, k + 2 < count ? bare : 0, k + 3 < count ? bare : 0 };
            for (int s = 0; s < n; ++s) { l += dl; r += dr; left[s] += sum (y[s] * l); right[s] += sum (y[s] * r); mono[s] += sum (y[s] * keep); }
            gainL[g] = toL; gainR[g] = toR;
        }
        for (int g = groups; g < 4; ++g) gainL[g] = gainR[g] = f4 (0.0f);
        fresh = false;
    }

private:
    static float slopeOf (Warp w, float a)
    {
        switch (w)
        {
            case Warp::sync: case Warp::softSync: return std::exp2 (4 * a);
            case Warp::bendIn: case Warp::bendOut: case Warp::bendPlus: case Warp::bendMinus: return 1 + 7 * a;
            case Warp::squeeze: return 1 / (1 - 0.95f * a);
            case Warp::skew: return 0.5f / (0.5f - 0.47f * a);
            case Warp::mirror: return 1 + a;
            case Warp::fm: return 1 + 6 * a * a;
            case Warp::pd: return 1 + 3 * a;
            case Warp::fold: return 1 + 2 * a;
            default: return 1;
        }
    }

    static f4 powerOfTwo (f4 v) { return { std::exp2 (v.x), std::exp2 (v.y), std::exp2 (v.z), std::exp2 (v.w) }; }

    static void bendPhase (Warp w, f4 a, const float* m, f4* x, f4* amp, bool& windowed, int n)
    {
        const auto one = f4 (1.0f);
        switch (w)
        {
            case Warp::softSync:
                if (! windowed) { for (int s = 0; s < n; ++s) amp[s] = one; windowed = true; }
                for (int s = 0; s < n; ++s) { auto q = x[s] * x[s]; q *= q; amp[s] *= one - q * q; }
                [[fallthrough]];
            case Warp::sync: { const auto r = powerOfTwo (f4 (4.0f) * a); for (int s = 0; s < n; ++s) x[s] = fraction (x[s] * r); break; }
            case Warp::bendIn: { const auto c = one + f4 (7.0f) * a; for (int s = 0; s < n; ++s) x[s] = x[s] / (x[s] + (one - x[s]) * c); break; }
            case Warp::bendOut: { const auto c = one / (one + f4 (7.0f) * a); for (int s = 0; s < n; ++s) x[s] = x[s] / (x[s] + (one - x[s]) * c); break; }
            // Autour du milieu du cycle : « + » y resserre l'onde, « - » l'étale vers les bords.
            case Warp::bendPlus: case Warp::bendMinus:
            {
                const auto k = one + f4 (7.0f) * a, c = w == Warp::bendPlus ? one / k : k, half = f4 (0.5f), top = f4 (0.9999999f);
                for (int s = 0; s < n; ++s) { const auto d = x[s] * f4 (2.0f) - one, u = absOf (d), v = u / (u + (one - u) * c); x[s] = minOf (half + half * pick (d < f4 (0.0f), -v, v), top); }
                break;
            }
            case Warp::squeeze: { const auto r = one / (one - f4 (0.95f) * a); for (int s = 0; s < n; ++s) x[s] = minOf (x[s] * r, f4 (0.9999999f)); break; }
            case Warp::skew:
            {
                const auto half = f4 (0.5f), edge = half - f4 (0.47f) * a, up = half / edge, down = half / (one - edge);
                for (int s = 0; s < n; ++s) x[s] = minOf (pick (x[s] < edge, x[s] * up, f4 (0.5f) + (x[s] - edge) * down), f4 (0.9999999f));
                break;
            }
            case Warp::mirror: for (int s = 0; s < n; ++s) { const auto fold = one - absOf (x[s] * f4 (2.0f) - one); x[s] = minOf (x[s] + a * (fold - x[s]), f4 (0.9999999f)); } break;
            case Warp::stairs: { const auto k = powerOfTwo (f4 (8.0f) - f4 (6.5f) * a); for (int s = 0; s < n; ++s) x[s] = floorOf (x[s] * k) / k; break; }
            case Warp::pd: for (int s = 0; s < n; ++s) x[s] = fraction (x[s] + f4 (2.0f) * a * a * f4 (m[s])); break;
            default: break;
        }
    }

public:
    static void bendLevel (Warp w, f4 a, const float* m, f4* y, int n)
    {
        switch (w)
        {
            case Warp::fold: // repli en triangle adouci : au-delà de +-1 l'onde revient sur elle-même
            {
                const auto drive = f4 (0.25f) * (f4 (1.0f) + f4 (5.0f) * a);
                for (int s = 0; s < n; ++s) { const auto t = fraction (y[s] * drive + f4 (0.25f)); const auto v = f4 (1.0f) - absOf (t * f4 (4.0f) - f4 (2.0f)); y[s] = v * (f4 (1.5f) - f4 (0.5f) * v * v); }
                break;
            }
            case Warp::am: for (int s = 0; s < n; ++s) y[s] *= f4 (1.0f) - f4 (0.5f) * a * f4 (1 - m[s]); break;
            case Warp::rm: for (int s = 0; s < n; ++s) y[s] *= f4 (1.0f) - a * f4 (1 - m[s]); break;
            default: break;
        }
    }

private:
    static f4 read (const float* t, f4 at)
    {
        const auto i = toInt (at); const auto f = at - toFloat (i);
        const f4 u { t[i.x], t[i.y], t[i.z], t[i.w] }, v { t[i.x + 1], t[i.y + 1], t[i.z + 1], t[i.w + 1] };
        return u + f * (v - u);
    }
    static f4 read (const float* a, const float* b, f4 mix, f4 at)
    {
        const auto i = toInt (at); const auto f = at - toFloat (i);
        const f4 u { a[i.x], a[i.y], a[i.z], a[i.w] }, v { a[i.x + 1], a[i.y + 1], a[i.z + 1], a[i.w + 1] };
        const f4 w { b[i.x], b[i.y], b[i.z], b[i.w] }, z { b[i.x + 1], b[i.y + 1], b[i.z + 1], b[i.w + 1] };
        const auto p = u + f * (v - u), q = w + f * (z - w);
        return p + mix * (q - p);
    }

    static f4 read (const float* const* a, const float* const* b, f4 mix, f4 at)
    {
        const auto i = toInt (at); const auto f = at - toFloat (i);
        const f4 u { a[0][i.x], a[1][i.y], a[2][i.z], a[3][i.w] }, v { a[0][i.x + 1], a[1][i.y + 1], a[2][i.z + 1], a[3][i.w + 1] };
        const f4 w { b[0][i.x], b[1][i.y], b[2][i.z], b[3][i.w] }, z { b[0][i.x + 1], b[1][i.y + 1], b[2][i.z + 1], b[3][i.w + 1] };
        const auto p = u + f * (v - u), q = w + f * (z - w);
        return p + mix * (q - p);
    }

    float scatter[16] {};
    u4 phase[4] {};
    f4 gainL[4] {}, gainR[4] {};
    bool fresh = true;
};

/** Sub : une seule voix, forme simple. */
class SubOscillator
{
public:
    void start() { phase = 0; fresh = true; }
    void render (const Wavetable& table, const float* p, float increment, int n, float* left, float* right, float* mono)
    {
        const auto level = Wavetable::levelFor (increment);
        const auto* t = table.frame (level, std::clamp ((int) p[sub::shape], 0, table.frameCount() - 1));
        const auto length = (float) table.lengthOf (level); const auto step = (uint32_t) ((double) std::min (increment, 0.49f) * 4294967296.0);
        float l, r; panGains (p[sub::pan], l, r); l *= p[sub::level] * p[sub::level]; r *= p[sub::level] * p[sub::level];
        if (fresh) { gl = l; gr = r; fresh = false; }
        const auto dl = (l - gl) / (float) n, dr = (r - gr) / (float) n;
        for (int s = 0; s < n; ++s)
        {
            const auto at = (float) (phase >> 8) * (1.0f / 16777216.0f) * length; const auto i = (int) at;
            phase += step;
            mono[s] = t[i] + (at - (float) i) * (t[i + 1] - t[i]);
            gl += dl; gr += dr; left[s] += gl * mono[s]; right[s] += gr * mono[s];
        }
        gl = l; gr = r;
    }

private:
    uint32_t phase = 0; float gl = 0, gr = 0; bool fresh = true;
};

/** Bruit : cinq familles, une couleur grave/aigu, une largeur. */
class NoiseSource
{
public:
    void start (Random& r) { random.s = r.bits() | 1u; for (auto& c : state) c = {}; held = f2 (0.0f); wait = 0; fresh = true; }
    void render (const float* p, float increment, float rate, int n, float* left, float* right, float* mono)
    {
        const auto type = (int) p[noise::type]; const auto g = p[noise::level] * p[noise::level], colour = p[noise::colour];
        if (fresh) { gain = g; fresh = false; }
        const auto dg = (g - gain) / (float) n, side = p[noise::width];
        const auto edge = 1 - std::exp (-6.2831853f * (colour < 0 ? 18000 * std::exp2 (6 * colour) : 60 * std::exp2 (6.5f * colour)) / rate);
        const auto two = [&] { const auto b = random.bits(); return f2 { (float) (int16_t) (b & 0xffff), (float) (int16_t) (b >> 16) } * f2 (1 / 32768.0f); };
        for (int s = 0; s < n; ++s)
        {
            f2 v;
            switch (type)
            {
                case 1: { const auto w = two(); state[0] = f2 (0.99765f) * state[0] + f2 (0.0990460f) * w; state[1] = f2 (0.963f) * state[1] + f2 (0.2965164f) * w; state[2] = f2 (0.57f) * state[2] + f2 (1.0526913f) * w; v = f2 (0.25f) * (state[0] + state[1] + state[2] + f2 (0.1848f) * w); break; }
                case 2: state[0] = f2 (0.995f) * state[0] + f2 (0.06f) * two(); v = f2 (1.6f) * state[0]; break;
                case 3: { const auto hit = random.unit() < 14.0f / rate; if (hit) state[1] = two() * f2 (1.4f); state[1] *= f2 (0.86f); v = state[1]; break; }
                case 4: wait -= increment * 16; if (wait <= 0) { wait += 1; held = two(); } v = held; break;
                default: v = two();
            }
            if (colour < -0.01f) v = low += f2 (edge) * (v - low);
            else if (colour > 0.01f) { low += f2 (edge) * (v - low); v -= low; }
            const auto mid = 0.5f * (v.x + v.y), wide = 0.5f * (v.x - v.y) * side;
            mono[s] = mid; gain += dg;
            left[s] += gain * (mid + wide); right[s] += gain * (mid - wide);
        }
        gain = g;
    }

private:
    Random random; f2 state[3] {}, low {}, held {}; float wait = 0, gain = 0; bool fresh = true;
};
}
