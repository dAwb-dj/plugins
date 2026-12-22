#pragma once
#include "Presets.h"
#include "Views.h"
#include <ui/Choice.h>

namespace limaille
{
/** Une carte : un cadre, et des composants rangés par lignes. */
class Card : public juce::Component
{
public:
    explicit Card (Processor& p) : plugin (p) {}
    void paint (juce::Graphics& g) override { frame.paint (g, getLocalBounds(), 0, [this] (juce::Graphics& b) { shared::style::drawCard (b, getLocalBounds().toFloat(), palette); }); if (heading.isNotEmpty()) { g.setColour (palette.text); g.setFont (font (14.0f, true)); g.drawText (heading, 10, 6, getWidth() - 20, 20, juce::Justification::centredLeft); } }
    virtual void tick (bool matrixChanged) { for (auto* c : controls) c->refresh (matrixChanged); for (auto* v : views) v->tick(); }

protected:
    Control& knob (int param, const char* title) { return add (new Control (plugin, param, title)); }
    Control& bar (int param, const char* title) { return add (new Control (plugin, param, title, Control::Kind::bar)); }
    Menu& menu (int param, Menu::Content c = Menu::Content::choices) { return add (new Menu (plugin, param, c)); }
    Toggle& toggle (int param, const char* text, bool title = false) { return add (new Toggle (plugin, param, text, title)); }
    template <typename T> T& add (T* c)
    {
        parts.emplace_back (c); addAndMakeVisible (*c);
        if constexpr (! std::is_base_of_v<View, T>) c->setBufferedToImage (true);
        if constexpr (std::is_same_v<T, Control>) controls.push_back (c);
        if constexpr (std::is_base_of_v<View, T>) views.push_back (c);
        return *c;
    }
    static void spread (juce::Rectangle<int> row, std::initializer_list<juce::Component*> items, int gap = 4)
    { const auto n = (int) items.size(), w = (row.getWidth() - gap * (n - 1)) / juce::jmax (1, n); for (auto* c : items) { c->setBounds (row.removeFromLeft (w)); row.removeFromLeft (gap); } }

    Processor& plugin; juce::String heading; shared::style::Layer frame; // un dégradé coûte cher : dessiné une fois
    std::vector<std::unique_ptr<juce::Component>> parts; std::vector<Control*> controls; std::vector<View*> views;
};

class OscCard final : public Card { public: OscCard (Processor&, int); void resized() override; private: std::vector<juce::Component*> at; };
class SubCard final : public Card { public: explicit SubCard (Processor&); void resized() override; private: std::vector<juce::Component*> at; };
class NoiseCard final : public Card { public: explicit NoiseCard (Processor&); void resized() override; private: std::vector<juce::Component*> at; };
class FilterCard final : public Card { public: FilterCard (Processor&, int); void resized() override; private: std::vector<juce::Component*> at; };
class StripCard final : public Card { public: StripCard (Processor&, const char*, int on, int route, std::vector<std::pair<int, const char*>>); void resized() override; private: juce::Component *power = nullptr, *way = nullptr; std::vector<juce::Component*> at; };
class MatrixCard final : public Card { public: MatrixCard (Processor&, int from, int to); void resized() override; void paint (juce::Graphics&) override; private: std::vector<std::array<juce::Component*, 7>> rows; };
class VoiceCard final : public Card { public: explicit VoiceCard (Processor&); void resized() override; private: std::vector<juce::Component*> at; std::unique_ptr<shared::style::Choice> mode; };
class PitchCard final : public Card { public: explicit PitchCard (Processor&); void resized() override; private: std::vector<juce::Component*> at; };

class EnvelopeCard final : public Card
{
public:
    explicit EnvelopeCard (Processor&); void resized() override; void tick (bool) override;
private:
    void select (int); std::array<Chip*, envCount> tabs {}; EnvelopeView* view = nullptr; std::array<std::vector<Control*>, envCount> sets; int current = 0;
};
class LfoCard final : public Card
{
public:
    explicit LfoCard (Processor&); void resized() override; void tick (bool) override;
private:
    struct Set { Menu *type, *mode, *division; Toggle *sync, *mono; std::vector<Control*> knobs; };
    void select (int); void refreshRate();
    std::array<Chip*, lfoCount> tabs {}; LfoView* view = nullptr; std::array<Set, lfoCount> sets {}; juce::ComboBox shapes, grid; int current = 0;
};
class MacroCard final : public Card
{
public:
    explicit MacroCard (Processor&); void resized() override; void tick (bool) override;
private:
    std::array<Chip*, macroCount> chips {}; std::array<Control*, macroCount> dials {}; std::array<juce::Label, macroCount> names; int shown = -1;
};
class PlayCard final : public Card { public: explicit PlayCard (Processor&); void resized() override; void tick (bool) override; private: std::vector<Chip*> chips; };

class Editor final : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void show (int page);
    void tick();
    void refreshPreset() { presets.refresh(); }

    static constexpr int rate = 24; // images par seconde, au plus
    static constexpr int pageCount = 4;
    static constexpr const char* pageNames[pageCount] { "Osc", "Mix", "Matrix", "Global" }; // « FX » s'ajoutera ici avec ses effets

private:
    void timerCallback() override { tick(); }
    Processor& plugin; Look look; juce::TooltipWindow tooltips { this, 700 };
    shared::PresetBar presets; std::array<juce::TextButton, pageCount> tabs; Control volume; LevelView meters; juce::Label voices;
    std::array<std::vector<std::unique_ptr<Card>>, pageCount> pages; std::vector<std::unique_ptr<Card>> common;
    juce::MidiKeyboardComponent keys; shared::style::Layer background; int page = -1, shownVoices = -1; juce::int64 matrix = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
}
