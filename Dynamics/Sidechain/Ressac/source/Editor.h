#pragma once
#include "Processor.h"
#include "Presets.h"
#include <ui/Zoom.h>

namespace ressac
{
inline const shared::style::Theme theme
{
    juce::Colour (0xff060a13), juce::Colour (0xff18243a), juce::Colour (0xff0f1829), juce::Colour (0xff41598a), juce::Colour (0xff293a59),
    juce::Colour (0xffeff5fd), juce::Colour (0xff9fb2d0), juce::Colour (0xff4f9dff),
    juce::Colour (0xff55709f), juce::Colour (0xff2a3d60), juce::Colour (0xff0e1626)
};

/** Grande vue : forme d'onde avant / après et courbe. Glisser règle la longueur et le mix. */
class WaveView final : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit WaveView (Processor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    juce::int64 state() const;
    Processor& processor;
    shared::style::Layer screen, curve;
    juce::int64 shown = 0;
    std::array<float, Processor::scopeSize> gains {};
    int gainsCurve = -1;
    float lengthFor = -1, mixFor = -1;
    juce::RangedAudioParameter &length, &mix;
    float startLength = 1, startMix = 1;
};

/** Les 16 courbes, accessibles en un clic. */
class CurveGrid final : public juce::Component, public juce::TooltipClient
{
public:
    explicit CurveGrid (Processor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    juce::String getTooltip() override;

private:
    juce::Rectangle<float> cell (int) const;
    int cellAt (juce::Point<float>) const;
    int selected = 0;
    juce::ParameterAttachment attachment;
};

struct Knob final : juce::Component
{
    Knob (Processor&, const char* parameter, const juce::String& title);
    void resized() override;
    juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label label;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

class Editor final : public juce::AudioProcessorEditor
{
public:
    explicit Editor (Processor&);
    ~Editor() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics&) override;
    void resized() override { zoom.resized(); }
    shared::style::Zoom& size() { return zoom; }

private:
    void draw (juce::Graphics&);
    void arrange();
    void updateTrigger (bool sync);
    void showDetails (bool);

    static constexpr int width = 680, simpleHeight = 642, detailsHeight = 116;

    shared::style::Look look { theme };
    shared::style::Zoom zoom { *this, width, simpleHeight, JucePlugin_Name, 1.0f };
    juce::AudioProcessorValueTreeState& state;
    shared::PresetBar presetBar;
    WaveView wave;
    CurveGrid grid;
    juce::TextButton sync { "Sync" }, external { Processor::isMidiVariant ? "MIDI" : "Audio" };
    juce::TextButton details { "Settings" };
    juce::ComboBox rate;
    juce::ToggleButton band { "Lows only" };
    Knob mix, length, attack, shift, bandHz;
    std::unique_ptr<Knob> threshold;
    shared::style::Meters meters;
    juce::Rectangle<int> header;
    std::vector<juce::Rectangle<int>> cards;
    shared::style::Layer background;
    juce::AudioProcessorValueTreeState::ComboBoxAttachment rateAttachment;
    juce::AudioProcessorValueTreeState::ButtonAttachment bandAttachment;
    juce::ParameterAttachment triggerAttachment;
    juce::TooltipWindow tooltips { &zoom.stage };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
}
