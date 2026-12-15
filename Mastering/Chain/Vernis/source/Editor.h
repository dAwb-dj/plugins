#pragma once
#include "Presets.h"
#include "Views.h"

namespace vernis
{
/** Style commun ; seuls les titres d'étape, à gauche et en gras, sont propres à Vernis. */
struct Look final : shared::style::Look
{
    Look() : shared::style::Look (vernis::theme) {}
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
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override { return files.size() == 1; }
    void filesDropped (const juce::StringArray& files, int, int) override { plugin.loadReference (juce::File (files[0])); }

private:
    void timerCallback() override { tick(); }
    juce::String advice() const;
    juce::String listenText() const;
    void chooseReference();

    Processor& plugin;
    Look look;
    juce::TooltipWindow tooltips { this, 600 };
    shared::PresetBar presetBar;

    Stage eqStage, glueStage, tubeStage, imageStage, volumeStage;
    EqView eq;
    NeedleView glueView;
    ReductionView volumeView { fr ("Écrêteur"), "Limiteur" };
    StereoView stereo;
    TubeView tubeView;
    LoudnessView loudness;
    std::array<std::unique_ptr<Knob>, 4> eqKnobs;
    Knob input, cut, threshold, ratio, attack, release, mono, widthMid, widthHigh, open, dose, weight, dip, forward, tubeAir, drive, clip, push, ceiling, limitRelease;

    juce::TextButton automatic, undo { fr ("Annuler le réglage auto") }, calibrate, resetMeasure { fr ("Remettre à zéro") };
    juce::TextButton load { fr ("Charger une référence…") }, aim { "Viser son volume" };
    std::array<juce::TextButton, 3> listens;
    juce::ToggleButton equal { fr ("À volume égal") };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> header, adviceArea, loudnessPanel, bar, referenceArea, statusArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
}
