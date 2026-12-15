#pragma once
#include <juce_dsp/juce_dsp.h>
#include <ui/Style.h>
#include "Processor.h"

namespace vernis
{
/** Couleurs d'un mode. Chaque mode a sa teinte dominante, du fond aux boutons. */
struct Palette
{
    juce::Colour lacquer, panel, seam, paper, moss, emerald, honey; // « emerald » : la teinte dominante du mode
    shared::style::Theme theme;

    static Palette make (juce::uint32 night, juce::uint32 card, juce::uint32 line, juce::uint32 text, juce::uint32 soft, juce::uint32 accent,
                         juce::uint32 top, juce::uint32 edge, juce::uint32 rim, juce::uint32 knobTop, juce::uint32 knobBottom)
    {
        const juce::Colour panel { card };
        return { juce::Colour (night), panel, juce::Colour (line), juce::Colour (text), juce::Colour (soft), juce::Colour (accent), juce::Colour (0xffffc878),
                 { juce::Colour (night), juce::Colour (top), panel.darker (0.25f), juce::Colour (edge), juce::Colour (line), juce::Colour (text), juce::Colour (soft),
                   juce::Colour (accent), juce::Colour (rim), juce::Colour (knobTop), juce::Colour (knobBottom) } };
    }
};

/** Dans l'ordre du paramètre « mode ». */
inline const std::array<Palette, numModes>& palettes()
{
    static const std::array<Palette, numModes> all {
        Palette::make (0xff060d0b, 0xff0f201b, 0xff25453b, 0xffeff8f3, 0xff98b9ad, 0xff4fe0a0, 0xff142c26, 0xff3c6b5c, 0xff4c7d6b, 0xff23433a, 0xff0b1512),  // Standard : émeraude
        Palette::make (0xff0d070f, 0xff1f1021, 0xff4a2546, 0xfffbf0f6, 0xffc6a3bc, 0xffff5fa8, 0xff2b1530, 0xff6e3a68, 0xff8a4f82, 0xff43213f, 0xff150a16)   // Pop : rose
    };
    return all;
}

/** La palette du mode choisi dans le plugin auquel appartient ce composant. */
inline const Palette& paletteOf (const juce::Component& c)
{
    auto* editor = dynamic_cast<const juce::AudioProcessorEditor*> (&c);
    if (editor == nullptr) editor = c.findParentComponentOfClass<juce::AudioProcessorEditor>();
    if (editor != nullptr) if (auto* p = dynamic_cast<const Processor*> (editor->getAudioProcessor())) return palettes()[(size_t) p->mode()];
    return palettes()[0];
}

using shared::style::font;
using shared::style::glow;

inline juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }
inline juce::String signedDb (float v) { return (v > 0.05f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; }

/** Courbe de l'égaliseur sur le spectre de sortie. Les quatre points se glissent : fréquence et gain. */
class EqView final : public juce::Component
{
public:
    explicit EqView (Processor&);
    void tick();
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    static constexpr int order = 12, size = 1 << order;
    static constexpr float rangeDb = 12;
    float toX (float hz) const { return (float) getWidth() * std::log (hz / 20.0f) / std::log (1000.0f); }
    float toHz (float x) const { return 20.0f * std::pow (1000.0f, x / (float) getWidth()); }
    float toY (float db) const { return (float) getHeight() * (0.5f - db / (2 * rangeDb)); }
    float toDb (float y) const { return (0.5f - y / (float) getHeight()) * 2 * rangeDb; }
    float value (const char* name) const { return processor.state.getRawParameterValue (name)->load(); }
    juce::Point<float> node (int b) const { return { toX (value (id::eqHz[b])), toY (value (id::eqDb[b])) }; }
    int nearest (juce::Point<float>) const;

    Processor& processor;
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> work;
    std::array<float, 160> spectrum;
    int hovered = -1, held = -1;
};

/** Réduction de gain du compresseur, sur un cadran à aiguille : au repos à droite, elle part vers la gauche. */
class NeedleView final : public juce::Component
{
public:
    void push (float db);
    void paint (juce::Graphics&) override;

private:
    static constexpr float depthDb = 20;
    float needle = 0, peak = 0;
};

/** Réduction de gain au fil du temps, tombant du haut. Une ou deux couches. */
class ReductionView final : public juce::Component
{
public:
    ReductionView (juce::String first, juce::String second = {}) : names { std::move (first), std::move (second) } {}
    void push (float first, float second = 0);
    void paint (juce::Graphics&) override;

private:
    static constexpr float depthDb = 12;
    std::array<juce::String, 2> names;
    std::array<std::array<float, 2>, 120> history {};
    std::array<float, 2> shown {};
    int head = 0;
};

/** Nuage stéréo : vertical pour le mono, de plus en plus large avec la stéréo. Barre de corrélation dessous. */
class StereoView final : public juce::Component
{
public:
    explicit StereoView (Processor& p) : processor (p) {}
    void tick();
    void paint (juce::Graphics&) override;

private:
    Processor& processor;
    float correlation = 1;
};

/** Courbe de l'EQ à lampe. Les trois points se glissent : fréquence et gain. La lueur suit la saturation. */
class TubeView final : public juce::Component
{
public:
    explicit TubeView (Processor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override { hovered = -1; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    static constexpr float rangeDb = 9;
    static constexpr const char* hz[] { id::weightHz, id::forwardHz, id::tubeAirHz };
    static constexpr const char* db[] { id::weight, id::forward, id::tubeAir };
    float value (const char* name) const { return processor.state.getRawParameterValue (name)->load(); }
    float toX (float f) const { return (float) getWidth() * std::log (f / 20.0f) / std::log (1000.0f); }
    float toHz (float x) const { return 20.0f * std::pow (1000.0f, x / (float) getWidth()); }
    float toY (float v) const { return (float) getHeight() * (0.56f - v / (2 * rangeDb)); }
    juce::Point<float> node (int) const;
    int nearest (juce::Point<float>) const;

    Processor& processor;
    int hovered = -1, held = -1;
    float startDb = 0, startHz = 0;
};

/** Volume intégré, échelle LUFS avec la cible à glisser, et mesures utiles. */
class LoudnessView final : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit LoudnessView (Processor& p) : processor (p) {}
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    static constexpr float low = -24, high = -4;
    juce::Rectangle<float> scale() const { return getLocalBounds().toFloat().withTop (112).withHeight (26); }
    float toX (float lufs) const { return juce::jmap (juce::jlimit (low, high, lufs), low, high, scale().getX(), scale().getRight()); }
    void drag (float x);

    Processor& processor;
    bool dragging = false;
};
}
