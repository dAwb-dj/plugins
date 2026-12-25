#include "SearchMenu.h"

namespace limaille
{
void DropButton::draw (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text, bool over, juce::Colour ink, juce::Colour edge)
{
    const auto area = r.toFloat().reduced (0.5f); g.setColour (palette.night.withAlpha (0.65f)); g.fillRoundedRectangle (area, 5); g.setColour (over ? palette.edge : edge); g.drawRoundedRectangle (area, 5, 1);
    juce::Path arrow; const auto x = (float) r.getWidth() - 11, y = (float) r.getHeight() * 0.5f; arrow.startNewSubPath (x - 3, y - 1.5f); arrow.lineTo (x, y + 1.5f); arrow.lineTo (x + 3, y - 1.5f); g.setColour (palette.soft); g.strokePath (arrow, juce::PathStrokeType (1.4f));
    g.setColour (ink); g.setFont (font (12.0f)); g.drawFittedText (text, r.withTrimmedLeft (7).withTrimmedRight (19), juce::Justification::centredLeft, 1, 0.75f);
}

SearchMenu::SearchMenu (const juce::String& title)
{
    setTitle (title); setWantsKeyboardFocus (true); search.setTitle ("Search"); search.setFont (font (13.0f)); search.setIndents (26, 4); search.setInputRestrictions (40);
    search.setColour (juce::TextEditor::outlineColourId, palette.seam); search.setColour (juce::TextEditor::focusedOutlineColourId, palette.edge); search.onTextChange = [this] { refresh(); }; search.addKeyListener (this); addAndMakeVisible (search);
}

/** Vrai si chaque mot tapé commence un mot du nom, de la catégorie ou des mots voisins. */
bool SearchMenu::matches (const Item& item, const juce::String& group, const juce::String& typed)
{
    const auto plain = [] (const juce::String& t) { return t.toLowerCase().replaceCharacters (juce::String::fromUTF8 ("\xc3\xa9\xc3\xa8\xc3\xa0\xc3\xaa-/"), "eeae  "); };
    const auto all = " " + plain (item.name + " " + group + " " + item.words); auto words = juce::StringArray::fromTokens (plain (typed), " ", ""); words.removeEmptyStrings();
    for (const auto& w : words) if (! all.contains (" " + w)) return false; return true;
}
int SearchMenu::groupOf (int id) const { for (size_t g = 0; g < groups.size(); ++g) for (const auto& i : groups[g].items) if (i.id == id) return (int) g; return -1; }

void SearchMenu::open (juce::Component& home, juce::Rectangle<int> under, std::vector<Group> g, int current, std::vector<Action> more)
{
    groups = std::move (g); actions = std::move (more); now = current; from = under; setBounds (home.getLocalBounds()); search.setText ({}, false); refresh();
    home.addAndMakeVisible (this); toFront (false); if (isShowing()) search.grabKeyboardFocus();
}
void SearchMenu::close() { if (auto* p = getParentComponent()) p->removeChildComponent (this); }
void SearchMenu::pick (int id) { close(); if (onPick) onPick (id); }

void SearchMenu::refresh()
{
    found.clear(); for (const auto& g : groups) for (const auto& i : g.items) if (matches (i, g.name, search.getText())) found.push_back (&i);
    spread = -1; first = 0; walked = false; layOut();
}

void SearchMenu::layOut()
{
    shown.clear(); over = -1; const auto seeking = ! search.isEmpty(); const auto lines = seeking ? juce::jlimit (1, most, (int) found.size()) : (int) groups.size(); const auto h = 42 + lines * high + (actions.empty() ? 0 : 9 + (int) actions.size() * high) + 4;
    box = juce::Rectangle<int> (juce::jlimit (6, juce::jmax (6, getWidth() - 6 - wide), from.getX()), juce::jmax (6, juce::jmin (from.getBottom() + 2, getHeight() - 6 - h)), wide, h);
    auto a = box.reduced (1, 0); search.setBounds (a.withHeight (40).reduced (6, 7)); a.removeFromTop (42); const auto line = [&] { return a.removeFromTop (high); };
    if (seeking) { first = juce::jlimit (0, juce::jmax (0, (int) found.size() - most), first); if (found.empty()) line(); for (int i = 0; i < juce::jmin (most, (int) found.size()); ++i) shown.push_back ({ Row::Kind::item, first + i, found[(size_t) (first + i)], line() }); }
    else for (size_t i = 0; i < groups.size(); ++i) shown.push_back ({ Row::Kind::group, (int) i, nullptr, line() });
    if (! actions.empty()) a.removeFromTop (9); for (size_t i = 0; i < actions.size(); ++i) shown.push_back ({ Row::Kind::action, (int) i, nullptr, line() });
    side = {}; if (! seeking && spread >= 0)
    {
        // La catégorie ouverte se déplie à droite, à hauteur de son nom, ou à gauche s'il n'y a pas la place.
        const auto& items = groups[(size_t) spread].items; const auto tall = (int) items.size() * high + 8, x = box.getRight() + 2 + wide <= getWidth() - 6 ? box.getRight() + 2 : box.getX() - 2 - wide;
        side = { x, juce::jlimit (6, juce::jmax (6, getHeight() - 6 - tall), shown[(size_t) spread].area.getY() - 4), wide, tall }; auto s = side.reduced (1, 4); for (size_t i = 0; i < items.size(); ++i) shown.push_back ({ Row::Kind::item, (int) i, &items[i], s.removeFromTop (high) });
    }
    repaint();
}

int SearchMenu::rowAt (juce::Point<int> p) const { for (size_t i = 0; i < shown.size(); ++i) if (shown[i].area.contains (p)) return (int) i; return -1; }
void SearchMenu::mouseMove (const juce::MouseEvent& e)
{
    const auto p = e.getPosition(), step = p - last; last = p; const auto at = rowAt (p);
    if (at >= 0 && shown[(size_t) at].kind == Row::Kind::group && shown[(size_t) at].index != spread)
    {
        const auto towards = side.getX() > box.getX() ? step.x : -step.x; if (spread >= 0 && towards > 0 && std::abs (step.y) <= 2 * towards) return; // la souris file vers la catégorie ouverte
        spread = shown[(size_t) at].index; layOut();
    }
    if (at != over) { for (const auto r : { over, at }) if (juce::isPositiveAndBelow (r, (int) shown.size())) repaint (shown[(size_t) r].area); over = at; }
}
void SearchMenu::mouseDown (const juce::MouseEvent& e)
{
    const auto at = rowAt (e.getPosition()); if (at < 0) { if (! box.contains (e.getPosition()) && ! side.contains (e.getPosition())) close(); return; }
    const auto row = shown[(size_t) at]; if (row.kind == Row::Kind::group) { spread = row.index; layOut(); } else if (row.kind == Row::Kind::item) pick (row.item->id); else { const auto run = actions[(size_t) row.index].run; close(); run(); }
}
void SearchMenu::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{ if (search.isEmpty() || (int) found.size() <= most) return; const auto was = first; first = juce::jlimit (0, (int) found.size() - most, first - juce::jlimit (-3, 3, juce::roundToInt (w.deltaY * 12) + (w.deltaY > 0 ? 1 : w.deltaY < 0 ? -1 : 0))); if (first != was) layOut(); }

/** Ce que choisit la touche Entrée : le nom exact, sinon le premier nom qui contient ce qui est tapé, sinon le premier trouvé. */
int SearchMenu::best() const
{
    const auto typed = search.getText().trim(); for (size_t i = 0; i < found.size(); ++i) if (found[i]->name.equalsIgnoreCase (typed)) return (int) i;
    for (size_t i = 0; i < found.size(); ++i) if (found[i]->name.containsIgnoreCase (typed)) return (int) i; return 0;
}
bool SearchMenu::keyPressed (const juce::KeyPress& k, juce::Component*)
{
    if (k == juce::KeyPress::escapeKey) { if (search.isEmpty()) close(); else { search.setText ({}, false); refresh(); } return true; }
    const auto n = (int) found.size(); const auto at = (int) (std::find_if (found.begin(), found.end(), [this] (const Item* i) { return i->id == now; }) - found.begin());
    if (k == juce::KeyPress::returnKey) { if (n == 0) return true; if (walked && at < n) { const auto id = now; if (tries) close(); else pick (id); } else if (! search.isEmpty()) pick (found[(size_t) best()]->id); else close(); return true; }
    if (k == juce::KeyPress::downKey || k == juce::KeyPress::upKey)
    {
        if (n == 0) return true; const auto to = at == n ? 0 : juce::jlimit (0, n - 1, at + (k == juce::KeyPress::downKey ? 1 : -1)); now = found[(size_t) to]->id; walked = true; if (tries && onPick) onPick (now);
        if (search.isEmpty()) spread = groupOf (now); else if (to < first) first = to; else if (to >= first + most) first = to - most + 1; layOut(); return true;
    }
    return false;
}

/** La loupe, et le mot Search tant que rien n'est tapé, même quand le champ a déjà le curseur. */
void SearchMenu::paintOverChildren (juce::Graphics& g)
{
    const auto r = search.getBounds(); const juce::Point<float> lens ((float) r.getX() + 12, (float) r.getCentreY() - 1); g.setColour (palette.soft); g.drawEllipse (juce::Rectangle<float> (8, 8).withCentre (lens), 1.4f); g.drawLine ({ lens.translated (3, 3), lens.translated (6, 6) }, 1.6f);
    if (search.isEmpty()) { g.setFont (font (13.0f)); g.drawText ("Search", r.withTrimmedLeft (32), juce::Justification::centredLeft); }
}
void SearchMenu::paint (juce::Graphics& g)
{
    const auto card = [&] (juce::Rectangle<int> r) { juce::DropShadow (juce::Colours::black.withAlpha (0.5f), 12, { 0, 4 }).drawForRectangle (g, r); g.setColour (palette.panel); g.fillRect (r); g.setColour (palette.edge); g.drawRect (r); };
    card (box); if (! side.isEmpty()) card (side); auto& look = getLookAndFeel(); const auto home = groupOf (now);
    for (size_t i = 0; i < shown.size(); ++i)
    {
        const auto& r = shown[i]; const auto lit = (int) i == over; if (! g.clipRegionIntersects (r.area)) continue;
        if (r.kind == Row::Kind::group) { look.drawPopupMenuItem (g, r.area, false, true, lit || r.index == spread, r.index == home, true, groups[(size_t) r.index].name, {}, nullptr, nullptr); continue; }
        if (r.kind == Row::Kind::action) { look.drawPopupMenuItem (g, r.area, false, true, lit, false, false, actions[(size_t) r.index].name, {}, nullptr, nullptr); continue; }
        const auto chosen = r.item->id == now; std::unique_ptr<juce::DrawablePath> d;
        if (! r.item->drawing.isEmpty()) { d = std::make_unique<juce::DrawablePath>(); d->setPath (r.item->drawing); d->setFill (juce::Colours::transparentBlack); d->setStrokeFill (chosen ? palette.accent : palette.soft); d->setStrokeThickness (1.2f); }
        look.drawPopupMenuItem (g, r.area, false, true, lit, chosen, false, r.item->name, {}, d.get(), nullptr);
    }
    if (! actions.empty()) { g.setColour (palette.seam); g.fillRect (box.getX() + 8, box.getBottom() - 4 - (int) actions.size() * high - 5, wide - 16, 1); }
    if (found.empty()) { g.setColour (palette.soft); g.setFont (font (12.5f)); g.drawText ("Nothing found", box.withTrimmedTop (42).withHeight (high).withTrimmedLeft (12), juce::Justification::centredLeft); }
    if (! search.isEmpty() && (int) found.size() > most) { const auto track = box.withTrimmedTop (42).withHeight (most * high).toFloat(); g.setColour (palette.edge); g.fillRoundedRectangle (track.getRight() - 5, track.getY() + track.getHeight() * (float) first / (float) found.size(), 3, track.getHeight() * (float) most / (float) found.size(), 1.5f); }
}
}
