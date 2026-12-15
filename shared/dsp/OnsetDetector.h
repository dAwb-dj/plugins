#pragma once
#include <algorithm>
#include <cmath>

namespace shared
{
/** Signale l'attaque d'un son percussif (un kick, typiquement), une fois par coup. */
class OnsetDetector
{
public:
    void prepare (double sampleRate)
    {
        fastRelease = coefficient (0.020, sampleRate);
        slowFollow  = coefficient (0.050, sampleRate);
        holdSamples = (int) (0.060 * sampleRate);
        reset();
    }

    void reset() { fast = slow = 0; hold = 0; armed = true; }

    bool process (float input, float threshold)
    {
        const auto level = std::abs (input);
        fast = level > fast ? level : level + fastRelease * (fast - level);
        slow = fast + slowFollow * (slow - fast);
        if (hold > 0) --hold;

        if (armed && hold == 0 && fast > threshold && fast > 1.7f * slow)
        {
            armed = false;
            hold = holdSamples;
            return true;
        }
        if (fast < 1.3f * slow || fast < 0.5f * threshold) armed = true;
        return false;
    }

private:
    static float coefficient (double seconds, double rate) { return (float) std::exp (-1.0 / (seconds * rate)); }
    float fast = 0, slow = 0, fastRelease = 0, slowFollow = 0;
    int hold = 0, holdSamples = 0;
    bool armed = true;
};
}
