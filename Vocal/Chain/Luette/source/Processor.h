#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <dsp/Loudness.h>
#include "Assistant.h"
#include "Parameters.h"
#include "VoiceEngine.h"

namespace luette
{
class Processor final : public juce::AudioProcessor, private juce::Timer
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
    double getTailLengthSeconds() const override { return 0.1; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    Settings readSettings() const;
    /** Annonce à l'hôte le retard des réglages actuels : environ 3 ms, plus l'anticipation de la gate, plus 21 ms avec le débruitage. */
    void syncLatency();
    bool noiseKnown() const { return profile.known(); }
    /** Gain qui amène la voix d'origine au volume perçu de la voix traitée. */
    float matchDb() const;

    juce::AudioProcessorValueTreeState state;
    Assistant assistant { state };

    /** Écoute de la voix d'origine, à volume égal. Jamais sauvegardée, et ignorée pendant un bounce. */
    std::atomic<bool> original { false };
    /** N'entendre que ce que retirent le de-esser ou le débruitage. Jamais sauvegardé, et ignoré pendant un bounce. */
    std::atomic<bool> listenSib { false }, listenNoise { false };

    // Lus par l'interface, écrits par le thread audio.
    /** Tempo et signature lus dans l'hôte ; 0 tant qu'il n'en a donné aucun. */
    std::atomic<float> bpm { 0 };
    std::atomic<int> beatsPerBar { 4 }, beatUnit { 4 };
    LoudnessMeter before, after;
    std::atomic<float> sibDb { 0 }, peaksDb { 0 }, bodyDb { 0 }, voicePeak { 0 }, cleanPeak { 0 }; // maximum depuis la dernière lecture

    std::array<std::atomic<float>, 5> bandsDb {}; // gain de chaque bande : grave, médium, aigu, brillance, air

    static constexpr int scopeSize = 8192;
    std::array<std::array<std::atomic<float>, scopeSize>, 2> scope {};
    std::atomic<int> scopeAt { 0 };

private:
    using Value = std::atomic<float>*;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    Value gateLook, gateAttack, gateHold, gateRelease, gateHyst, peakRelease, parallel, ceiling;
    Value input, cleanOn, cut, gate, depth, denoise, sib, sibHz, compOn, comp, attack, compStyle, toneOn, warm, warmType,
          shineOn, impact, bright, air, twin, output;
    std::array<Value, 4> eqHz, eqDb;

    VoiceEngine engine;
    void timerCallback() override { syncLatency(); }
    void learn (const NoiseProfile&);

    NoiseProfile profile;                 // écrit par le thread de l'interface, sous profileLock
    juce::SpinLock profileLock;
    std::atomic<bool> profileChanged { false };
    std::vector<std::array<float, 2>> dry;
    Glide originalMix, originalGain;
    size_t dryAt = 0;
    bool wasPlaying = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
}
