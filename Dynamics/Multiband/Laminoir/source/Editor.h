#pragma once
#include "Processor.h"
#include "Presets.h"
#include "Spectrum.h"
#include <ui/Zoom.h>

namespace laminoir
{
// Métal chauffé : l'ambre domine, et chaque bande est à sa température, du rouge au jaune pâle.
inline const std::array<juce::Colour, numBands> bandColours { juce::Colour (0xffff6540), juce::Colour (0xffffae3b), juce::Colour (0xffffe7a3) };

inline shared::style::Theme makeTheme (juce::Colour accent)
{
    using C = juce::Colour;
    return { C (0xff0c0806), C (0xff2a1e15), C (0xff17100b), C (0xff6b4e30), C (0xff48341f),
             C (0xfffaf3ea), C (0xffb9a48e), accent,
             C (0xff7d6248), C (0xff423123), C (0xff17100a) };
}
inline const auto theme = makeTheme (bandColours[1]);

/** Spectre découpé en trois bandes. Les deux séparations se glissent ; double-clic sur une fréquence pour la taper. */
class SpectrumView final : public juce::Component
{
public:
    explicit SpectrumView (Processor&);
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override { placeTags(); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    float toX (float hz) const;

private:
    struct Split
    {
        juce::RangedAudioParameter& parameter;
        juce::Label tag;
        float hz = 0;
    };

    float toHz (float x) const;
    float gainAt (float hz) const;
    juce::Rectangle<float> plot() const { return getLocalBounds().toFloat().withTrimmedTop (40.0f).withTrimmedBottom (22.0f); }
    int splitAt (juce::Point<float>) const;
    void placeTags();
    juce::ColourGradient bandGradient (float alpha) const;

    Processor& processor;
    SpectrumAnalyser before, after;
    std::array<Split, 2> splits;
    std::array<float, numBands> gains {};
    int hovered = -1, held = -1;
    shared::style::Layer grid;
    juce::int64 shown = 0;
};

/** Niveau de la bande, avec le plancher et le plafond à glisser. */
class BandLevel final : public juce::Component
{
public:
    BandLevel (Processor&, int band);
    void tick();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    static constexpr float bottomDb = -80.0f;
    juce::Rectangle<float> bar() const { return getLocalBounds().toFloat().reduced (12.0f, 0.0f).withTrimmedTop (9.0f).withHeight (16.0f); }
    float toX (float db) const;
    float value (const juce::RangedAudioParameter& p) const { return p.convertFrom0to1 (p.getValue()); }

    Processor& processor;
    const int band;
    juce::RangedAudioParameter &floor, &ceiling;
    juce::RangedAudioParameter* held = nullptr;
    float level = -120, result = -120;
    juce::int64 shown = 0;
    shared::style::Layer back, front, lit, unlit;
};

struct Knob final : juce::Component
{
    Knob (Processor&, const juce::String& parameter, const char* title, const char* help);
    void resized() override;
    juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label label;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

/** Tout ce qui règle une bande, dans son propre panneau. */
class BandStage final : public juce::Component
{
public:
    BandStage (Processor&, int band);
    ~BandStage() override { setLookAndFeel (nullptr); }
    void tick() { level.tick(); }
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    Processor& processor;
    const int band;
    shared::style::Look look; // le style commun, à la couleur de la bande
    shared::style::Layer card;
    juce::TextButton solo { "Solo" };
    BandLevel level;
    Knob up, down, gain;
};

/** Crêtes d'entrée et de sortie, en segments, avec la valeur en dB. */
class PeakMeters final : public juce::Component
{
public:
    explicit PeakMeters (Processor& p) : processor (p) {}
    void tick();
    void paint (juce::Graphics&) override;

private:
    static constexpr float low = -48, high = 6;
    Processor& processor;
    std::array<float, 2> shown { -100.0f, -100.0f }, held { -100.0f, -100.0f };
    std::array<int, 2> wait {};
    juce::int64 drawn = -1;
};

class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override { setLookAndFeel (nullptr); }
    void tick();
    void paint (juce::Graphics&) override;
    void resized() override { zoom.resized(); }
    shared::style::Zoom& size() { return zoom; }

    SpectrumView spectrum;

private:
    void draw (juce::Graphics&);
    void arrange();
    void timerCallback() override { tick(); }

    shared::style::Look look { theme };
    shared::style::Zoom zoom { *this, 1060, 664, JucePlugin_Name, 1.0f };
    shared::PresetBar presetBar;
    std::array<std::unique_ptr<BandStage>, numBands> stages;
    PeakMeters meters;
    Knob depth, time, drive, input, output;
    juce::Rectangle<int> header, press, split, bar;
    shared::style::Layer background;
    juce::TooltipWindow tooltips { &zoom.stage, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
}
