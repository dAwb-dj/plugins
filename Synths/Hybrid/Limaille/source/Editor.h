#pragma once
#include "Presets.h"
#include "Views.h"
#include <ui/Choice.h>
#include "FxView.h"
#include "SoundView.h"
#include "Library.h"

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

/** Un oscillateur. Le contenu se reconstruit quand le moteur change ; un fichier s'y dépose, comme son ou comme table d'ondes. */
class OscCard final : public Card, public juce::FileDragAndDropTarget
{
public:
    OscCard (Processor&, int); void resized() override; void tick (bool) override; void paintOverChildren (juce::Graphics&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int x, int) override; void fileDragMove (const juce::StringArray& f, int x, int y) override { fileDragEnter (f, x, y); }
    void fileDragExit (const juce::StringArray&) override { zone = -1; repaint(); } void filesDropped (const juce::StringArray&, int x, int) override;
private:
    void build();
    const int index; Kind kind = Kind::count; juce::ComboBox engines; std::unique_ptr<juce::ParameterAttachment> engineLink; Picker picker; juce::TextButton sieve { "Sieve" };
    juce::Component* power = nullptr; juce::Component* view = nullptr; SoundView* sound = nullptr; int zone = -1, perRow = 5, loops = -1; bool instrument = false;
    std::vector<juce::Component*> tuning, choices, knobs, voices, spreads, warps, amounts;
};
class SubCard final : public Card { public: explicit SubCard (Processor&); void resized() override; private: std::vector<juce::Component*> at; };
class NoiseCard final : public Card { public: explicit NoiseCard (Processor&); void resized() override; private: std::vector<juce::Component*> at; };
class FilterCard final : public Card { public: FilterCard (Processor&, int); void resized() override; private: std::vector<juce::Component*> at; };
class BusCard final : public Card { public: BusCard (Processor&, int); void resized() override; private: std::vector<juce::Component*> at; };
class StripCard final : public Card { public: StripCard (Processor&, const char*, int on, int route, std::vector<std::pair<int, const char*>>); void resized() override; private: juce::Component *power = nullptr, *way = nullptr; std::vector<juce::Component*> at; };
class MatrixCard final : public Card { public: MatrixCard (Processor&, int from, int to); void resized() override; void paint (juce::Graphics&) override; void tick (bool) override; private: juce::int64 effects = -1; std::vector<std::array<juce::Component*, 7>> rows; };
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

/** Une place de rack : l'effet, son dessin et ses boutons. Le contenu se reconstruit quand le type change. */
class FxCard final : public Card, public juce::DragAndDropTarget
{
public:
    FxCard (Processor&, int unit); void resized() override; void tick (bool) override; void paint (juce::Graphics&) override; void paintOverChildren (juce::Graphics&) override;
    bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.isString() && d.description.toString().startsWith ("unit "); }
    void itemDragEnter (const SourceDetails&) override { aimed = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { aimed = false; repaint(); }
    void itemDropped (const SourceDetails& d) override { aimed = false; repaint(); plugin.moveUnit (d.description.toString().getTrailingIntValue(), unit); }
private:
    struct Grip final : juce::Component, juce::SettableTooltipClient
    {
        explicit Grip (FxCard& c) : card (c) { setTooltip ("Drag onto another slot to move, click for more"); setTitle ("Move or duplicate"); setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
        void paint (juce::Graphics&) override;
        void mouseDrag (const juce::MouseEvent& e) override
        { if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this); c != nullptr && e.getDistanceFromDragStart() > 4 && ! c->isDragAndDropActive()) c->startDragging ("unit " + juce::String (card.unit), this); }
        void mouseUp (const juce::MouseEvent& e) override { if (! e.mouseWasDraggedSinceMouseDown()) card.showMenu(); }
        FxCard& card;
    };
    void build(); void fillLanes(); void showMenu();
    const int unit; Fx kind = Fx::count; Fx split = Fx::count; bool aimed = false, synced = false;
    juce::ComboBox types, modes, lanes; std::unique_ptr<juce::ParameterAttachment> typeLink, modeLink, laneLink; Grip grip { *this }; Toggle* power = nullptr; FxView* view = nullptr;
};

/** Barre de presets : ceux d'usine et ceux de l'utilisateur dans un même menu. */
class Browser final : public juce::Component, private juce::AudioProcessorParameter::Listener
{
public:
    Browser (Processor&); ~Browser() override;
    void resized() override; void tick(); void refresh();
    std::function<void()> onSave;
    void load (const juce::File&);
    Library library;
private:
    void parameterValueChanged (int, float) override { moved = true; } void parameterGestureChanged (int, bool) override {}
    void choose (int factory); void step (int); void showMenu();
    Processor& plugin; shared::PresetBank bank; juce::TextButton previous { "<" }, name, next { ">" }, save { "Save" }; std::atomic<bool> moved { true }; int wait = 0, drawings = -1; std::unique_ptr<juce::FileChooser> chooser;
};

/** Panneau « Save » : dessiné dans la fenêtre du plugin, sans fenêtre à part. */
class SavePanel final : public juce::Component
{
public:
    SavePanel (Processor&, Browser&); void open(); void paint (juce::Graphics&) override; void resized() override; void mouseDown (const juce::MouseEvent& e) override { if (! box().contains (e.getPosition())) setVisible (false); }
private:
    juce::Rectangle<int> box() const { return getLocalBounds().withSizeKeepingCentre (380, 210); } void write(); void warn();
    Processor& plugin; Browser& browser; juce::TextEditor name; juce::ComboBox category; juce::TextButton cancel { "Cancel" }, save { "Save" }; juce::Label message;
};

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
    void openSave() { saving.open(); }
    void showBuses (bool);

    static constexpr int rate = 24; // images par seconde, au plus
    static constexpr int pageCount = 5;
    static constexpr const char* pageNames[pageCount] { "Osc", "Mix", "FX", "Matrix", "Global" };

private:
    void timerCallback() override { tick(); }
    Processor& plugin; Look look; juce::TooltipWindow tooltips { this, 700 };
    Browser presets; std::array<juce::TextButton, pageCount> tabs; Control volume; LevelView meters; juce::Label voices;
    std::array<std::vector<std::unique_ptr<Card>>, pageCount> pages; std::vector<std::unique_ptr<Card>> common;
    juce::MidiKeyboardComponent keys; shared::style::Layer background; int page = -1, shownVoices = -1; juce::int64 matrix = -1;
    juce::TextButton racks[2]; bool buses = false; SavePanel saving;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
}
