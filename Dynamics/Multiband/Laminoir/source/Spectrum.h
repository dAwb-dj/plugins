#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

namespace laminoir
{
/** Derniers échantillons, écrits par le thread audio et relus par l'interface (une lecture à cheval est sans gravité). */
class SampleTrail
{
public:
    static constexpr int size = 8192;

    void push (float x)
    {
        const auto at = head.load (std::memory_order_relaxed);
        samples[(size_t) at].store (x, std::memory_order_relaxed);
        head.store ((at + 1) % size, std::memory_order_release);
    }

    void read (float* destination) const
    {
        const auto at = head.load (std::memory_order_acquire);
        for (int i = 0; i < size; ++i) destination[i] = samples[(size_t) ((at + i) % size)].load (std::memory_order_relaxed);
    }

private:
    std::array<std::atomic<float>, size> samples {};
    std::atomic<int> head { 0 };
};

/** Spectre lissé, en dB, sur des points répartis en octaves de 20 Hz à 20 kHz. */
class SpectrumAnalyser
{
public:
    static constexpr int points = 240;
    static constexpr float lowestHz = 20.0f, highestHz = 20000.0f, silenceDb = -100.0f;

    SpectrumAnalyser() { levels.fill (silenceDb); }

    static float frequency (int i) { return lowestHz * std::pow (highestHz / lowestHz, (float) i / (float) (points - 1)); }
    float operator[] (int i) const { return levels[(size_t) i]; }

    void update (const SampleTrail& trail, double sampleRate)
    {
        trail.read (work.data());
        // Silence (lecture arrêtée) : le spectre d'un signal nul est nul, inutile de le calculer.
        if (std::any_of (work.begin(), work.begin() + SampleTrail::size, [] (float x) { return std::abs (x) > 0.0f; }))
        {
            window.multiplyWithWindowingTable (work.data(), SampleTrail::size);
            fft.performFrequencyOnlyForwardTransform (work.data(), true);
        }
        else std::fill (work.begin(), work.end(), 0.0f);

        constexpr int bins = SampleTrail::size / 2;
        const auto perHz = (float) (SampleTrail::size / sampleRate);
        for (int i = 0; i < points; ++i)
        {
            const auto hz = frequency (i);
            // Moyenne sur un sixième d'octave, et pente de 4,5 dB par octave pour un affichage équilibré.
            const auto from = hz * 0.944f * perHz, to = juce::jmin (hz * 1.06f * perHz, (float) bins - 1.0f);
            float energy = 0; int count = 0;
            for (auto position = from; position <= to || count == 0; position += 1.0f, ++count)
            {
                const auto bin = juce::jlimit (0, bins - 2, (int) position);
                const auto mix = juce::jlimit (0.0f, 1.0f, position - (float) bin);
                const auto magnitude = work[(size_t) bin] + mix * (work[(size_t) bin + 1] - work[(size_t) bin]);
                energy += magnitude * magnitude;
            }
            const auto scale = 4.0f / (float) SampleTrail::size;
            const auto db = juce::jmax (silenceDb, juce::Decibels::gainToDecibels (std::sqrt (energy / (float) count) * scale, silenceDb)
                                                       + 4.5f * std::log2 (hz / 1000.0f));
            auto& shown = levels[(size_t) i];
            shown = db > shown ? shown + 0.6f * (db - shown) : shown + 0.16f * (db - shown);
        }
    }

private:
    juce::dsp::FFT fft { 13 };
    juce::dsp::WindowingFunction<float> window { (size_t) SampleTrail::size, juce::dsp::WindowingFunction<float>::hann, false };
    std::array<float, 2 * SampleTrail::size> work {};
    std::array<float, points> levels;
    static_assert (1 << 13 == SampleTrail::size);
};
}
