#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace shared
{
inline constexpr double pi = 3.14159265358979323846;

inline float toGain (float db) { return std::exp (db * 0.11512925465f); }
inline float toDb (float gain) { return 20.0f * std::log10 (gain + 1.0e-9f); }
inline float coefficient (double seconds, double rate) { return (float) std::exp (-1.0 / (seconds * rate)); }

/** Valeur qui rejoint sa cible en douceur, et s'y pose exactement. */
struct Glide
{
    float value = 0, target = 0, coef = 0;
    void prepare (double rate, double seconds = 0.020) { coef = coefficient (seconds, rate); }
    void snap() { value = target; }
    bool moving() const { return std::abs (value - target) > 0; }
    float next()
    {
        if (! moving()) return value;
        value = target + coef * (value - target);
        if (std::abs (value - target) < 1.0e-5f) value = target;
        return value;
    }
};

/** Filtre du second ordre, formules RBJ. Un état par canal. */
class Biquad
{
public:
    struct Coefs { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

    static Coefs lowShelf (double rate, double hz, double db)  { return shelf (rate, hz, db, 1.0); }
    static Coefs highShelf (double rate, double hz, double db) { return shelf (rate, hz, db, -1.0); }

    static Coefs bell (double rate, double hz, double db, double q)
    {
        const auto w = angle (rate, hz), a = std::pow (10.0, db / 40.0), alpha = std::sin (w) / (2 * q), c = -2 * std::cos (w);
        return normalise (1 + alpha * a, c, 1 - alpha * a, 1 + alpha / a, c, 1 - alpha / a);
    }

    static Coefs highPass (double rate, double hz, double q = 0.70710678)
    {
        const auto w = angle (rate, hz), c = std::cos (w), alpha = std::sin (w) / (2 * q);
        return normalise ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + alpha, -2 * c, 1 - alpha);
    }

    static Coefs lowPass (double rate, double hz, double q = 0.70710678)
    {
        const auto w = angle (rate, hz), c = std::cos (w), alpha = std::sin (w) / (2 * q);
        return normalise ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + alpha, -2 * c, 1 - alpha);
    }

    static double responseDb (const Coefs& k, double rate, double hz)
    {
        const auto w = 2 * pi * hz / rate, c1 = std::cos (w), s1 = std::sin (w), c2 = std::cos (2 * w), s2 = std::sin (2 * w);
        const auto nr = k.b0 + k.b1 * c1 + k.b2 * c2, ni = k.b1 * s1 + k.b2 * s2;
        const auto dr = 1 + k.a1 * c1 + k.a2 * c2, di = k.a1 * s1 + k.a2 * s2;
        return 10 * std::log10 ((nr * nr + ni * ni) / (dr * dr + di * di) + 1.0e-20);
    }

    void set (const Coefs& c) { k = c; }
    void reset() { states = {}; }
    double process (double x, int channel)
    {
        auto& s = states[(size_t) channel];
        const auto y = k.b0 * x + s[0];
        s[0] = k.b1 * x - k.a1 * y + s[1];
        s[1] = k.b2 * x - k.a2 * y;
        return y;
    }

private:
    static double angle (double rate, double hz) { return 2 * pi * std::min (hz, rate * 0.47) / rate; }
    static Coefs normalise (double b0, double b1, double b2, double a0, double a1, double a2)
    { return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 }; }

    // sign = 1 : plateau grave, -1 : plateau aigu.
    static Coefs shelf (double rate, double hz, double db, double sign)
    {
        const auto w = angle (rate, hz), a = std::pow (10.0, db / 40.0), c = sign * std::cos (w), r = 2 * std::sqrt (a) * std::sin (w) * 0.70710678;
        return normalise (a * ((a + 1) - (a - 1) * c + r), sign * 2 * a * ((a - 1) - (a + 1) * c), a * ((a + 1) - (a - 1) * c - r),
                          (a + 1) + (a - 1) * c + r, sign * -2 * ((a - 1) + (a + 1) * c), (a + 1) + (a - 1) * c - r);
    }

    Coefs k;
    std::array<std::array<double, 2>, 2> states {};
};
}
