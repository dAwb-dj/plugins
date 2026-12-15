#pragma once
#include <dsp/Crossover.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace laminoir
{
inline constexpr int numBands = 3, maxChannels = 2;

struct BandSettings
{
    float up = 1, down = 1;                // 0..1
    float gainDb = 0;
    float floorDb = -41, ceilingDb = -34;  // seuils : remonte dessous, écrase dessus
};

struct Settings
{
    float depth = 1, time = 1, inputDb = 0, outputDb = 0;
    float lowHz = 90, highHz = 2500;
    std::array<BandSettings, numBands> bands;
    std::array<bool, numBands> solo {}; // si une bande est en solo, les autres se taisent
};

/** Caractère propre à chaque bande, dans l'ordre graves, médiums, aigus. Durées en secondes ;
    « yield » est le temps mis par la remontée pour céder quand un son fort arrive. */
struct Voicing { float attack, release, yield, detector, makeupDb; };
inline constexpr std::array<Voicing, numBands> voicings {{
    { 0.020f, 0.120f, 0.004f, 0.008f, 10.0f },
    { 0.010f, 0.100f, 0.002f, 0.004f,  6.0f },
    { 0.004f, 0.060f, 0.001f, 0.002f, 10.0f } }};

/** Gains en dB d'une bande : remontée (positif) et écrasement (négatif), hors compensation. */
struct Press { float lift = 0, crush = 0; };

inline Press pressFor (float levelDb, const BandSettings& b, float depth)
{
    constexpr float upSlope = 1.0f - 1.0f / 4.0f, downSlope = 1.0f - 1.0f / 50.0f;
    const auto ceiling = std::max (b.ceilingDb, b.floorDb);
    Press p;
    if (levelDb > ceiling) p.crush = -depth * b.down * downSlope * (levelDb - ceiling);
    if (levelDb < b.floorDb)
    {
        // Sous -70 dB la remontée s'efface : on ne gonfle pas le souffle des silences.
        const auto fade = std::clamp ((levelDb + 90.0f) / 20.0f, 0.0f, 1.0f);
        p.lift = depth * b.up * upSlope * (b.floorDb - levelDb) * fade;
    }
    return p;
}

/** Niveau rendu pour compenser l'écrasement. */
inline float makeup (const BandSettings& b, const Voicing& v, float depth) { return depth * b.down * v.makeupDb; }

/** Gain total en dB d'une bande dont le niveau RMS est levelDb, une fois le régime établi. */
inline float staticGain (float levelDb, const BandSettings& b, const Voicing& v, float depth)
{
    const auto p = pressFor (levelDb, b, depth);
    return p.lift + p.crush + makeup (b, v, depth);
}

/** Compresseur 3 bandes vers le haut et vers le bas, canaux liés, sans latence. */
class PressEngine
{
public:
    struct Meter { float levelDb = -120, gainDb = 0; };

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        for (auto& c : channels) { c.low.prepare (sampleRate); c.high.prepare (sampleRate); c.align.prepare (sampleRate); }
        for (size_t b = 0; b < numBands; ++b) detector[b] = coefficient (voicings[b].detector);
        glide = coefficient (0.020f);
        lowHz = highHz = 0;
        reset();
    }

    void reset()
    {
        for (auto& c : channels) { c.low.reset(); c.high.reset(); c.align.reset(); }
        power = {};
        snap = true;
    }

    void beginBlock (const Settings& s)
    {
        settings = s;
        if (std::abs (s.lowHz - lowHz) > 0.01f)
        {
            lowHz = s.lowHz;
            for (auto& c : channels) c.low.setFrequency (lowHz);
        }
        if (std::abs (s.highHz - highHz) > 0.01f)
        {
            highHz = s.highHz;
            for (auto& c : channels) { c.high.setFrequency (highHz); c.align.setFrequency (highHz); }
        }
        const auto anySolo = s.solo[0] || s.solo[1] || s.solo[2];
        for (size_t b = 0; b < numBands; ++b)
        {
            attack[b]  = coefficient (voicings[b].attack * s.time);
            release[b] = coefficient (voicings[b].release * s.time);
            yield[b]   = coefficient (voicings[b].yield * s.time);
            makeupDb[b] = makeup (s.bands[b], voicings[b], s.depth);
            trimTarget[b] = anySolo && ! s.solo[b] ? 0.0f : toGain (s.bands[b].gainDb + s.outputDb);
        }
        inputTarget = toGain (s.inputDb);
        if (snap)
        {
            input = inputTarget;
            trim = trimTarget;
            press = {};
            steadyDb = makeupDb;
            snap = false;
        }
    }

    void processFrame (float* frame, int numChannels)
    {
        input = inputTarget + glide * (input - inputTarget);

        std::array<std::array<float, numBands>, maxChannels> split {};
        for (int c = 0; c < numChannels; ++c)
        {
            auto& f = channels[(size_t) c];
            const auto first  = f.low.process (frame[c] * input);
            const auto second = f.high.process (first.high);
            const auto phase  = f.align.process (first.low); // même rotation de phase que les deux autres bandes
            split[(size_t) c] = { phase.low + phase.high, second.low, second.high };
            frame[c] = 0;
        }

        for (size_t b = 0; b < numBands; ++b)
        {
            float energy = 0;
            for (int c = 0; c < numChannels; ++c) energy = std::max (energy, split[(size_t) c][b] * split[(size_t) c][b]);
            power[b] = energy + detector[b] * (power[b] - energy);
            level[b] = 10.0f * std::log10 (power[b] + 1.0e-12f);

            const auto target = pressFor (level[b], settings.bands[b], settings.depth);
            auto& p = press[b];
            p.lift  = target.lift  + (target.lift  < p.lift  ? yield[b]  : release[b]) * (p.lift  - target.lift);
            p.crush = target.crush + (target.crush < p.crush ? attack[b] : release[b]) * (p.crush - target.crush);
            steadyDb[b] = makeupDb[b] + glide * (steadyDb[b] - makeupDb[b]);
            gainDb[b] = p.lift + p.crush + steadyDb[b];
            trim[b] = trimTarget[b] + glide * (trim[b] - trimTarget[b]);

            const auto gain = toGain (gainDb[b]) * trim[b];
            for (int c = 0; c < numChannels; ++c) frame[c] += split[(size_t) c][b] * gain;
        }
    }

    Meter getMeter (int band) const { return { level[(size_t) band], gainDb[(size_t) band] }; }

private:
    struct Filters { shared::Crossover low, high, align; };

    static float toGain (float db) { return std::exp (db * 0.11512925465f); }
    float coefficient (float seconds) const { return (float) std::exp (-1.0 / (seconds * sampleRate)); }

    double sampleRate = 44100.0;
    Settings settings;
    std::array<Filters, maxChannels> channels;
    std::array<Press, numBands> press;
    std::array<float, numBands> yield {}, makeupDb {}, steadyDb {};
    std::array<float, numBands> power {}, level {}, gainDb {}, trim {}, trimTarget {}, detector {}, attack {}, release {};
    float input = 1, inputTarget = 1, glide = 0, lowHz = 0, highHz = 0;
    bool snap = true;
};
}
