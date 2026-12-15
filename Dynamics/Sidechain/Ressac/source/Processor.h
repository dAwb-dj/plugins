#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "DuckEngine.h"
#include "ui/Style.h"
#include <atomic>

namespace ressac
{
namespace id
{
inline constexpr auto trigger = "trigger", curve = "curve", rate = "rate", length = "length", shift = "shift",
                      mix = "mix", bandOn = "bandOn", bandHz = "bandHz", threshold = "threshold", attack = "attack";
}

class Processor final : public juce::AudioProcessor
{
public:
    static constexpr bool isMidiVariant = JucePlugin_WantsMidiInput != 0;
    static constexpr int scopeSize = 256;

    Processor();

    void prepareToPlay (double sampleRate, int) override { engine.prepare (sampleRate); lastBin = -1; }
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return isMidiVariant; }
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
    std::array<std::atomic<float>, scopeSize> scope {};
    std::atomic<float> playhead { -1.0f };
    shared::style::Peak inputPeak, outputPeak;

private:
    static BusesProperties buses();
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    Settings readSettings() const;
    float value (const char* parameter) const { return state.getRawParameterValue (parameter)->load(); }
    void pushScope (float peak, float phase);

    DuckEngine engine;
    int lastBin = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
}
