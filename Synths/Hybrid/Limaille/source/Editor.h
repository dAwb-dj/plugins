#pragma once
#include "Presets.h"
#include "Views.h"
#include <ui/Choice.h>
#include <ui/Zoom.h>
#include "FxView.h"
#include "SoundView.h"
#include "BrowseView.h"
#include "PlayView.h"
#include "TableEditor.h"

namespace limaille
{
using shared::style::Zoom;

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
    const int index; Kind kind = Kind::count; juce::ComboBox engines; std::unique_ptr<juce::ParameterAttachment> engineLink; Picker picker; juce::TextButton sieve { "Filter" }; GlyphButton pen { Glyph::pen, "", "Draw this wavetable" };
    juce::Component* power = nullptr; juce::Component* view = nullptr; SoundView* sound = nullptr; Control* place = nullptr; int shapes = -1, zone = -1, perRow = 5, loops = -1; bool instrument = false;
    std::vector<juce::Component*> tuning, choices, knobs, voices, fans, starts, warps, amounts; juce::Component* way = nullptr; juce::TextButton before { "<" }, after { ">" };
};
class SubCard final : public Card { public: explicit SubCard (Processor&); void resized() override; private: std::vector<juce::Component*> at; };
class NoiseCard final : public Card { public: explicit NoiseCard (Processor&); void resized() override; private: std::vector<juce::Component*> at; };
class FilterCard final : public Card { public: FilterCard (Processor&, int); void resized() override; private: std::vector<juce::Component*> at, sends; juce::TextButton before { "<" }, after { ">" }; };
class BusCard final : public Card { public: BusCard (Processor&, int); void resized() override; private: std::vector<juce::Component*> at; };
class StripCard final : public Card { public: StripCard (Processor&, const char*, int on, int route, std::vector<std::pair<int, const char*>>); void resized() override; private: juce::Component *power = nullptr, *way = nullptr; std::vector<juce::Component*> at; };
class MatrixCard final : public Card { public: MatrixCard (Processor&, int from, int to); void resized() override; void paint (juce::Graphics&) override; void tick (bool) override; private: juce::int64 effects = -1; std::vector<std::array<juce::Component*, 7>> rows; };
class VoiceCard final : public Card { public: explicit VoiceCard (Processor&); void resized() override; void paint (juce::Graphics&) override; private: std::vector<juce::Component*> at; std::unique_ptr<shared::style::Choice> mode; };
class PitchCard final : public Card { public: explicit PitchCard (Processor&); void resized() override; void paint (juce::Graphics&) override; private: std::vector<juce::Component*> at; };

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
    explicit LfoCard (Processor&); void resized() override; void paint (juce::Graphics&) override; void tick (bool) override;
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
/** Jeu des voix, toujours visible : poly, mono ou legato, et le glissé d'une note à l'autre. */
class VoicingCard final : public Card { public: explicit VoicingCard (Processor&); void resized() override; private: std::vector<juce::Component*> at; std::unique_ptr<shared::style::Choice> mode; };
class PlayCard final : public Card { public: explicit PlayCard (Processor&); void resized() override; void tick (bool) override; private: std::vector<Chip*> chips; };

/** Mode de jeu, gamme, transposition, zones des oscillateurs. */
class KeyCard final : public Card { public: explicit KeyCard (Processor&); void resized() override; void paint (juce::Graphics&) override; private: std::unique_ptr<shared::style::Choice> mode; std::vector<juce::Component*> at; std::vector<std::array<juce::Component*, 4>> zones; };

/** Les motifs d'arpège et les clips du preset. */
class PatternCard final : public Card, public juce::FileDragAndDropTarget
{
public:
    explicit PatternCard (Processor&); void resized() override; void tick (bool) override; void paint (juce::Graphics&) override;
    void edit (bool clips); void openMidi (const juce::File&); RollView& roll() { return *notes; } ArpView& grid() { return *steps; }
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return f.size() == 1 && import::isMidi (juce::File (f[0])); }
    void filesDropped (const juce::StringArray& f, int, int) override { openMidi (juce::File (f[0])); }
private:
    void remember(); void refill(); template <typename Use> void onArp (Use&&); template <typename Use> void onClip (Use&&); int slot() const { return plugin.slotNow (clips); }
    juce::TextButton tabs[2]; std::unique_ptr<SlotRow> rows[2]; ArpView* steps = nullptr; RollView* notes = nullptr; bool clips = false; int lastSlot = -1, lastMode = -1; juce::int64 key = -1; juce::String message;
    std::vector<juce::Component*> arpParts, clipParts; Pick *shape = nullptr, *rate = nullptr, *grid_ = nullptr, *lane = nullptr, *launch = nullptr; Field *octaves = nullptr, *repeat = nullptr, *offset = nullptr, *length = nullptr, *gate = nullptr, *swing = nullptr, *chance = nullptr, *velocity = nullptr, *beats = nullptr;
    Check *sync = nullptr, *latch = nullptr, *loop = nullptr, *song = nullptr, *hold = nullptr; GlyphButton *back = nullptr, *rec = nullptr; std::unique_ptr<juce::FileChooser> chooser;
};

/** L'éditeur de tables d'ondes. Rien ne change tant qu'on n'a rien dessiné ; ensuite la table vit dans l'état du synthé. */
class TableCard final : public Card, public juce::FileDragAndDropTarget
{
public:
    explicit TableCard (Processor&); void resized() override; void paint (juce::Graphics&) override; void tick (bool) override;
    void open (int osc); bool read (const juce::File&); bool write (const juce::File&); void compute (bool every); void use (int tool); std::function<void()> onClose; Desk desk; juce::TextEditor formula; juce::String message;
    bool isInterestedInFileDrag (const juce::StringArray& f) override { return f.size() == 1 && import::isSound (juce::File (f[0])); } void filesDropped (const juce::StringArray& f, int, int) override { read (juce::File (f[0])); }
private:
    void fetch(); void refresh(); void remember(); void send (bool last); void insert (bool halfway); juce::int64 source() const;
    int osc = 0, checked = -1; juce::int64 seen = -1; juce::uint32 sent = 0; juce::Rectangle<int> note; CycleView* cycle = nullptr; HarmonicView* bars = nullptr; FrameStrip* strip = nullptr;
    juce::TextButton tabs[oscCount], one, all; juce::ComboBox starts, tools, hints; Pick *morph = nullptr, *kind = nullptr; GlyphButton *open_ = nullptr, *save = nullptr, *undo = nullptr, *done = nullptr, *more = nullptr, *twin = nullptr, *less = nullptr; std::unique_ptr<juce::FileChooser> chooser;
};

/** Une place de rack : l'effet, son dessin et ses boutons. Le contenu se reconstruit quand le type change. */
class FxCard final : public Card, public juce::DragAndDropTarget
{
public:
    FxCard (Processor&, int unit); void resized() override; void tick (bool) override; void paint (juce::Graphics&) override; void paintOverChildren (juce::Graphics&) override;
    bool isInterestedInDragSource (const SourceDetails& d) override { const auto t = d.description.toString(); return d.description.isString() && (t.startsWith ("unit ") || t.startsWith ("add ")); }
    void itemDragEnter (const SourceDetails&) override { aimed = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { aimed = false; repaint(); }
    void itemDropped (const SourceDetails& d) override { aimed = false; repaint(); const auto t = d.description.toString(); const auto n = t.getTrailingIntValue(); if (t.startsWith ("unit ")) plugin.moveUnit (n, unit); else if (kind == Fx::none) plugin.setUnit (unit, (Fx) n); else plugin.addUnit (rackOf (unit), (Fx) n, unit); }
    void mouseDown (const juce::MouseEvent&) override; void mouseEnter (const juce::MouseEvent&) override { if (kind == Fx::none) repaint(); } void mouseExit (const juce::MouseEvent&) override { if (kind == Fx::none) repaint(); }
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
    juce::ComboBox types, modes, lanes; std::unique_ptr<juce::ParameterAttachment> typeLink, modeLink, laneLink; Grip grip { *this }; GlyphButton gone { Glyph::clear, "", "Remove this effect" }; Toggle* power = nullptr; FxView* view = nullptr;
};

/** Tous les effets, rangés par famille, à côté du rack ouvert. Un clic pose l'effet à la suite des autres, ou on le glisse sur une place. */
class FxShelf final : public Card
{
public:
    explicit FxShelf (Processor&); void resized() override; void paint (juce::Graphics&) override; void tick (bool) override;
    void show (int rack); std::function<void()> onAdd;
    struct Item final : juce::Button
    {
        Item (FxShelf&, Fx, const char* name, const char* help); void paintButton (juce::Graphics&, bool, bool) override; void clicked() override;
        void mouseDrag (const juce::MouseEvent& e) override
        { if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this); c != nullptr && e.getDistanceFromDragStart() > 6 && ! c->isDragAndDropActive()) { setState (buttonNormal); c->startDragging ("add " + juce::String ((int) kind), this); } }
        FxShelf& shelf; const Fx kind; int uses = 0;
    };
private:
    struct Family { const char* name; int column; std::vector<Item*> items; juce::Rectangle<int> title; };
    std::vector<Family> families; int rack = 0; bool full = false;
};

/** Barre de presets : ceux d'usine et ceux de l'utilisateur dans un même menu. */
class Browser final : public juce::Component, private juce::AudioProcessorParameter::Listener
{
public:
    Browser (Processor&); ~Browser() override;
    void resized() override; void tick(); void refresh();
    std::function<void()> onSave, onBrowse;
    void load (const juce::File&); void load (const Catalog::Entry&); void openFile(); void trash (const juce::File&);
    /** Identité du preset en cours dans le catalogue, vide si le son n'en vient pas. */
    juce::String current() const;
    Catalog catalog;
private:
    void parameterValueChanged (int, float) override { moved = true; } void parameterGestureChanged (int, bool) override {}
    void choose (int factory); void step (int);
    Processor& plugin; shared::PresetBank bank; juce::TextButton previous { "<" }, name, next { ">" }, save { "Save" }; GlyphButton back { Glyph::undo, "", "Undo" }, again { Glyph::redo, "", "Redo" }; std::atomic<bool> moved { true }; int wait = 0, drawings = -1; std::unique_ptr<juce::FileChooser> chooser;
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

/** La fenêtre : une scène dessinée à sa taille de référence, agrandie ou réduite d'un bloc. */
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
    void openBrowser() { browsing.open (presets.current()); }
    BrowsePanel& browser() { return browsing; }
    bool keyPressed (const juce::KeyPress&) override;
    void showRack (int);
    static constexpr int wide = 1320, tall = 848;
    Zoom& size() { return zoom; } juce::Component& scene() { return zoom.stage; }
    void editTable (int osc);
    PatternCard* patterns() const { return pages[4].size() > 1 ? static_cast<PatternCard*> (pages[4][1].get()) : nullptr; }
    TableCard* tables() const { return pages[tablePage].empty() ? nullptr : static_cast<TableCard*> (pages[tablePage][0].get()); }

    static constexpr int rate = 24; // images par seconde, au plus
    static constexpr int pageCount = 7, tabCount = 6, tablePage = 6; // l'éditeur de tables s'ouvre depuis un oscillateur
    static constexpr const char* pageNames[pageCount] { "Osc", "Mix", "FX", "Matrix", "Play", "Global", "Table" }; static constexpr int tabOrder[tabCount] { 0, 1, 2, 3, 5, 4 }; // la page Play, propre à Limaille, vient en dernier

private:
    void timerCallback() override { tick(); } void arrange(); void draw (juce::Graphics&);
    Processor& plugin; Look look; Zoom zoom { *this, wide, tall, JucePlugin_Name }; juce::TooltipWindow tooltips { &zoom.stage, 700 };
    Browser presets; std::array<juce::TextButton, tabCount> tabs; Control volume; LevelView meters; juce::Label voices;
    std::array<std::vector<std::unique_ptr<Card>>, pageCount> pages; std::vector<std::unique_ptr<Card>> common;
    juce::MidiKeyboardComponent keys; shared::style::Layer background; int page = -1, shownVoices = -1, followed = 0; juce::int64 matrix = -1;
    juce::TextButton racks[3]; int rack = 0; SavePanel saving; BrowsePanel browsing;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
}
