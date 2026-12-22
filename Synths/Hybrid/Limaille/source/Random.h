#pragma once
#include <cstdint>

namespace limaille
{
struct Random
{
    uint32_t s = 0x9e3779b9u;
    uint32_t bits() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float unit() { return (float) (bits() >> 8) / 16777216.0f; }
};
}
