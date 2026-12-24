#pragma once
#include "Material.h"
#include "Oscillator.h"

/** Les moteurs qui lisent un son enregistré. Même sortie et mêmes déformations de niveau que l'oscillateur à table d'ondes. */
namespace limaille
{
struct Grain { double at; float ratio, left, right; int age, length; uint8_t level; };

/** Mémoire de travail d'une note, créée hors du thread audio et seulement pour le moteur qui s'en sert. */
struct Cloud { static constexpr int most = 256; Grain grains[most]; int count = 0; };
struct Weave { static constexpr int most = 4; struct Voice { f2 sound[Spectrum::size]; float phase[Spectrum::bins]; }; Voice voices[most]; };

/** Ce que l'interface montre : tête de lecture et quelques grains, de 0 à 1 dans le son ; -1 : rien. */
struct Trace { static constexpr int most = 24; float head = -1, grain[most] {}; int count = 0; };

class SampledOscillator
{
public:
    /** Ce qui appartient à la note : hauteur sans portamento, vélocité, rang (pour les zones qui alternent) et hasard. */
    struct Strike { int note; float velocity; uint32_t turn, seed; };

    void start (const Strike& s, bool cut)
    { strike = s; random.s = s.seed | 1u; for (auto& x : scatter) x = 2 * random.unit() - 1; fresh = true; if (cut) ghost = last; else ghost = last = f2 (0.0f); }

    /** « tuned » : note entendue, avec portamento et molette ; « detuned » : ce que les réglages de l'oscillateur y ajoutent, en demi-tons. */
    void render (const Material& m, Kind kind, const float* p, const float* q, float tuned, float detuned, float rate, const float* const (&modulators)[2], int n, float* left, float* right, float* mono, Cloud* cloud, Weave* weave, const float* sieve)
    {
        for (int s = 0; s < n; ++s) mono[s] = 0;
        if (shownMaterial != m.serial || shownKind != kind) { if (shownMaterial != 0) ghost = last; shownMaterial = m.serial; shownKind = kind; fresh = true; }
        const auto begin = fresh; if (fresh) { choose (m, kind, q); travel = 0; due = 0; wait = 0; fresh = false; }

        f2 y[chunk]; for (int s = 0; s < n; ++s) y[s] = f2 (0.0f);
        const Warp warps[2] { (Warp) (int) p[osc::warp1], (Warp) (int) p[osc::warp2] }; const float amounts[2] { p[osc::amount1], p[osc::amount2] };
        // FM : la vitesse de lecture suit le modulateur. Phase : c'est l'endroit lu. « way » compte le chemin depuis le début du morceau.
        float way[chunk + 1], push[chunk]; float fm[2] {}, pd[2] {}; for (int w = 0; w < 2; ++w) { const auto into = modulators[0] == modulators[1] ? 0 : w; if (warps[w] == Warp::fm) fm[into] += 24 * amounts[w] * amounts[w]; if (warps[w] == Warp::pd) pd[into] += 2 * amounts[w] * amounts[w]; }
        bent = fm[0] > 0 || fm[1] > 0 || pd[0] > 0 || pd[1] > 0; way[0] = 0; for (int s = 0; s < n; ++s) { way[s + 1] = way[s] + 1 + (fm[0] > 0 ? fm[0] * modulators[0][s] : 0.0f); push[s] = pd[0] * modulators[0][s]; }
        if (fm[1] > 0 || pd[1] > 0) { auto more = 0.0f; for (int s = 0; s < n; ++s) { more += fm[1] * modulators[1][s]; way[s + 1] += more; push[s] += pd[1] * modulators[1][s]; } }

        const auto count = std::clamp ((int) p[osc::unison], 1, kind == Kind::spectral ? Weave::most : 16);
        const Fan fan (p, count, scatter); const auto level = p[osc::level] * p[osc::level] / std::sqrt (fan.power);
        f2 gains[16]; for (int v = 0; v < count; ++v) gains[v] = f2 { fan.gl[v], fan.gr[v] };
        const auto track = q[src::track] > 0.5f; const auto semis = [&] (float root) { return detuned + (track ? tuned - root : tuned - (float) strike.note); };
        const Reading r { q, rate, n, count, gains, fan.ratio, way, push, begin };
        trace.count = 0;
        switch (kind)
        {
            case Kind::granular: if (cloud != nullptr) grains (m, p, r, semis (q[src::root]), *cloud, y); break;
            case Kind::spectral: if (weave != nullptr && m.spectrum() != nullptr) spectral (*m.spectrum(), m.clip().length, p, r, semis (q[src::root]), *weave, sieve, y); break;
            default: for (int k = 0; k < layers; ++k) sample (m, kind, k, p, r, kind == Kind::sample ? sliced ? detuned + tuned - (float) strike.note : semis (q[src::root]) : detuned + (track ? (tuned - m.zones[(size_t) layer[k]].root) * m.zones[(size_t) layer[k]].track : tuned - (float) strike.note), y); break;
        }

        for (int w = 0; w < 2; ++w)
            if (amounts[w] > 0.0005f && (warps[w] == Warp::fold || warps[w] == Warp::am || warps[w] == Warp::rm))
            { f4 wide[chunk]; for (int s = 0; s < n; ++s) wide[s] = f4 { y[s].x, y[s].y, 0, 0 }; WavetableOscillator::bendLevel (warps[w], f4 (amounts[w]), modulators[w], wide, n); for (int s = 0; s < n; ++s) y[s] = wide[s].xy; }
        // Un son relancé ou changé en cours de note : l'écart avec le précédent s'efface en une milliseconde au lieu de claquer.
        const auto calm = f2 (std::exp (-1 / (0.001f * rate))); const auto ghosts = std::abs (ghost.x) + std::abs (ghost.y) > 1.0e-6f;
        if (begin) gain = level; const auto step = (level - gain) / (float) n, bare = 0.5f / std::sqrt ((float) count);
        for (int s = 0; s < n; ++s) { mono[s] = bare * (y[s].x + y[s].y); gain += step; auto o = f2 (gain) * y[s]; if (ghosts) { o += ghost; ghost *= calm; } left[s] += o.x; right[s] += o.y; last = o; }
        if (! ghosts) ghost = f2 (0.0f);
        gain = level;
    }

    const Trace& seen() const { return trace; }

private:
    struct Reading { const float* q; float rate; int n, count; const f2* gains; const float* ratio; const float* way; const float* push; bool begin; };

    /** Au début de la note : quelles zones, quelle tranche. */
    void choose (const Material& m, Kind kind, const float* q)
    {
        layers = 0; sliced = false; begun = false; first = 0; past = 1;
        if (kind != Kind::multisample)
        {
            layer[layers++] = 0; const auto s = (Slices) (int) q[src::slices];
            if (kind == Kind::sample && s != Slices::off)
            {
                // Les tranches montent à partir de do 2, en boucle au-delà de la dernière.
                sliced = true; const auto count = s == Slices::hits ? (int) m.hits.size() : 2 << (int) s, k = ((strike.note - 48) % count + count) % count;
                if (s == Slices::hits) { const auto length = (float) m.clip().length; first = (float) m.hits[(size_t) k] / length; past = k + 1 < count ? (float) m.hits[(size_t) k + 1] / length : 1.0f; }
                else { first = (float) k / (float) count; past = (float) (k + 1) / (float) count; }
            }
            return;
        }
        const auto velocity = std::clamp ((int) std::lround (strike.velocity * 127), 1, 127); const auto dice = random.unit();
        for (size_t z = 0; z < m.zones.size() && layers < 4; ++z)
        {
            const auto& zone = m.zones[z];
            if (strike.note < zone.lowKey || strike.note > zone.highKey || velocity < zone.lowVelocity || velocity > zone.highVelocity || dice < zone.lowChance || dice >= zone.highChance) continue;
            if (zone.turns > 1 && (int) (strike.turn % (uint32_t) zone.turns) != zone.turn - 1) continue;
            layer[layers++] = (int) z;
        }
    }

    //==============================================================================
    void sample (const Material& m, Kind kind, int k, const float* p, const Reading& r, float semis, f2* y)
    {
        const auto& zone = m.zones[(size_t) layer[k]]; const auto& clip = *zone.clip; const auto* q = r.q; const auto length = (double) clip.length; const auto own = kind == Kind::multisample;
        auto from = own ? (double) zone.start : length * std::min (q[src::start], q[src::end]), to = own ? (double) zone.end : length * std::max (q[src::start], q[src::end]);
        if (sliced) { const auto a = from, b = to - from; from = a + b * first; to = a + b * past; }
        if (to - from < 8) return;
        auto loop = own ? zone.loop ? Loop::forward : Loop::off : (Loop) (int) q[src::loop]; if (sliced) loop = Loop::off;
        auto l0 = own ? (double) zone.loopStart : std::max (from, length * std::min (q[src::loopStart], q[src::loopEnd])), l1 = own ? (double) zone.loopEnd : std::min (to, length * std::max (q[src::loopStart], q[src::loopEnd]));
        if (l1 - l0 < 16) loop = Loop::off;
        const auto speed = q[src::speed]; const auto base = std::exp2 (semis / 12) * speed * clip.rate / r.rate; const auto period = (double) clip.rate / (440 * std::exp2 (((float) strike.note - 69) / 12));
        // Fondu de boucle : on mélange avec ce qui précède son début, ou à défaut avec son début même, qu'elle saute alors.
        const auto fade = loop == Loop::forward && ! own ? 0.5 * q[src::fade] * (l1 - l0) : 0.0; const auto roomBefore = l0 >= fade, roomAfter = length - l1 >= fade;
        const auto span = l1 - l0 - ((speed >= 0 ? roomBefore : roomAfter) ? 0.0 : fade);
        const auto weight = own ? f2 { zone.gain * std::min (1.0f, 1 - zone.pan), zone.gain * std::min (1.0f, 1 + zone.pan) } : f2 (1.0f);

        for (int v = 0; v < r.count; ++v)
        {
            auto& x = place[k][v]; auto& way = turn[k][v];
            if (! begun) { const auto shift = p[osc::pos] * (to - from) * 0.999 + (v > 0 ? 0.006 * clip.rate * std::abs (scatter[v]) : 0.0); x = speed < 0 ? to - 1 - shift : from + shift; way = 1; }
            const auto step = (double) base * r.ratio[v]; const auto l = clip.levelFor ((float) step); const auto* d = clip.data (l); const auto many = clip.lengthOf (l); const auto scale = 1.0 / (1 << l); const auto g = r.gains[v] * weight;
            const auto now = step * way, reach = now * r.n; const auto lowest = std::min (x, x + reach), highest = std::max (x, x + reach); const auto edge = 0.002 * clip.rate + 4;
            const auto low = loop == Loop::off ? from + (speed < 0 ? edge : 0.0) : l0 + (speed < 0 || way < 0 ? fade : speed >= 0 ? -1.0e9 : 0.0), high = loop == Loop::off ? to - (speed < 0 ? 0.0 : edge) : l1 - fade;
            if (! bent && lowest >= std::max (low, 2.0) && highest < std::min (high, length - 4) && std::abs (reach) * scale < 60)
            {
                // Le cas courant : tout le morceau tombe au milieu du son, sans rien à surveiller.
                const auto at = x * scale; const auto whole = std::floor (at); const auto* here = d + (int) whole; auto f = (float) (at - whole); const auto df = (float) (now * scale);
                for (int s = 0; s < r.n; ++s)
                {
                    const auto t = f + df * (float) s; const auto i = (int) (t + 64) - 64; const auto z = f2 (t - (float) i);
                    const auto a = here[i - 1], b = here[i], c = here[i + 1], e = here[i + 2];
                    const auto c1 = f2 (0.5f) * (c - a), c2 = a - f2 (2.5f) * b + f2 (2.0f) * c - f2 (0.5f) * e, c3 = f2 (0.5f) * (e - a) + f2 (1.5f) * (b - c);
                    y[s] += g * (((c3 * z + c2) * z + c1) * z + b);
                }
                x += reach;
                continue;
            }
            for (int s = 0; s < r.n; ++s)
            {
                const auto there = x + r.push[s] * period; auto o = readSmooth (d, many, there * scale);
                if (loop == Loop::off)
                {
                    if (x < from || x >= to) o = f2 (0.0f);
                    else { const auto left = speed < 0 ? x - from : to - x; if (left < edge) o *= f2 ((float) (left / edge)); }
                }
                else if (fade > 0)
                {
                    if (speed >= 0 && x > l1 - fade) { const auto t = f2 ((float) std::min (1.0, (x - (l1 - fade)) / fade)); o += t * (readSmooth (d, many, (there - span) * scale) - o); }
                    if (speed < 0 && x < l0 + fade) { const auto t = f2 ((float) std::min (1.0, (l0 + fade - x) / fade)); o += t * (readSmooth (d, many, (there + span) * scale) - o); }
                }
                y[s] += g * o; x += step * way * (r.way[s + 1] - r.way[s]);
                if (loop == Loop::forward) { if (speed >= 0 ? x >= l1 : x < l0) { x += speed >= 0 ? -span : span; if (x >= l1 || x < l0 - fade) x = speed >= 0 ? l0 : l1 - 1; } }
                else if (loop == Loop::pingPong) { const auto ahead = step * way > 0; if (ahead && x >= l1) { x = std::max (l0, 2 * l1 - x); way = -way; } else if (! ahead && x < l0) { x = std::min (l1 - 1, 2 * l0 - x); way = -way; } }
            }
            x = std::clamp (x, -length, 2 * length);
        }
        if (k == layers - 1) begun = true;
        if (k == 0) trace.head = place[0][0] >= from - 1 && place[0][0] <= to ? (float) (place[0][0] / length) : -1.0f;
    }

    //==============================================================================
    /** Fenêtre d'un grain, x de 0 à 1. */
    static float shapeOf (int window, float x)
    {
        x = std::clamp (x, 0.0f, 1.0f);
        const auto ease = [] (float v) { v = std::clamp (v, 0.0f, 1.0f); return v * v * (3 - 2 * v); };
        switch (window)
        {
            case 1: return ease (8 * std::min (x, 1 - x));                                // Flat
            case 2: { const auto d = 1 - x; return ease (25 * x) * d * d * d; }           // Struck
            case 3: return x * x * x * ease (25 * (1 - x));                               // Swell
            case 4: { const auto b = 4 * x * (1 - x); return b * b * b * b; }             // Needle
            default: { const auto b = 4 * x * (1 - x); return b * b; }                   // Round
        }
    }
    static float energyOf (int window) { static constexpr float all[] { 0.406f, 0.814f, 0.137f, 0.137f, 0.284f }; return all[std::clamp (window, 0, 4)]; }
    static float meanOf (int window) { static constexpr float all[] { 0.533f, 0.875f, 0.23f, 0.23f, 0.406f }; return all[std::clamp (window, 0, 4)]; }

    /** Zone parcourue et tête de lecture communes à Granular et Spectral : avance, revient ou s'arrête au bout. */
    double headAt (const float* p, const float* q, double length, double ahead, double& from, double& to) const
    {
        from = length * std::min (q[src::start], q[src::end]); to = std::max (from + 1, length * std::max (q[src::start], q[src::end])); const auto span = to - from;
        auto x = p[osc::pos] * span + travel + ahead; if (q[src::speed] < 0) x += span;
        switch ((Loop) (int) q[src::loop])
        {
            case Loop::forward: x -= span * std::floor (x / span); break;
            case Loop::pingPong: { x /= 2 * span; x -= std::floor (x); x = 2 * span * (x < 0.5 ? x : 1 - x); break; }
            default: x = std::clamp (x, 0.0, span - 1); break;
        }
        return from + x;
    }

    void grains (const Material& m, const float* p, const Reading& r, float semis, Cloud& cloud, f2* y)
    {
        const auto& clip = m.clip(); const auto* q = r.q; double from, to; const auto head = headAt (p, q, clip.length, 0, from, to); const auto window = (int) q[src::window];
        const auto wanted = std::clamp (q[src::grains], 1.0f, 256.0f), size = std::max (64.0f, q[src::size] * r.rate), every = size / wanted;
        const auto spray = q[src::spray] * clip.rate, base = std::exp2 (semis / 12) * clip.rate / r.rate;
        // Des grains épars s'ajoutent en puissance, des grains alignés s'ajoutent tout droit : le niveau tient compte des deux.
        const auto loose = std::min (1.0f, q[src::spray] * 200 + q[src::pitchSpray] * 0.05f), sums = 1 / std::max (1.0f, wanted * meanOf (window)), powers = 1 / std::sqrt (std::max (1.0f, wanted * energyOf (window))), level = (sums + loose * (powers - sums)) * std::sqrt ((float) r.count); // les grains se partagent les voix d'unison au lieu de s'y multiplier
        const auto spawn = [&] (int late, float age)
        {
            if (cloud.count >= Cloud::most) return;
            auto& g = cloud.grains[cloud.count++]; const auto v = (int) (wait++ % (uint32_t) r.count);
            auto ratio = base * r.ratio[v]; if (q[src::pitchSpray] > 0) ratio *= std::exp2 ((2 * random.unit() - 1) * q[src::pitchSpray] / 1200);
            g.length = (int) size; g.age = age > 0 ? (int) (age * size) : -late; g.level = (uint8_t) clip.levelFor (ratio);
            g.at = head + (2 * random.unit() - 1) * spray; if (random.unit() < q[src::reverse]) { g.at += ratio * size; ratio = -ratio; }
            g.at += ratio * (float) std::max (0, g.age); g.ratio = ratio;
            float a, b; panGains ((2 * random.unit() - 1) * q[src::panSpray], a, b); g.left = level * a * r.gains[v].x; g.right = level * b * r.gains[v].y;
        };
        if (r.begin) { cloud.count = 0; const auto many = std::min (256, (int) std::lround (wanted)); for (int i = 1; i < many; ++i) spawn (0, ((float) i + 0.5f * (random.unit() - 0.5f)) / (float) many); }
        while (due < (float) r.n) { spawn ((int) due, 0); due += std::max (0.25f, every * (1 + 0.6f * loose * (random.unit() - 0.5f))); }
        due -= (float) r.n;

        const auto period = clip.rate / (440 * std::exp2 (((float) strike.note - 69) / 12));
        for (int k = 0; k < cloud.count;)
        {
            auto& g = cloud.grains[k]; const auto a = std::max (0, -g.age), b = std::min (r.n, g.length - g.age);
            if (b > a)
            {
                // La fenêtre se calcule aux bords de tronçons de 8 échantillons au plus, droite entre deux.
                const auto scale = 1.0 / (1 << g.level); const auto* d = clip.data (g.level); const auto many = clip.lengthOf (g.level); const auto pan = f2 { g.left, g.right }; const auto inverse = 1 / (float) g.length;
                const auto speed = (float) (g.ratio * scale); const auto start = g.at * scale; const auto reach = std::abs (speed) * (float) r.n + 2;
                const auto safe = ! bent && start - reach > 0 && start + reach < many && reach < 62; const auto whole = std::floor (start); const auto* here = d + (int) whole; const auto rest = (float) (start - whole);
                const auto section = g.length >= 1024 ? 32 : 8;
                for (int s = a; s < b;)
                {
                    const auto e = std::min (b, s + section); const auto w0 = shapeOf (window, (float) (g.age + s) * inverse), dw = (shapeOf (window, (float) (g.age + e) * inverse) - w0) / (float) (e - s); const auto s0 = s;
                    if (safe) for (; s + 4 <= e; s += 4)
                    {
                        // Quatre échantillons à la fois : deux points voisins se lisent d'un coup, gauche et droite ensemble.
                        const f4 lane { 0, 1, 2, 3 }; const auto t = f4 (rest) + f4 (speed) * (f4 ((float) (s - a)) + lane) + f4 (64.0f); const auto i = toInt (t); const auto z = t - toFloat (i), w = f4 (w0) + f4 (dw) * (f4 ((float) (s - s0)) + lane);
                        const auto two = [&] (int j, f4 zz, f4 ww) { const auto p0 = here + (i[j] - 64), p1 = here + (i[j + 1] - 64); f4 u, v; std::memcpy (&u, p0, 16); std::memcpy (&v, p1, 16); const auto lo = f4 { u.x, u.y, v.x, v.y }, hi = f4 { u.z, u.w, v.z, v.w }; f4 o; std::memcpy (&o, y + s + j, 16); o += f4 { pan.x, pan.y, pan.x, pan.y } * ww * (lo + zz * (hi - lo)); std::memcpy (y + s + j, &o, 16); };
                        two (0, z.xxyy, w.xxyy); two (2, z.zzww, w.zzww);
                    }
                    if (safe) for (; s < e; ++s) { const auto t = rest + speed * (float) (s - a) + 64.0f; const auto i = (int) t; const auto lo = here[i - 64], hi = here[i - 63]; y[s] += pan * f2 (w0 + dw * (float) (s - s0)) * (lo + f2 (t - (float) i) * (hi - lo)); }
                    else for (; s < e; ++s) { const auto t = start + speed * (r.way[s] - r.way[a]) + r.push[s] * period * scale; if (t > -3 && t < many + 2) { const auto i = (int) (t + 4) - 4; const auto f = f2 ((float) (t - i)); y[s] += pan * f2 (w0 + dw * (float) (s - s0)) * (d[i] + f * (d[i + 1] - d[i])); } }
                }
                g.at += g.ratio * (r.way[b] - r.way[a]);
            }
            g.age += r.n;
            if (g.age >= g.length) g = cloud.grains[--cloud.count]; else ++k;
        }
        travel += (double) q[src::speed] * r.n * clip.rate / r.rate; keepTravel (q, to - from);
        trace.head = (float) (head / clip.length); trace.count = std::min (Trace::most, cloud.count); for (int i = 0; i < trace.count; ++i) trace.grain[i] = (float) (cloud.grains[i].at / clip.length);
    }
    /** La tête ne s'éloigne pas sans fin : revenir en arrière répond aussitôt. */
    void keepTravel (const float* q, double span) { if ((Loop) (int) q[src::loop] == Loop::off) travel = std::clamp (travel, -span, span); else travel -= 2 * span * std::floor (travel / (2 * span)); }

    //==============================================================================
    void spectral (const Spectrum& m, double whole, const float* p, const Reading& r, float semis, Weave& weave, const float* sieve, f2* y)
    {
        constexpr auto hop = Spectrum::hop; const auto* q = r.q; const auto step = (double) q[src::speed] * m.rate / r.rate; double from, to;
        const auto length = (double) (m.frames - 1) * hop + 1;
        if (r.begin)
        {
            // Trois images d'avance : le son est plein dès le premier échantillon.
            for (int v = 0; v < r.count; ++v) { std::memset (weave.voices[v].sound, 0, sizeof weave.voices[v].sound); std::memset (weave.voices[v].phase, 0, sizeof weave.voices[v].phase); }
            filled = r.count; ready = 0; anew = true; used = false; for (int i = 0; i < 3; ++i) { image (m, r, semis, weave, sieve, headAt (p, q, length, step * (i - 1) * hop, from, to) + (q[src::loop] < 0.5f && p[osc::pos] <= 0 && q[src::start] <= 0 && step > 0 ? std::min (0.0, step * (i - 1) * hop) : 0.0)); slide (weave, r.count); }
        }
        for (; filled < r.count; ++filled) { std::memset (weave.voices[filled].sound, 0, sizeof weave.voices[filled].sound); std::memset (weave.voices[filled].phase, 0, sizeof weave.voices[filled].phase); }
        filled = r.count;
        for (int s = 0; s < r.n;)
        {
            if (ready == 0) { if (used) slide (weave, r.count); image (m, r, semis, weave, sieve, headAt (p, q, length, step * 2 * hop, from, to)); ready = hop; used = true; }
            const auto take = std::min (r.n - s, ready), at = hop - ready;
            for (int v = 0; v < r.count; ++v) { const auto* o = weave.voices[v].sound + at; for (int i = 0; i < take; ++i) y[s + i] += r.gains[v] * o[i]; }
            s += take; ready -= take; travel += step * take;
        }
        const auto head = headAt (p, q, length, 0, from, to); keepTravel (q, to - from); trace.head = (float) (head / whole);
    }
    static void slide (Weave& weave, int count)
    { constexpr auto keep = Spectrum::size - Spectrum::hop; for (int v = 0; v < count; ++v) { auto* o = weave.voices[v].sound; std::memmove (o, o + Spectrum::hop, sizeof (f2) * keep); std::memset (o + keep, 0, sizeof (f2) * Spectrum::hop); } }

    /** Pose une image du son, centrée 1024 échantillons plus loin : chaque région du spectre glisse vers sa nouvelle hauteur et sa phase
        continue celle d'avant. Le timbre reste en place, sauf demande contraire. */
    void image (const Spectrum& m, const Reading& r, float semis, Weave& weave, const float* sieve, double centre)
    {
        constexpr auto size = Spectrum::size, bins = Spectrum::bins; const auto* q = r.q;
        auto f = (int) std::lround (centre / Spectrum::hop); if (std::abs (q[src::speed]) < 0.25f && f > 0) f += (int) (random.bits() % 3) - 1; // figé, le grain du son reste vivant
        const auto hit = f >= 0 && f < m.frames && m.strikes[(size_t) f] != 0 && f != before; before = f;
        if (f < 0 || f >= m.frames) { anew = true; return; }
        const auto* l = m.left.data() + (size_t) f * bins; const auto* rr = m.mono ? nullptr : m.right.data() + (size_t) f * bins; const auto* env = m.envelope.data() + (size_t) f * Spectrum::bands;
        const auto timbre = [env] (float bin) { const auto x = std::clamp (bin / 8, 0.0f, (float) Spectrum::bands - 1.001f); const auto i = (int) x; return env[i] + (x - (float) i) * (env[i + 1] - env[i]); };
        const auto amount = sieve != nullptr ? q[src::sieve] : 0.0f, shift = std::exp2 (-q[src::sieveShift] / 12), colour = std::exp2 (-q[src::timbre] / 12); const auto& window = Spectrum::window(); const auto again = anew || hit, real = std::abs (q[src::speed] * m.rate / r.rate - 1) < 1.0e-4f; anew = false;
        for (int v = 0; v < r.count; ++v)
        {
            auto& w = weave.voices[v]; alignas (16) float re[size], im[size]; std::memset (re, 0, sizeof re); std::memset (im, 0, sizeof im); float next[bins]; std::memcpy (next, w.phase, sizeof next);
            const auto pitch = std::exp2 (semis / 12) * r.ratio[v], ratio = pitch * m.rate / r.rate; const auto restart = again || (real && std::abs (ratio - 1) < 1.0e-4f); // ni étiré ni transposé : les phases d'origine
            for (int k = m.first[(size_t) f]; k < m.first[(size_t) f + 1]; ++k)
            {
                const auto& peak = m.peaks[(size_t) k]; const auto moved = (int) std::lround ((float) peak.bin * ratio) - peak.bin, to = peak.bin + moved; if (to < 1 || to >= bins - 1) continue;
                const auto phase = restart ? peak.phase : w.phase[to] + peak.omega * ratio * Spectrum::hop, turned = phase - peak.phase;
                auto loud = 1.0f; const auto where = (float) peak.bin * pitch * colour;
                if (std::abs (where - (float) peak.bin) > 0.01f) loud = std::exp2 (std::clamp (timbre (where) - timbre (peak.bin), -8.0f, 5.0f));
                if (amount > 0) { const auto hz = (float) to * r.rate / size * shift, x = std::clamp (std::log2 (std::max (hz, 20.0f) / 20) / 9.965784f, 0.0f, 1.0f) * 256; const auto i = std::min (255, (int) x); loud *= 1 - amount * (1 - (sieve[i] + (x - (float) i) * (sieve[i + 1] - sieve[i]))); }
                const auto c = loud * std::cos (turned), s = loud * std::sin (turned); const auto wrapped = phase - 6.2831853f * std::floor (phase / 6.2831853f);
                const auto low = std::max ((int) peak.low, 1 - moved), high = std::min ((int) peak.high, bins - 2 - moved);
                for (int b = low; b <= high; ++b)
                {
                    const auto t = b + moved; const auto a = l[b]; const f2 x { a.x * c - a.y * s, a.x * s + a.y * c };
                    if (rr == nullptr) { re[t] += x.x - x.y; im[t] += x.y + x.x; re[size - t] += x.x + x.y; im[size - t] += x.x - x.y; }
                    else { const auto e = rr[b]; const f2 z { e.x * c - e.y * s, e.x * s + e.y * c }; re[t] += x.x - z.y; im[t] += x.y + z.x; re[size - t] += x.x + z.y; im[size - t] += z.x - x.y; }
                    next[t] = wrapped;
                }
            }
            std::memcpy (w.phase, next, sizeof next); Spectrum::fft().run (re, im, 1); constexpr auto scale = 1.0f / (size * 1.5f);
            // La phase est comptée au centre de l'image : on relit la transformée décalée d'une moitié.
            for (int i = 0; i < size; ++i) { const auto j = (i + size / 2) & (size - 1); w.sound[i] += f2 (window[(size_t) i] * scale) * f2 { re[j], im[j] }; }
        }
    }

    Strike strike { 60, 1, 0, 1 }; Random random; uint32_t shownMaterial = 0; Kind shownKind = Kind::wavetable;
    float scatter[16] {}, gain = 0, due = 0, first = 0, past = 1; f2 last {}, ghost {}; bool fresh = true, sliced = false, begun = false, bent = false, anew = true, used = false;
    int layer[4] {}, layers = 0, ready = 0, filled = 0, before = -1; uint32_t wait = 0;
    double place[4][16] {}, travel = 0; double turn[4][16] {}; Trace trace;
};
}
