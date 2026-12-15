#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "VoiceAnalysis.h"

namespace luette
{
/** Écoute quelques phrases, puis règle ce qui dépend de la voix et du micro : entrée, coupe-bas, hauteur des sifflantes,
    gate et débruitage. Les presets ne touchent jamais à ces réglages.
    En mode auto, règle aussi la tonalité, la compression et le de-ess. La couleur reste au choix. */
class Assistant final : private juce::Timer
{
public:
    explicit Assistant (juce::AudioProcessorValueTreeState& s) : state (s) {}
    ~Assistant() override { stopTimer(); }

    void prepare (double newRate);
    void process (float voice); // thread audio, avant tout traitement

    enum class Goal { fit, mix };
    void start (Goal);
    Goal goal() const { return wanted; }
    void cancel();
    bool running() const { return active.load(); }
    float progress() const { return running() ? juce::jlimit (0.0f, 1.0f, voicedSeconds.load() / wantedSeconds) : 0.0f; }
    juce::String message() const { return text; }
    /** Le résultat affiché ne vaut plus dès qu'un des réglages change. */
    void forgetIfChanged();
    /** Appelé avec la couleur du bruit de fond quand une pause a permis de l'apprendre. */
    std::function<void (const NoiseProfile&)> onNoise;
    void tick(); // appelé dix fois par seconde

private:
    static constexpr float wantedSeconds = 8, longestSeconds = 25;
    void timerCallback() override { tick(); }
    void finish (const juce::String&);
    std::vector<float> current() const;
    void set (const char* name, float value);

    juce::AudioProcessorValueTreeState& state;
    std::vector<float> take;
    double rate = 44100;
    std::atomic<size_t> length { 0 };
    std::atomic<bool> active { false };
    std::atomic<float> voicedSeconds { 0 };
    float power = 0, loudest = 0, coef = 0;
    juce::String text;
    std::vector<float> found;
    Goal wanted = Goal::fit;
    int waited = 0;
};
}
