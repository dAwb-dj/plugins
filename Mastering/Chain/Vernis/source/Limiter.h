#pragma once
#include "Oversampling.h"
#include <vector>

namespace vernis
{
/** Retour en deux temps : une crête isolée est vite oubliée, une réduction qui dure se relâche lentement. */
class Release
{
public:
    void prepare (double newRate) { rate = newRate; follow = coefficient (0.150, rate); setTime (0.1f); reset(); }
    void reset() { slow = env = 0; }
    void setTime (float seconds)
    {
        if (std::abs (seconds - time) < 1.0e-7f) return;
        time = seconds;
        quick = coefficient (seconds, rate); lazy = coefficient (seconds * 6.0, rate);
    }
    /** Réduction demandée en dB (positive), attaque en coefficient (0 : immédiate). */
    float process (float wanted, float attack)
    {
        slow = wanted + (wanted > slow ? follow : lazy) * (slow - wanted);
        if (wanted >= env) env = wanted + attack * (env - wanted);
        else { const auto base = std::max (wanted, std::min (slow * 0.7f, env)); env = base + quick * (env - base); }
        return env;
    }

private:
    double rate = 44100;
    float time = 0, quick = 0, lazy = 0, follow = 0, slow = 0, env = 0;
};

/** Limiteur de crêtes vraies avec anticipation, canaux liés. Le gain est toujours en place avant la crête. */
class Limiter
{
public:
    void prepare (double rate)
    {
        half = std::max (8, (int) std::lround (rate * 0.0012));
        look = 2 * half;                 // deux moyennes de half + 1 points
        hold = look + 3;                 // couvre aussi les échantillons voisins d'un sommet
        delay.assign ((size_t) latency(), {});
        first.prepare (half + 1); second.prepare (half + 1);
        queue.assign ((size_t) hold + 1, {});
        release.prepare (rate);
        reset();
    }

    int latency() const { return look + 1 + interpolatorDelay; }

    void reset()
    {
        for (auto& d : delay) d = {};
        peak.reset(); first.reset(); second.reset(); release.reset();
        at = 0; now = 0; head = tail = 0;
    }

    /** Traite une paire d'échantillons et renvoie la réduction en dB (positive). */
    float process (float* frame, float ceilingDb, float releaseSeconds)
    {
        release.setTime (releaseSeconds);
        const auto wanted = std::max (0.0f, toDb (peak.process (frame)) - ceilingDb + margin);
        const auto reduction = second.process (first.process (release.process (highest (wanted), 0.0f)));

        auto& slot = delay[(size_t) at];
        at = (at + 1) % (int) delay.size();
        const auto gain = reduction > 1.0e-6f ? toGain (-reduction) : 1.0f;
        const auto l = slot[0] * gain, r = slot[1] * gain;
        slot = { frame[0], frame[1] };
        frame[0] = l; frame[1] = r;
        return reduction;
    }

private:
    static constexpr float margin = 0.1f;

    struct Average
    {
        void prepare (int n) { values.assign ((size_t) n, 0.0f); reset(); }
        void reset() { std::fill (values.begin(), values.end(), 0.0f); sum = 0; at = 0; }
        float process (float x)
        {
            sum += (double) x - (double) values[(size_t) at];
            values[(size_t) at] = x;
            at = (at + 1) % (int) values.size();
            return std::max (0.0f, (float) (sum / (double) values.size()));
        }
        std::vector<float> values;
        double sum = 0;
        int at = 0;
    };

    // Maximum glissant sur hold échantillons, en temps constant.
    float highest (float x)
    {
        const auto size = (int) queue.size();
        while (head != tail && queue[(size_t) ((tail + size - 1) % size)].value <= x) tail = (tail + size - 1) % size;
        queue[(size_t) tail] = { x, now };
        tail = (tail + 1) % size;
        if (now - queue[(size_t) head].time >= hold) head = (head + 1) % size;
        ++now;
        return queue[(size_t) head].value;
    }

    struct Entry { float value = 0; long long time = 0; };
    std::vector<std::array<float, 2>> delay;
    std::vector<Entry> queue;
    TruePeak peak;
    Average first, second;
    Release release;
    int half = 0, look = 0, hold = 0, at = 0, head = 0, tail = 0;
    long long now = 0;
};
}
