#pragma once
#include "Presets.h"
#include "Views.h"
#include <ui/Choice.h>

namespace luette
{
/** Le style commun, sauf l'interrupteur : ici il porte le titre de son bloc. */
class Look final : public shared::style::Look
{
public:
    Look() : shared::style::Look (luette::theme) {}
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

/** Un bloc de la chaîne : titre et interrupteur. */
struct Stage final : juce::Component
{
    Stage (Processor&, const char* title, const char* enabler);
    void resized() override { title.setBounds (12, 8, getWidth() - 24, 22); }
    void paint (juce::Graphics&) override;
    juce::ToggleButton title;
    shared::style::Layer card;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachment;
};

/** Petit engrenage dans le titre d'un bloc : ouvre ou ferme ses réglages avancés. */
struct Gear final : juce::Button
{
    Gear() : juce::Button ("Settings") { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

/** Réglages avancés d'un bloc : ils recouvrent son affichage tant que l'engrenage est ouvert. */
struct Panel final : juce::Component
{
    Panel (Processor&, std::initializer_list<std::array<const char*, 3>> knobs);
    void paint (juce::Graphics&) override;
    void resized() override;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<juce::Component*> extras; // boutons ajoutés à droite
};

class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void tick();
    void refreshPreset() { presetBar.refresh(); }
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override { tick(); }
    juce::String advice() const;
    void listen (Assistant::Goal);

    Processor& plugin;
    Look look;
    juce::TooltipWindow tooltips { this, 600 };
    shared::PresetBar presetBar;

    Stage compStage, toneStage, cleanStage, colourStage;
    LevelView levels;
    VoiceView voice;
    ReductionView compView;
    ToneView tone;
    ShineView shine;
    Knob input, output, cut, gate, depth, denoise, sib, sibHz, comp, attack, warm, impact, bright, air, twin;
    std::array<std::unique_ptr<Knob>, 4> eq;
    shared::style::Choice compStyle, warmType;
    Gear cleanGear, compGear;
    Panel cleanPanel, compPanel;
    juce::TextButton listenSib, listenNoise;
    juce::TextButton mix, fit, original;
    juce::Rectangle<int> header, bar, adviceArea;
    float averageReduction = 0;
    juce::int64 shownAdvice = 0;
    shared::style::Layer background;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
}
