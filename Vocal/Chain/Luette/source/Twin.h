#pragma once
#include <dsp/Filters.h>
#include <vector>

namespace luette
{
using namespace shared;

/** Ligne à retard avec lecture entre deux échantillons. */
class Line
{
public:
    void prepare (double samples) { data.assign ((size_t) samples + 4, 0.0f); at = 0; }
    void reset() { std::fill (data.begin(), data.end(), 0.0f); }
    void write (float x) { if (++at >= (int) data.size()) at = 0; data[(size_t) at] = x; }
    float read (float delay) const
    {
        const auto size = (int) data.size();
        const auto d = std::clamp (delay, 0.0f, (float) (size - 3));
        const auto whole = (int) d; const auto part = d - (float) whole;
        auto i = at - whole; if (i < 0) i += size;
        auto j = i - 1; if (j < 0) j += size;
        return data[(size_t) i] + part * (data[(size_t) j] - data[(size_t) i]);
    }

private:
    std::vector<float> data;
    int at = 0;
};

/** Deux copies de la voix, à peine désaccordées et en retard, une de chaque côté. */
class Twin
{
public:
    void prepare (double newRate) { rate = (float) newRate; line.prepare (0.08 * rate); low.set (Biquad::highPass (rate, 180)); reset(); }
    void reset() { line.reset(); low.reset(); phase = { 0, 0.37f }; }
    /** heard faux : la ligne et les phases avancent quand même, pour reprendre sans saut, mais rien n'est lu. */
    void process (float x, float* out, bool heard = true)
    {
        line.write ((float) low.process (x, 0));
        constexpr float base[] { 0.011f, 0.017f }, detune[] { 0.0052f, -0.0046f }; // environ 9 et 8 centièmes de demi-ton
        const auto window = 0.035f * rate;
        for (size_t v = 0; v < 2; ++v)
        {
            auto& p = phase[v];
            p -= detune[v] / window;
            p -= std::floor (p);
            if (! heard) { out[v] = 0; continue; }
            const auto q = p < 0.5f ? p + 0.5f : p - 0.5f;
            const auto fade = std::sin ((float) pi * p);
            const auto a = fade * fade;
            out[v] = a * line.read (base[v] * rate + p * window) + (1 - a) * line.read (base[v] * rate + q * window);
        }
    }

private:
    float rate = 44100;
    Line line;
    Biquad low;
    std::array<float, 2> phase {};
};
}
