#pragma once
#include <array>
#include <cmath>
#include <dsp/Simd.h>

namespace limaille
{
/** Coefficients d'un demi-bande elliptique à passe-tout, « count » en tout. La bande passante s'arrête à (0,25 - transition / 2) de la
    fréquence haute, et l'atténuation grandit avec le nombre de coefficients. */
template <int count> std::array<float, count> halfband (double transition)
{
    auto k = std::tan ((1 - transition * 2) * 0.78539816339744831); k *= k;
    const auto root = std::pow (1 - k * k, 0.25), e = 0.5 * (1 - root) / (1 + root), e4 = e * e * e * e, q = e * (1 + e4 * (2 + e4 * (15 + 150 * e4)));
    constexpr auto order = 2 * count + 1; constexpr double pi = 3.141592653589793;
    std::array<float, count> all;
    for (int i = 0; i < count; ++i)
    {
        auto above = 0.0, below = 0.0; const auto c = i + 1;
        for (int n = 0, sign = 1; n < 40; ++n, sign = -sign) above += sign * std::pow (q, n * (n + 1)) * std::sin ((2 * n + 1) * c * pi / order);
        for (int n = 1, sign = -1; n < 40; ++n, sign = -sign) below += sign * std::pow (q, n * n) * std::cos (2 * n * c * pi / order);
        const auto w = above * std::pow (q, 0.25) / (below + 0.5), w2 = w * w, x = std::sqrt ((1 - w2 * k) * (1 - w2 / k)) / (1 + w2);
        all[(size_t) i] = (float) ((1 - x) / (1 + x));
    }
    return all;
}

/** Divise la cadence d'un son stéréo par deux. Les deux canaux et les deux branches du filtre avancent ensemble dans un registre. */
template <int count> class Halver
{
public:
    /** À appeler une fois hors du thread audio, pour que les coefficients existent déjà. */
    static const std::array<float, count>& weights() { static const auto w = halfband<count> (count > 4 ? 0.05 : 0.25); return w; }
    void clear() { for (auto& v : in) v = {}; for (auto& v : out) v = {}; }
    /** Lit 2n échantillons, en écrit n. La sortie peut être l'entrée. */
    void run (const float* l, const float* r, int n, float* toL, float* toR)
    {
        using namespace shared::simd; const auto& w = weights(); f4 gain[count / 2]; for (int j = 0; j < count / 2; ++j) { const auto a = w[(size_t) (2 * j)], b = w[(size_t) (2 * j + 1)]; gain[j] = f4 { a, a, b, b }; }
        for (int s = 0; s < n; ++s)
        {
            f4 x { l[2 * s + 1], r[2 * s + 1], l[2 * s], r[2 * s] };
            for (int j = 0; j < count / 2; ++j) { const auto y = gain[j] * (x - out[j]) + in[j]; in[j] = x; out[j] = y; x = y; }
            toL[s] = 0.5f * (x.x + x.z); toR[s] = 0.5f * (x.y + x.w);
        }
    }
private:
    shared::simd::f4 in[count / 2] {}, out[count / 2] {};
};
}
