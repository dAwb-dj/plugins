#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace ressac
{
/** Une forme : le gain reste à zéro pendant `floor`, puis remonte à 1 selon `law`. */
enum class Law { power, sCurve, exponential, steps, doubleDip };

struct Curve
{
    const char* name;
    Law law;
    float floor;
    float amount;
};

inline constexpr std::array<Curve, 16> curves {{
    { "Droite",     Law::power,       0.00f, 1.0f  },
    { "Souple",     Law::power,       0.00f, 1.6f  },
    { "Creuse",     Law::power,       0.00f, 2.6f  },
    { "Profonde",   Law::power,       0.00f, 4.5f  },
    { "Vive",       Law::power,       0.00f, 0.6f  },
    { "Éclair",     Law::power,       0.00f, 0.35f },
    { "Vague",      Law::sCurve,      0.00f, 1.0f  },
    { "Houle",      Law::sCurve,      0.10f, 2.0f  },
    { "Lame",       Law::sCurve,      0.20f, 3.5f  },
    { "Rebond",     Law::exponential, 0.00f, 4.0f  },
    { "Ressort",    Law::exponential, 0.12f, 7.0f  },
    { "Pause",      Law::power,       0.25f, 1.0f  },
    { "Apnée",      Law::power,       0.45f, 1.3f  },
    { "Porte",      Law::power,       0.50f, 0.2f  },
    { "Escalier",   Law::steps,       0.00f, 4.0f  },
    { "Double",     Law::doubleDip,   0.00f, 1.4f  },
}};

/** Gain de la courbe pour x dans [0, 1]. Vaut 1 en fin de course. */
inline float curveGain (int index, float x)
{
    const auto& c = curves[(size_t) std::clamp (index, 0, (int) curves.size() - 1)];
    if (x >= 1.0f) return 1.0f;
    if (x <= c.floor) return 0.0f;
    const auto t = (x - c.floor) / (1.0f - c.floor);

    switch (c.law)
    {
        case Law::power:       return std::pow (t, c.amount);
        case Law::sCurve:
        {
            const auto p = c.amount + 1.0f;
            const auto a = std::pow (t, p), b = std::pow (1.0f - t, p);
            return a / (a + b);
        }
        case Law::exponential: return (1.0f - std::exp (-c.amount * t)) / (1.0f - std::exp (-c.amount));
        case Law::steps:       return std::floor (t * c.amount) / (c.amount - 1.0f);
        case Law::doubleDip:
        {
            const auto local = t < 0.35f ? t / 0.35f : (t - 0.35f) / 0.65f;
            return std::pow (local, c.amount);
        }
    }
    return 1.0f;
}
}
