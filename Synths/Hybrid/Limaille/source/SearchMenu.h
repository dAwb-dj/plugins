#pragma once
#include "Widgets.h"

namespace limaille
{
/** Menu déroulant par catégories, avec une recherche en tête : une catégorie ouvre ses choix à côté, et ce qu'on tape les réunit en une seule liste.
    Clic ou Entrée choisit et referme. Les flèches font essayer sans refermer quand « tries » est vrai. */
class SearchMenu final : public juce::Component, public juce::KeyListener
{
public:
    struct Item { int id; juce::String name, words; juce::Path drawing; };
    struct Group { juce::String name; std::vector<Item> items; };
    struct Action { juce::String name; std::function<void()> run; };

    explicit SearchMenu (const juce::String& title); ~SearchMenu() override { search.removeKeyListener (this); }
    /** « under » : le bouton d'où le menu descend, dans la fenêtre. « now » : le choix en cours, ou -1. */
    void open (juce::Component& home, juce::Rectangle<int> under, std::vector<Group>, int now, std::vector<Action> more = {}); void close();
    std::function<void (int)> onPick; bool tries = false;

    void paint (juce::Graphics&) override; void paintOverChildren (juce::Graphics&) override; void mouseMove (const juce::MouseEvent&) override; void mouseDown (const juce::MouseEvent&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    using juce::Component::keyPressed; bool keyPressed (const juce::KeyPress&, juce::Component*) override;
    juce::TextEditor search;

    /** Ce qui est à l'écran : une catégorie, un choix ou une action, et sa place. */
    struct Row { enum class Kind { group, item, action } kind; int index; const Item* item; juce::Rectangle<int> area; };
    const std::vector<Row>& rows() const { return shown; }
    std::vector<int> ids() const { std::vector<int> v; for (const auto* i : found) v.push_back (i->id); return v; }
    static bool matches (const Item&, const juce::String& group, const juce::String& typed);

private:
    void refresh(); void layOut(); void pick (int id); int best() const; int rowAt (juce::Point<int>) const; int groupOf (int id) const;
    static constexpr int high = 26, wide = 216, most = 16; // lignes visibles quand on cherche ; au-delà, la molette
    std::vector<Group> groups; std::vector<Action> actions; std::vector<const Item*> found; std::vector<Row> shown;
    juce::Rectangle<int> from, box, side; int now = -1, spread = -1, first = 0, over = -1; bool walked = false; juce::Point<int> last;
};

/** Bouton qui a l'allure d'un menu déroulant et ouvre autre chose qu'un menu simple. */
class DropButton final : public juce::Button
{
public:
    explicit DropButton (const juce::String& title) : juce::Button (title) { setTitle (title); }
    void show (const juce::String& t) { if (t != text) { text = t; repaint(); } } const juce::String& shown() const { return text; }
    void paintButton (juce::Graphics& g, bool over, bool) override { draw (g, getLocalBounds(), text, over, palette.text, palette.seam); }
    static void draw (juce::Graphics&, juce::Rectangle<int>, const juce::String&, bool over, juce::Colour ink, juce::Colour edge);
private:
    juce::String text;
};
}
