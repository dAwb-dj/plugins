#pragma once
#include "Curves.h"
#include "dsp/Crossover.h"
#include "dsp/OnsetDetector.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace ressac
{
enum class Trigger { sync, midi, audio };

struct Settings
{
    Trigger trigger = Trigger::sync;
    int     curve = 0;
    double  cycleBeats = 1.0;    // durée d'un cycle, en noires
    float   length = 1.0f;       // part du cycle occupée par la courbe
    float   shift = 0.0f;        // décalage du cycle (mode Sync), en part de cycle
    float   mix = 1.0f;
    bool    lowBandOnly = false;
    float   bandHz = 150.0f;
    double  attack = 0.010;      // durée de la descente, en secondes
    float   threshold = 0.1f;    // seuil linéaire (mode Audio)
};

struct Transport
{
    bool   playing = false;
    double bpm = 120.0;
    double ppq = 0.0;            // position en noires au début du bloc
};

/** Moteur complet, sans dépendance à JUCE pour rester testable seul. */
class DuckEngine
{
public:
    static constexpr int maxChannels = 2;

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        levelRelease = coefficient (0.020);
        paramSmoothing = coefficient (0.020);
        for (auto& c : crossovers) c.prepare (sampleRate);
        detector.prepare (sampleRate);
        reset();
    }

    void reset()
    {
        for (auto& c : crossovers) c.reset();
        detector.reset();
        stages.fill (1.0f);
        inputLevel = 0.0f;
        wasPlaying = false;
        elapsedBeats = idle;
        primed = false;
    }

    void beginBlock (const Settings& s, const Transport& t)
    {
        if (s.trigger != settings.trigger) { elapsedBeats = idle; detector.reset(); }
        if (! primed || std::abs (s.bandHz - settings.bandHz) > 0.01f)
            for (auto& c : crossovers) c.setFrequency (s.bandHz);

        const auto expectedBeat = beat;
        settings = s;
        gainSmoothing = coefficient (s.attack / 10.0);
        transport = t;
        beatsPerSample = t.bpm / (60.0 * sampleRate);
        beat = t.ppq;

        // Départ ou saut de lecture : voir processFrame.
        if (s.trigger == Trigger::sync && t.playing && (! wasPlaying || std::abs (t.ppq - expectedBeat) > 0.01))
            startPending = true;
        wasPlaying = t.playing;

        if (! primed) { mix = s.mix; band = s.lowBandOnly ? 1.0f : 0.0f; primed = true; }
    }

    /** Relance la courbe (note MIDI). Sans effet en mode Sync. */
    void trigger() { if (settings.trigger != Trigger::sync) elapsedBeats = 0.0; }

    /** Traite un échantillon par canal, sur place. */
    void processFrame (float* frame, int numChannels, float sidechain)
    {
        if (settings.trigger == Trigger::audio && detector.process (sidechain, settings.threshold))
            trigger();

        phase = currentPhase();

        // Si la lecture démarre dans le silence, la courbe est déjà en place pour la première note.
        if (startPending)
        {
            float first = 0.0f;
            for (int c = 0; c < numChannels; ++c) first = std::max (first, std::abs (frame[c]));
            if (inputLevel < 0.001f || first < 0.001f) stages.fill (gainAt (phase));
            startPending = false;
        }

        // Anti-clic : trois filtres en cascade, soit une descente en S de la durée « attaque ».
        auto gain = targetGain();
        for (auto& stage : stages) gain = stage = gain + gainSmoothing * (stage - gain);

        mix  = settings.mix + paramSmoothing * (mix - settings.mix);
        const auto bandTarget = settings.lowBandOnly ? 1.0f : 0.0f;
        band = bandTarget + paramSmoothing * (band - bandTarget);
        const auto g = 1.0f - mix * (1.0f - gain);

        for (int c = 0; c < std::min (numChannels, maxChannels); ++c)
        {
            const auto x = frame[c];
            inputLevel = std::max (inputLevel, std::abs (x));
            const auto split = crossovers[(size_t) c].process (x);
            const auto full = x * g;
            const auto lows = split.low * g + split.high;
            frame[c] = full + band * (lows - full);
        }

        inputLevel *= levelRelease;
        beat += beatsPerSample;
        if (elapsedBeats < idle) elapsedBeats += beatsPerSample;
    }

    /** Position dans le cycle, dans [0, 1[, ou -1 au repos. */
    float getPhase() const { return phase; }

private:
    /** En Sync, le prochain cycle est connu : la descente se termine juste avant lui,
        pour que l'attaque d'une note jouée pile sur le temps ne passe pas. */
    float targetGain() const
    {
        if (settings.trigger == Trigger::sync && transport.playing)
        {
            const auto ahead = (settings.attack + safety) * transport.bpm / 60.0;
            if (std::floor (cyclePosition (ahead)) > std::floor (cyclePosition (0.0))) return gainAt (0.0f);
        }
        return gainAt (currentPhase());
    }

    double cyclePosition (double aheadBeats) const { return (beat + aheadBeats) / settings.cycleBeats - settings.shift; }

    float gainAt (float p) const { return p < 0.0f ? 1.0f : curveGain (settings.curve, p / settings.length); }

    float currentPhase() const
    {
        if (settings.trigger == Trigger::sync)
        {
            if (! transport.playing) return -1.0f;
            const auto p = cyclePosition (0.0);
            return std::min ((float) (p - std::floor (p)), 0.999999f);
        }
        return elapsedBeats < settings.cycleBeats ? (float) (elapsedBeats / settings.cycleBeats) : -1.0f;
    }

    float coefficient (double seconds) const { return (float) std::exp (-1.0 / (seconds * sampleRate)); }

    static constexpr double idle = 1.0e6;
    static constexpr double safety = 0.002;
    double sampleRate = 44100.0, beatsPerSample = 0, beat = 0, elapsedBeats = idle;
    float inputLevel = 0, levelRelease = 0, mix = 1, band = 0, phase = -1, gainSmoothing = 0, paramSmoothing = 0;
    bool primed = false, wasPlaying = false, startPending = false;
    std::array<float, 3> stages { 1.0f, 1.0f, 1.0f };
    Settings settings;
    Transport transport;
    std::array<shared::Crossover, maxChannels> crossovers;
    shared::OnsetDetector detector;
};
}
