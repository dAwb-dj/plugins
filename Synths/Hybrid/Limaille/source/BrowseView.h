#pragma once
#include "Catalog.h"
#include "PlayView.h"

namespace limaille
{
/** Lignes à choisir, avec un nombre à droite. */
class SideList final : public juce::Component
{
public:
    struct Row { juce::String text; int count; bool chosen, heading; std::function<void()> pick; };
    void show (std::vector<Row> r) { rows = std::move (r); repaint(); }
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent& e) override; void mouseMove (const juce::MouseEvent& e) override { over = at (e.y); repaint(); } void mouseExit (const juce::MouseEvent&) override { over = -1; repaint(); }
private:
    static constexpr int high = 22; int at (int y) const { return y / high < (int) rows.size() ? y / high : -1; } std::vector<Row> rows; int over = -1;
};

/** Des mots à cocher, rangés à la suite. */
class TagCloud final : public juce::Component, public juce::SettableTooltipClient
{
public:
    void show (const juce::StringArray& words, const juce::StringArray& chosen); void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void resized() override { place(); } int needed (int width);
    std::function<void (const juce::String&)> onPick;
private:
    void place(); juce::StringArray all, on; std::vector<juce::Rectangle<int>> spots;
};

/** Cinq grains : la note d'un preset. Un clic sur le dernier allumé l'efface. */
class Stars final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Stars() { setTitle ("Rating"); setTooltip ("Your rating. Click the last lit grain to clear it"); }
    static void draw (juce::Graphics&, juce::Rectangle<float>, int lit); void paint (juce::Graphics& g) override { draw (g, getLocalBounds().toFloat(), lit); }
    void mouseDown (const juce::MouseEvent& e) override { const auto n = juce::jlimit (1, 5, 1 + e.x * 5 / juce::jmax (1, getWidth())); if (onPick) onPick (n == lit ? 0 : n); }
    void show (int n) { if (n != lit) { lit = n; repaint(); } } std::function<void (int)> onPick;
private:
    int lit = 0;
};

/** Le navigateur : filtres à gauche, presets au milieu, marques du preset choisi à droite. Un clic charge le son, pour écouter en cherchant. */
class BrowsePanel final : public juce::Component, private juce::ListBoxModel, private juce::KeyListener
{
public:
    explicit BrowsePanel (Catalog&); ~BrowsePanel() override { list.setModel (nullptr); search.removeKeyListener (this); }
    void open (const juce::String& current); void close(); void paint (juce::Graphics&) override; void resized() override; bool keyPressed (const juce::KeyPress& k) override { return keyPressed (k, this); }
    /** Le preset en cours a changé ailleurs. */
    void follow (const juce::String& id); void refresh();
    void pick (int row); int rows() const { return (int) shown.size(); } const Catalog::Entry* chosen() const { for (const auto& e : catalog.all) if (e.id == current) return &e; return nullptr; }
    std::function<void (const Catalog::Entry&)> onLoad; std::function<void()> onSave, onOpenFile, onClose; std::function<void (const juce::File&)> onTrash;
    juce::TextEditor search, tags, remark; Stars stars; GlyphButton heart { Glyph::spark, "Favorite", "Keeps this preset among your favorites" };
private:
    int getNumRows() override { return (int) shown.size(); } void paintListBoxItem (int, juce::Graphics&, int, int, bool) override; void listBoxItemClicked (int, const juce::MouseEvent&) override; void listBoxItemDoubleClicked (int, const juce::MouseEvent& e) override { if (e.x > 30) close(); }
    juce::String getNameForRow (int row) override { return juce::isPositiveAndBelow (row, (int) shown.size()) ? catalog.all[(size_t) shown[(size_t) row]].name : juce::String(); } juce::String getTooltipForRow (int row) override { return juce::isPositiveAndBelow (row, (int) shown.size()) ? catalog.all[(size_t) shown[(size_t) row]].remark : juce::String(); }
    bool keyPressed (const juce::KeyPress&, juce::Component*) override; void writeText(); void detail(); template <typename Do> void mark (const juce::String& id, Do&&);
    Catalog& catalog; std::vector<int> shown; juce::String current; juce::ListBox list; SideList side; TagCloud cloud; juce::ComboBox order; juce::Rectangle<int> about, count; shared::style::Layer frame; juce::String message;
    GlyphButton done { Glyph::clear, "", "Closes the browser (Esc)" }, file { Glyph::open, "Open file", "Loads a preset file from anywhere" }, keep { Glyph::save, "Save as", "Keeps the present sound as a preset of your own" }; juce::TextButton clear { "Clear filters" }, finder { "Show in Finder" }, trash { "Move to Trash" };
};
}
