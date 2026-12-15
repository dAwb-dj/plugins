#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Loudness.h"

namespace vernis
{
/** Règle l'entrée puis la poussée en écoutant le morceau, jusqu'à atteindre le volume visé.
    L'entrée est amenée au niveau pour lequel les presets sont faits, donc ils tombent juste sur tous les mix. */
class Assistant final : private juce::Timer
{
public:
    static constexpr float referenceInput = -18.0f; // LUFS

    explicit Assistant (juce::AudioProcessorValueTreeState& s) : state (s) {}
    ~Assistant() override { stopTimer(); }

    void prepare (double rate) { in.prepare (rate); out.prepare (rate); }
    void process (const float* before, const float* after)
    {
        if (! active.load (std::memory_order_relaxed)) return;
        in.process (before[0], before[1]);
        out.process (after[0], after[1]);
    }
    void noteLimiter (float averageDb) { limiterDb.store (averageDb, std::memory_order_relaxed); }

    void start();
    void cancel();
    bool running() const { return active.load(); }
    float progress() const;                 // 0..1
    juce::String message() const { return text; }
    void dismiss() { if (! running()) text.clear(); }
    /** Le résultat affiché ne vaut plus dès que la cible ou la poussée change. */
    void forgetIfChanged() { if (! running() && (std::abs (get ("push") - endPush) > 0.05f || std::abs (get ("target") - endTarget) > 0.05f)) text.clear(); }
    void tick();                            // appelé dix fois par seconde

private:
    void timerCallback() override { tick(); }
    void listen();
    void finish (const juce::String&);
    float get (const char*) const;
    void set (const char*, float);

    static constexpr float listenSeconds = 6.0f;
    static constexpr int maxPasses = 6;

    juce::AudioProcessorValueTreeState& state;
    LoudnessMeter in, out;
    std::atomic<bool> active { false };
    std::atomic<float> limiterDb { 0 };
    juce::String text;
    float endPush = 0, endTarget = 0;
    int pass = 0, settle = 0, waited = 0;
};
}
