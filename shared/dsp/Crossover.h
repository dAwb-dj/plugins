#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace shared
{
/** Linkwitz-Riley 24 dB/oct : low + high a une réponse en amplitude plate. */
class Crossover
{
public:
    struct Bands { float low, high; };

    void prepare (double newSampleRate) { sampleRate = newSampleRate; reset(); setFrequency (frequency); }
    void reset() { for (auto& s : states) s = {}; }

    void setFrequency (float hz)
    {
        frequency = hz;
        const auto f = std::min ((double) hz, sampleRate * 0.45);
        g = std::tan (3.14159265358979323846 * f / sampleRate);
        h = 1.0 / (1.0 + k * g + g * g);
    }

    Bands process (float input)
    {
        const auto first = tick (states[0], input);
        const auto low   = tick (states[1], first.low).low;
        const auto high  = tick (states[2], first.high).high;
        return { (float) low, (float) high };
    }

private:
    struct State { double s1 = 0, s2 = 0; };
    struct Out { double low, high; };

    Out tick (State& s, double x) const
    {
        const auto high = (x - (k + g) * s.s1 - s.s2) * h;
        const auto band = g * high + s.s1;
        const auto low  = g * band + s.s2;
        s.s1 = g * high + band;
        s.s2 = g * band + low;
        return { low, high };
    }

    static constexpr double k = 1.41421356237309504880;
    double sampleRate = 44100.0, g = 0, h = 0;
    float frequency = 200.0f;
    std::array<State, 3> states;
};
}
