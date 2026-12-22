#pragma once
#include <cmath>
#include <cstdint>

/** Registres de 2 et 4 valeurs (extensions vectorielles de clang : NEON et SSE sans code séparé). */
namespace shared::simd
{
using f2 = float __attribute__ ((ext_vector_type (2)));
using f4 = float __attribute__ ((ext_vector_type (4)));
using i4 = int32_t __attribute__ ((ext_vector_type (4)));
using u4 = uint32_t __attribute__ ((ext_vector_type (4)));

inline f4 toFloat (i4 v) { return __builtin_convertvector (v, f4); }
inline i4 toInt (f4 v) { return __builtin_convertvector (v, i4); } // tronque vers zéro
inline f4 pick (i4 mask, f4 yes, f4 no) { return (f4) (((i4) yes & mask) | ((i4) no & ~mask)); }
inline f4 floorOf (f4 v) { const auto t = toFloat (toInt (v)); return t - pick (t > v, f4 (1.0f), f4 (0.0f)); }
inline f4 fraction (f4 v) { return v - floorOf (v); }
inline f4 minOf (f4 a, f4 b) { return pick (a < b, a, b); }
inline f4 maxOf (f4 a, f4 b) { return pick (a > b, a, b); }
inline f4 absOf (f4 v) { return (f4) ((i4) v & i4 (0x7fffffff)); }
inline float sum (f4 v) { return (v.x + v.y) + (v.z + v.w); }

/** Phase sur 32 bits vers 0..1. */
inline f4 unit (u4 phase) { return toFloat ((i4) (phase >> u4 (8))) * f4 (1.0f / 16777216.0f); }
/** Fraction de cycle 0..1 vers une phase sur 32 bits. */
inline u4 cycles (f4 v) { return (u4) toInt (v * f4 (2147483648.0f)) << u4 (1); }

/** Saturation douce, proche de tanh, bornée à +-1. */
inline f2 soften (f2 x)
{
    x.x = x.x > 3 ? 3 : x.x < -3 ? -3 : x.x;
    x.y = x.y > 3 ? 3 : x.y < -3 ? -3 : x.y;
    const auto q = x * x;
    return x * (f2 (27.0f) + q) / (f2 (27.0f) + f2 (9.0f) * q);
}
}
