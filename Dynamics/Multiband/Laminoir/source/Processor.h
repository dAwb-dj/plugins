#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PressEngine.h"
#include "Drive.h"
#include "Spectrum.h"
#include <atomic>

namespace laminoir
{
namespace id
{
inline constexpr auto depth = "depth", time = "time", input = "input", output = "output",
                      lowHz = "lowHz", highHz = "highHz", drive = "drive";
// Réglages par bande : préfixe + suffixe, par exemple « midUp ».
inline constexpr std::array<const char*, numBands> band { "low", "mid", "high" };
inline constexpr auto up = "Up", down = "Down", gain = "Gain", floor = "Floor", ceiling = "Ceiling";
inline juce::String of (int b, const char* suffix) { return juce::String (band[(size_t) b]) + suffix; }
}

class Processor final : public juce::AudioProcessor
{
public:
    Processor();

    void prepareToPlay (double sampleRate, int) override { engine.prepare (sampleRate); saturation.prepare (sampleRate); fresh = true; setLatencySamples (Drive::latency); }
    void releaseResources() override {}
    void reset() override { engine.reset(); saturation.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState state;

    // Lus par l'interface, écrits par le thread audio.
    struct Meter { std::atomic<float> levelDb { -120.0f }, gainDb { 0.0f }; };
    std::array<Meter, numBands> meters;
    SampleTrail inputTrail, outputTrail;
    std::atomic<float> inputPeak { 0.0f }, outputPeak { 0.0f }; // remis à zéro par l'interface à chaque lecture

    // Écoute d'une bande seule : choisie dans l'interface, volontairement absente des presets et du projet.
    std::array<std::atomic<bool>, numBands> solo {};

private:
    using Value = std::atomic<float>*;
    struct BandValues { Value up, down, gain, floor, ceiling; };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    Settings readSettings() const;

    Value depth, time, input, output, lowHz, highHz, drive;
    std::array<BandValues, numBands> bandValues;
    PressEngine engine;
    Drive saturation;
    bool fresh = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
}
