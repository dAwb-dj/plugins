#pragma once
#include <juce_dsp/juce_dsp.h>
#include <ui/Style.h>
#include "Processor.h"

namespace luette
{
namespace colour
{
inline const juce::Colour night { 0xff0b070e }, panel { 0xff1a1220 }, seam { 0xff3d2c46 },
                          paper { 0xfff7eff4 }, mauve { 0xffb39fb9 }, rose { 0xffff7fa5 }, honey { 0xffffc878 };
}

using shared::style::font;
using shared::style::glow;
inline const shared::style::Theme theme { colour::night, juce::Colour (0xff231829), colour::panel.darker (0.25f), juce::Colour (0xff5a4265), colour::seam,
                                          colour::paper, colour::mauve, colour::rose, juce::Colour (0xff6d5577), juce::Colour (0xff3a2a43), juce::Colour (0xff150e1a) };
inline juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }

/** Courbe de tonalité sur le spectre de la voix. Les quatre points blancs se glissent : fréquence et gain, fixes.
    Le point jaune règle le dé-esseur ; la zone jaune montre en direct ce qu'il retire. Montre aussi le coupe-bas. */
class ToneView final : public juce::Component
{
public:
    explicit ToneView (Processor&);
    void tick (float sibReduction);
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hovered = -1; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    static constexpr int order = 12, size = 1 << order;
    static constexpr float rangeDb = 15, lowest = 40, octaves = 500; // de 40 Hz à 20 kHz
    float toX (float hz) const { return (float) getWidth() * std::log (hz / lowest) / std::log (octaves); }
    float toHz (float x) const { return lowest * std::pow (octaves, x / (float) getWidth()); }
    float toY (float db) const { return (float) getHeight() * (0.5f - db / (2 * rangeDb)); }
    float toDb (float y) const { return (0.5f - y / (float) getHeight()) * 2 * rangeDb; }
    float value (const char* name) const { return processor.state.getRawParameterValue (name)->load(); }
    static constexpr int sibNode = 4, nodes = 5;
    static const char* hzOf (int b) { return b == sibNode ? id::sibHz : id::eqHz[b]; }
    static const char* doseOf (int b) { return b == sibNode ? id::sib : id::eqDb[b]; }
    /** Le point jaune est posé au fond du creux, au plus fort du de-esser. */
    juce::Point<float> node (int b) const
    {
        const auto hz = value (hzOf (b));
        return { toX (hz), toY (b == sibNode ? juce::jmax (1.5f - rangeDb, curveDb (hz) - DeEsser::depth (value (id::sib))) : value (id::eqDb[b])) };
    }
    double rate() const { return processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000.0; }
    float curveDb (float hz) const;
    int nearest (juce::Point<float>) const;

    Processor& processor;
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> work;
    std::array<float, 150> spectrum;
    juce::int64 settingsKey() const;
    float sib = 0;
    int hovered = -1, held = -1;
    shared::style::Layer grid;
    shared::style::Layer curves; // la courbe et la limite du de-esser, refaites quand un réglage bouge
    juce::int64 shown = 0, curveKey = 0;
    std::vector<float> curveDbs, losses, hzs;
};

/** Niveau de la voix dans le temps : en couleur ce qui reste, en sombre ce que le nettoyage enlève. */
class VoiceView final : public juce::Component
{
public:
    explicit VoiceView (Processor& p) : processor (p) {}
    void push (float before, float after);
    void paint (juce::Graphics&) override;

private:
    shared::style::Layer backdrop; // le fond de l'écran, dessiné une fois
    static constexpr float floorDb = -80;
    Processor& processor;
    struct Step { float before = -100, after = -100; };
    std::array<Step, 60> history {};
    size_t head = 0;
    juce::int64 shown = 0;
};

/** Réduction de gain du compresseur, sur un cadran à aiguille : au repos à droite, elle part vers la gauche. */
class ReductionView final : public juce::Component
{
public:
    void push (float db);
    void paint (juce::Graphics&) override;

private:
    shared::style::Layer backdrop; // le fond de l'écran, dessiné une fois
    static constexpr float depthDb = 20;
    float needle = 0, peak = 0;
    juce::int64 shown = -1;
};

/** Ce que l'étage Éclat ajoute ou retire en direct : impact sur trois bandes, puis brillance et air. */
class ShineView final : public juce::Component
{
public:
    explicit ShineView (Processor& p) : processor (p) {}
    void tick();
    void paint (juce::Graphics&) override;

private:
    shared::style::Layer backdrop; // le fond de l'écran, dessiné une fois
    static constexpr float rangeDb = 15;
    Processor& processor;
    std::array<float, 5> shown {};
    juce::int64 drawn = -1;
};

/** Niveaux d'entrée et de sortie, avec la zone où la voix doit tomber pour que les presets sonnent juste. */
class LevelView final : public juce::Component
{
public:
    explicit LevelView (Processor& p) : processor (p) {}
    void tick();
    void paint (juce::Graphics&) override;

private:
    static constexpr float low = -42, high = -6;
    Processor& processor;
    std::array<float, 2> shown { silence, silence };
    juce::int64 drawn = -1;
};
}
