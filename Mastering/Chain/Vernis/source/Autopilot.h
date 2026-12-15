#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "AutoMaster.h"

namespace vernis
{
/** Garde les passages les plus forts entendus, par tranches de deux secondes. Mémoire fixe, sans allocation en lecture. */
class Capture
{
public:
    static constexpr int kept = 10;
    static constexpr float chunkSeconds = 2.0f;

    void start (double);                    // hors thread audio
    void stop();
    void process (const float* left, const float* right, int samples);
    int heard() const { return heardChunks.load(); }
    float progress() const { return juce::jmin (1.0f, ((float) heardChunks.load() + partial.load()) / (float) kept); }
    /** Volume moyen des tranches gardées. */
    float loudness() const { return keptLufs.load(); }
    Excerpt excerpt();

private:
    struct Chunk { std::vector<float> left, right; double energy = 0; int order = 0; };
    void closeChunk();

    juce::SpinLock lock;
    std::array<Chunk, kept + 1> chunks;     // une tranche de plus, toujours en cours d'écriture
    KWeighting weighting;
    double rate = 48000, energy = 0;
    int writing = 0, at = 0, count = 0;
    bool active = false;
    std::atomic<int> heardChunks { 0 };
    std::atomic<float> partial { 0 }, keptLufs { silence };
};

/** Réglage automatique : attend la lecture, écoute, règle toute la chaîne, puis suit le morceau.
    Si un passage nettement plus fort arrive, il recommence ; il s'arrête avec la lecture ou dès qu'on touche un réglage. */
class Autopilot final : private juce::Timer
{
public:
    explicit Autopilot (juce::AudioProcessorValueTreeState& s) : state (s) {}
    ~Autopilot() override { stopTimer(); halt = true; }

    // Thread audio
    void process (const float* left, const float* right, int samples, bool isPlaying)
    {
        ++blocks;
        playing.store (isPlaying, std::memory_order_relaxed);
        if (isPlaying) capture.process (left, right, samples);
    }

    void start (double rate, std::function<Settings()> settings, std::function<Portrait()> reference, std::function<void()> whenApplied);
    void stop();
    void rateChanged() { if (phase != Phase::idle) stop(); }
    bool running() const { return phase != Phase::idle; }
    /** Vrai une fois les réglages posés, pendant que le morceau continue d'être surveillé. */
    bool following() const { return phase == Phase::following; }
    float progress() const { return phase == Phase::listening ? 0.9f * capture.progress() : phase == Phase::solving ? 0.95f : 0.0f; }
    juce::String message() const { return text; }
    void dismiss() { if (! running()) text.clear(); }

    bool canUndo() const { return ! previous.empty(); }
    void undo();
    void tick();                            // appelé dix fois par seconde

private:
    enum class Phase { idle, listening, solving, following };
    void timerCallback() override { tick(); }
    void solve();
    void apply (const Verdict&);
    void finish (const juce::String&);
    bool touched() const;
    std::vector<float> values() const;
    void set (const char*, float);

    static constexpr int fewestChunks = 4;
    juce::AudioProcessorValueTreeState& state;
    Capture capture;
    std::function<Settings()> readSettings;
    std::function<Portrait()> readReference;
    std::function<void()> onApply;
    Phase phase = Phase::idle;
    juce::String text;
    std::vector<float> previous, applied;
    TubeSettings character;                 // la lampe choisie par le preset, avant tout allègement
    float solvedLoudness = silence;
    int lastBlocks = 0, still = 0;
    bool wasPlaying = false, ended = false, solvedOnce = false;
    std::atomic<int> blocks { 0 };
    std::atomic<bool> playing { false }, halt { false }, ready { false };
    Verdict verdict;                        // écrit par le calcul, lu une fois « ready »
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (1) }; // détruit en premier
};
}
