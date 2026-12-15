#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Portrait.h"
#include <memory>

namespace vernis
{
/** Morceau de référence : chargé et mesuré en arrière-plan, puis joué en boucle à partir de son passage le plus fort. */
class Reference
{
public:
    ~Reference() { ++latest; }

    struct Info { juce::String name, problem; float lufs = silence, peakDb = silence; bool loading = false; Portrait portrait; };

    void setRate (double);
    void load (const juce::File&);
    void clear();
    Info info() const;
    juce::File file() const;

    // Thread audio
    void restart() { wantsRestart.store (true); }
    float lufs() const { return currentLufs.load (std::memory_order_relaxed); }
    /** Remplit la paire de canaux ; silence si rien n'est prêt. */
    void read (float* left, float* right, int samples);

private:
    struct Track { juce::AudioBuffer<float> audio; int loudest = 0; };
    void loadNow (juce::File, double rate, int ticket);

    mutable juce::CriticalSection infoLock;
    Info details;
    juce::File source;
    juce::SpinLock trackLock;
    std::unique_ptr<Track> track;
    std::atomic<float> currentLufs { silence };
    std::atomic<bool> wantsRestart { false };
    std::atomic<int> latest { 0 };
    int position = 0;
    double rate = 0;
    juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (1) }; // détruit en premier
};
}
