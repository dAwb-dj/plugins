#pragma once
#include <cstdio>
#include <cstdlib>
#include <utility>
#include "Random.h"
#include "Spec.h"

namespace limaille
{
/** Courbe de 0 à 1 : c > 0 part vite puis ralentit, c < 0 l'inverse, 0 est une droite. */
inline float curved (float x, float c)
{
    if (std::abs (c) < 0.01f) return x;
    const auto k = 8.0f * c;
    return (1.0f - std::exp (-k * x)) / (1.0f - std::exp (-k));
}

/** Enveloppe delay, attack, hold, decay, sustain, release, avancée d'un morceau de bloc à la fois. */
class Envelope
{
public:
    void start (bool fromZero) { if (fromZero) value = 0; from = value; stage = Stage::delay; at = 0; }
    void release() { if (stage != Stage::idle && stage != Stage::release) { stage = Stage::release; from = value; at = 0; } }
    void stop() { stage = Stage::idle; value = 0; }
    bool idle() const { return stage == Stage::idle; }
    float level() const { return value; }

    /** « p » pointe sur les réglages de cette enveloppe, dans l'ordre de limaille::env. */
    float advance (const float* p, float seconds)
    {
        while (true)
        {
            float length = 0;
            switch (stage)
            {
                case Stage::idle: return value = 0;
                case Stage::sustain: value += (p[env::sustain] - value) * std::min (1.0f, seconds * 200.0f); return value;
                case Stage::delay: length = p[env::delay]; break;
                case Stage::attack: length = p[env::attack]; break;
                case Stage::hold: length = p[env::hold]; break;
                case Stage::decay: length = p[env::decay]; break;
                case Stage::release: length = p[env::release]; break;
            }
            if (at + seconds < length)
            {
                at += seconds;
                const auto x = at / length;
                switch (stage)
                {
                    case Stage::attack: value = from + (1 - from) * curved (x, p[env::attackCurve]); break;
                    case Stage::hold: value = 1; break;
                    case Stage::decay: value = 1 + (p[env::sustain] - 1) * curved (x, p[env::decayCurve]); break;
                    case Stage::release: value = from * (1 - curved (x, p[env::releaseCurve])); break;
                    default: break;
                }
                return value;
            }
            seconds -= std::max (0.0f, length - at);
            at = 0;
            switch (stage)
            {
                case Stage::delay: stage = Stage::attack; break;
                case Stage::attack: stage = Stage::hold; value = 1; break;
                case Stage::hold: stage = Stage::decay; break;
                case Stage::decay: stage = Stage::sustain; value = p[env::sustain]; return value;
                default: stage = Stage::idle; return value = 0;
            }
        }
    }

private:
    enum class Stage { idle, delay, attack, hold, decay, sustain, release };
    Stage stage = Stage::idle;
    float value = 0, from = 0, at = 0;
};

/** Forme dessinée d'un LFO : des points reliés par des segments courbés. */
struct Shape
{
    struct Point { float x, y, curve; };
    static constexpr int resolution = 1024, maxPoints = 64;
    std::vector<Point> points { { 0, 0, 0 }, { 0.5f, 1, 0 }, { 1, 0, 0 } };

    float at (float x) const
    {
        for (size_t i = 1; i < points.size(); ++i)
            if (x <= points[i].x || i + 1 == points.size())
            {
                const auto &a = points[i - 1], &b = points[i];
                const auto width = b.x - a.x;
                return width < 1.0e-6f ? b.y : a.y + (b.y - a.y) * curved (std::clamp ((x - a.x) / width, 0.0f, 1.0f), a.curve);
            }
        return 0;
    }
    void bake (float* table) const { for (int i = 0; i <= resolution; ++i) table[i] = at ((float) i / resolution); }

    /** Texte sauvegardé avec le projet : « x,y,courbe;... ». Un texte illisible rend la forme de départ. */
    std::string text() const
    {
        std::string s; char part[64];
        for (const auto& p : points) { std::snprintf (part, sizeof part, "%s%.4g,%.4g,%.3g", s.empty() ? "" : ";", (double) p.x, (double) p.y, (double) p.curve); s += part; }
        return s;
    }
    static Shape parse (const std::string& s)
    {
        Shape out; std::vector<Point> read;
        const char* c = s.c_str();
        while (*c != 0 && (int) read.size() < maxPoints)
        {
            float v[3] {};
            for (auto& x : v) { char* end = nullptr; x = std::strtof (c, &end); if (end == c || ! std::isfinite (x)) return out; c = end; if (*c == ',') ++c; }
            read.push_back ({ std::clamp (v[0], read.empty() ? 0.0f : read.back().x, 1.0f), std::clamp (v[1], 0.0f, 1.0f), std::clamp (v[2], -1.0f, 1.0f) });
            if (*c == ';') ++c; else break;
        }
        if (read.size() < 2) return out;
        read.front().x = 0; read.back().x = 1;
        out.points = std::move (read);
        return out;
    }
};

/** Trajectoire fermée dans un carré, parcourue à vitesse constante : une sortie pour X, une pour Y. */
struct Path
{
    std::vector<std::pair<float, float>> points { { 0.5f, 0 }, { 1, 0.5f }, { 0.5f, 1 }, { 0, 0.5f } };

    void bake (float* xs, float* ys) const
    {
        const auto count = points.size();
        std::vector<float> along { 0 };
        for (size_t i = 0; i < count; ++i)
        { const auto &a = points[i], &b = points[(i + 1) % count]; along.push_back (along.back() + std::hypot (b.first - a.first, b.second - a.second)); }
        size_t k = 0;
        for (int i = 0; i <= Shape::resolution; ++i)
        {
            const auto want = along.back() * (float) i / Shape::resolution;
            while (k + 1 < count && along[k + 1] < want) ++k;
            const auto &a = points[k], &b = points[(k + 1) % count];
            const auto span = along[k + 1] - along[k], m = span > 1.0e-6f ? std::clamp ((want - along[k]) / span, 0.0f, 1.0f) : 0.0f;
            xs[i] = a.first + m * (b.first - a.first); ys[i] = a.second + m * (b.second - a.second);
        }
    }
    std::string text() const
    {
        std::string s; char part[48];
        for (const auto& [x, y] : points) { std::snprintf (part, sizeof part, "%s%.4g,%.4g", s.empty() ? "" : ";", (double) x, (double) y); s += part; }
        return s;
    }
    static Path parse (const std::string& s)
    {
        Path out; std::vector<std::pair<float, float>> read; const char* c = s.c_str();
        while (*c != 0 && (int) read.size() < Shape::maxPoints)
        {
            float v[2] {};
            for (auto& x : v) { char* end = nullptr; x = std::strtof (c, &end); if (end == c || ! std::isfinite (x)) return out; c = end; if (*c == ',') ++c; }
            read.emplace_back (std::clamp (v[0], 0.0f, 1.0f), std::clamp (v[1], 0.0f, 1.0f));
            if (*c == ';') ++c; else break;
        }
        if (read.size() >= 2) out.points = std::move (read);
        return out;
    }
};

/** Dessins d'un LFO, prêts à lire. */
struct LfoTables
{
    float drawn[Shape::resolution + 1] {}, pathX[Shape::resolution + 1] {}, pathY[Shape::resolution + 1] {};
    LfoTables() { Shape().bake (drawn); Path().bake (pathX, pathY); }
};

/** Un LFO en marche : dans une voix, ou commun à toutes en mode libre ou mono. */
class LfoState
{
public:
    void start (Random& random)
    {
        phase = 0; age = 0; fresh = true;
        cx = 0.1 + 0.8 * random.unit(); cy = 0.3 * random.unit(); cz = 20; held = random.unit(); heldY = random.unit();
    }
    /** Cale la phase sur le morceau quand l'hôte joue. */
    void follow (double songPhase) { phase = songPhase - std::floor (songPhase); }
    float x() const { return value; }
    float y() const { return second; }
    /** Part déjà montée après le retard, de 0 à 1 : une liaison qui va dans les deux sens reste centrée tant que le LFO n'est pas entré. */
    float swell() const { return open; }
    float position() const { return (float) shownPhase; }

    void advance (const float* p, const LfoTables& t, float hz, float seconds, Random& random)
    {
        age += seconds;
        const auto moving = std::clamp (age - p[lfo::delay], 0.0f, seconds);
        auto wrapped = false;
        if ((LfoMode) (int) p[lfo::mode] == LfoMode::once) phase = std::min (phase + (double) hz * moving, 1.0);
        else { phase += (double) hz * moving; if (phase >= 1) { phase -= std::floor (phase); wrapped = true; } }

        auto at = phase + p[lfo::phase]; if (at > 1) at -= 1;
        shownPhase = at;
        float a = 0, b = 0;
        switch ((LfoType) (int) p[lfo::type])
        {
            case LfoType::drawn: a = b = read (t.drawn, at); break;
            case LfoType::path: a = read (t.pathX, at); b = read (t.pathY, at); break;
            case LfoType::chaos1: spin (hz * moving * 0.8, true); a = level (cx / 40 + 0.5); b = level (cz / 50); break;
            case LfoType::chaos2: spin (hz * moving * 6.0, false); a = level (cx / 24 + 0.47); b = level (cy / 24 + 0.55); break;
            case LfoType::hold: if (wrapped) { held = random.unit(); heldY = random.unit(); } a = held; b = heldY; break;
        }
        auto in = 1.0f; if (p[lfo::rise] > 0) { in = std::clamp ((age - p[lfo::delay]) / p[lfo::rise], 0.0f, 1.0f); a *= in; b *= in; }
        if (fresh || p[lfo::smooth] <= 0) { value = a; second = b; open = in; fresh = false; }
        else
        {
            const auto k = 1 - std::exp (-seconds / (0.25f * p[lfo::smooth] * p[lfo::smooth] + 1.0e-5f));
            value += (a - value) * k; second += (b - second) * k; open += (in - open) * k;
        }
    }

private:
    static float level (double v) { return (float) std::clamp (v, 0.0, 1.0); }
    static float read (const float* t, double x)
    { const auto where = (float) x * Shape::resolution; const auto i = std::min ((int) where, Shape::resolution - 1); return t[i] + (where - (float) i) * (t[i + 1] - t[i]); }

    /** Attracteurs de Lorenz et de Rössler, par petits pas pour rester stables à toute vitesse. */
    void spin (double time, bool lorenz)
    {
        const auto most = lorenz ? 0.008 : 0.04; const auto steps = std::min (24, (int) (time / most) + 1); const auto dt = std::min (time / steps, most);
        for (int i = 0; i < steps; ++i)
        {
            const auto dx = lorenz ? 10 * (cy - cx) : -cy - cz, dy = lorenz ? cx * (28 - cz) - cy : cx + 0.2 * cy, dz = lorenz ? cx * cy - 8.0 / 3 * cz : 0.2 + cz * (cx - 5.7);
            cx += dt * dx; cy += dt * dy; cz += dt * dz;
        }
        if (! (std::abs (cx) + std::abs (cy) + std::abs (cz) < 500)) { cx = 0.5; cy = 0.2; cz = lorenz ? 20 : 0; }
    }

    double phase = 0, shownPhase = 0, cx = 0.5, cy = 0.2, cz = 20;
    float age = 0, value = 0, second = 0, open = 1, held = 0.5f, heldY = 0.5f; bool fresh = true;
};
}
