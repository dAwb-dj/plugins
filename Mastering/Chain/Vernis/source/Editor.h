#pragma once
#include "Presets.h"
#include "Views.h"
#include <ui/Choice.h>
#include <ui/Zoom.h>

namespace vernis
{
/** Style commun ; seuls les titres d'étape, à gauche et en gras, sont propres à Vernis. */
struct Look final : shared::style::Look
{
    explicit Look (const shared::style::Theme& t) : shared::style::Look (t) {}
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
};

struct Knob final : juce::Component
{
    Knob (Processor&, const char* parameter, const char* title, const char* help);
    void resized() override;
    juce::Slider slider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow };
    juce::Label label;
    juce::AudioProcessorValueTreeState::SliderAttachment attachment;
};

/** Une étape de la chaîne : titre numéroté et interrupteur. */
struct Stage final : juce::Component
{
    Stage (Processor&, const char* title, const char* enabler);
    void resized() override { title.setBounds (12, 8, getWidth() - 24, 22); }
    void paint (juce::Graphics&) override;
    juce::ToggleButton title;
    shared::style::Layer card;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

class Editor final : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void tick();
    void refreshPreset() { presetBar.refresh(); }
    void paint (juce::Graphics&) override;
    void resized() override { zoom.resized(); }
    shared::style::Zoom& size() { return zoom; }
    bool isInterestedInFileDrag (const juce::StringArray& files) override { return files.size() == 1; }
    void filesDropped (const juce::StringArray& files, int, int) override { plugin.loadReference (juce::File (files[0])); }

private:
    void timerCallback() override { tick(); }
    void draw (juce::Graphics&);
    void drawOver (juce::Graphics&);
    void arrange();
    juce::String advice() const;
    juce::String listenText() const;
    void chooseReference();

    Processor& plugin;
    void applyMode();
    std::unique_ptr<Look> look;
    int shownMode = -1;
    shared::style::Zoom zoom { *this, 1160, 740, JucePlugin_Name, 1.0f };
    juce::TooltipWindow tooltips { &zoom.stage, 600 };
    shared::PresetBar presetBar;

    Stage eqStage, glueStage, tubeStage, imageStage, volumeStage;
    EqView eq;
    NeedleView glueView;
    ReductionView volumeView { "Clipper", "Limiter" };
    StereoView stereo;
    TubeView tubeView;
    LoudnessView loudness;
    std::array<std::unique_ptr<Knob>, 4> eqKnobs;
    Knob input, cut, threshold, ratio, attack, release, mono, widthMid, widthHigh, open, dose, weight, dip, forward, tubeAir, drive, tape, clip, push, ceiling, limitRelease;
    shared::style::Choice glueStyle;

    juce::TextButton automatic, undo { "Undo Auto Mode" }, calibrate, resetMeasure { "Reset" };
    juce::TextButton load { fr ("Load Reference…") }, aim { "Match Its Loudness" };
    std::array<juce::TextButton, 3> listens;
    juce::ComboBox modeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment;
    juce::ToggleButton equal { "Level Match" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> header, adviceArea, loudnessPanel, bar, referenceArea, statusArea, modeLabel;
    shared::style::Layer background;
    juce::int64 shownTube = 0, shownLoudness = 0, shownAdvice = 0, shownReference = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
}
