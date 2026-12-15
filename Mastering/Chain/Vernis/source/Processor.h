#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Assistant.h"
#include "Autopilot.h"
#include "MasterEngine.h"
#include "Parameters.h"
#include "Reference.h"

namespace vernis
{
enum class Listen { master, original, reference };

class Processor final : public juce::AudioProcessor
{
public:
    Processor();

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlockBypassed;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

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

    Settings readSettings() const;
    int mode() const { return juce::jlimit (0, numModes - 1, juce::roundToInt (state.getRawParameterValue (id::mode)->load())); }
    void loadReference (const juce::File&);

    /** Choix d'écoute, jamais sauvegardé et ignoré pendant un bounce : l'export contient toujours le master. */
    void setListen (Listen l) { if (l == Listen::reference) reference.restart(); listen = (int) l; }
    Listen getListen() const { return (Listen) listen.load(); }
    /** Baisse appliquée à une écoute pour que toutes aient le même volume perçu. */
    float matchDb (Listen) const;

    void resetMeasures() { before.requestReset(); after.requestReset(); peakReset = true; }

    juce::AudioProcessorValueTreeState state;
    Reference reference;
    Assistant assistant { state };
    Autopilot autopilot { state };
    void startAuto();

    // Lus par l'interface, écrits par le thread audio.
    LoudnessMeter before, after;
    std::atomic<float> truePeakDb { silence }, limiterAverage { 0 };
    std::atomic<float> glueDb { 0 }, clipDb { 0 }, limitDb { 0 }; // maximum depuis la dernière lecture
    std::atomic<bool> equalLoudness { false };

    static constexpr int scopeSize = 8192;
    std::array<std::array<std::atomic<float>, scopeSize>, 2> scope {};
    std::atomic<int> scopeAt { 0 };

private:
    using Value = std::atomic<float>*;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    Value input, eqOn, cut, glueOn, threshold, ratio, attack, release, glueStyle, tape, imageOn, mono, widthMid, widthHigh, open,
          tubeOn, dose, weight, weightHz, dip, forward, forwardHz, tubeAir, tubeAirHz, drive, clip, push, ceiling, limitRelease, target;
    std::array<Value, 4> eqHz, eqDb;

    MasterEngine engine;
    TruePeak outputPeak;
    std::vector<std::array<float, 2>> dry;
    juce::AudioBuffer<float> referenceBlock;
    std::array<Glide, 3> listenGains;
    std::atomic<int> listen { 0 };
    std::atomic<bool> peakReset { false };
    float highestPeak = 0, averageCoef = 0, averageLimit = 0;
    int dryAt = 0;
    bool wasPlaying = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
}
