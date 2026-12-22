#pragma once
#include <cmath>
#include <vector>

namespace limaille
{
/** FFT complexe simple précision, taille puissance de 2, parties réelles et imaginaires séparées. Sans mise à l'échelle. */
class Fft
{
public:
    explicit Fft (int size) : n (size), cosines ((size_t) size), sines ((size_t) size), order ((size_t) size)
    {
        for (int i = 0, j = 0; i < n; ++i) { order[(size_t) i] = j; auto bit = n >> 1; for (; bit > 0 && (j & bit); bit >>= 1) j ^= bit; j |= bit; }
        // Les facteurs de chaque étage à la suite : la boucle intérieure lit la mémoire dans l'ordre.
        for (int half = 1; half < n; half *= 2) for (int k = 0; k < half; ++k) { const auto a = 3.14159265358979 * k / half; cosines[(size_t) (half + k)] = (float) std::cos (a); sines[(size_t) (half + k)] = (float) std::sin (a); }
    }
    /** sign : -1 analyse, +1 synthèse. */
    void run (float* re, float* im, float sign) const
    {
        for (int i = 0; i < n; ++i) if (const auto j = order[(size_t) i]; i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
        for (int half = 1; half < n; half *= 2)
        {
            const auto* c = cosines.data() + half; const auto* s = sines.data() + half;
            for (int at = 0; at < n; at += 2 * half)
            {
                float *__restrict ar = re + at, *__restrict ai = im + at, *__restrict br = re + at + half, *__restrict bi = im + at + half;
                for (int k = 0; k < half; ++k)
                {
                    const auto wi = sign * s[k], x = br[k] * c[k] - bi[k] * wi, y = br[k] * wi + bi[k] * c[k];
                    br[k] = ar[k] - x; bi[k] = ai[k] - y; ar[k] += x; ai[k] += y;
                }
            }
        }
    }
private:
    int n; std::vector<float> cosines, sines; std::vector<int> order;
};
}
