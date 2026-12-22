#include "BrowseView.h"

namespace limaille
{
void SideList::paint (juce::Graphics& g)
{
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const auto& r = rows[(size_t) i]; const auto a = juce::Rectangle<int> (0, i * high, getWidth(), high).toFloat().reduced (0, 1);
        if (r.heading) { g.setColour (palette.soft); g.setFont (font (11.5f)); g.drawText (r.text, a.reduced (6, 0), juce::Justification::bottomLeft); continue; }
        if (r.chosen || i == over) { g.setColour (palette.accent.withAlpha (r.chosen ? 0.9f : 0.15f)); g.fillRoundedRectangle (a, 5); }
        g.setColour (r.chosen ? palette.night : palette.text); g.setFont (font (12.5f, r.chosen)); g.drawText (r.text, a.reduced (8, 0), juce::Justification::centredLeft); g.setColour (r.chosen ? palette.night : palette.edge.brighter (0.3f)); g.setFont (font (11.0f)); g.drawText (juce::String (r.count), a.reduced (8, 0), juce::Justification::centredRight);
    }
}
void SideList::mouseDown (const juce::MouseEvent& e) { if (const auto i = at (e.y); i >= 0 && ! rows[(size_t) i].heading) { const auto act = rows[(size_t) i].pick; if (act) act(); } }

void TagCloud::show (const juce::StringArray& words, const juce::StringArray& chosen) { if (words != all) { all = words; place(); } on = chosen; repaint(); }
void TagCloud::place()
{
    spots.clear(); auto x = 0, y = 0; const auto f = font (11.5f);
    for (const auto& t : all) { const auto w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (f, t)) + 18; if (x > 0 && x + w > getWidth()) { x = 0; y += 24; } spots.push_back ({ x, y, w, 20 }); x += w + 5; }
}
int TagCloud::needed (int width) { if (width != getWidth()) setSize (width, getHeight()); place(); return spots.empty() ? 0 : juce::jmin (68, spots.back().getBottom()); }
void TagCloud::paint (juce::Graphics& g)
{
    g.setFont (font (11.5f));
    for (int i = 0; i < all.size(); ++i)
    { const auto a = spots[(size_t) i].toFloat().reduced (0.5f); const auto lit = on.contains (all[i], true); g.setColour (lit ? spark : palette.night.withAlpha (0.65f)); g.fillRoundedRectangle (a, 9.5f); g.setColour (lit ? spark : palette.seam); g.drawRoundedRectangle (a, 9.5f, 1); g.setColour (lit ? palette.night : palette.soft); g.drawText (all[i], a, juce::Justification::centred); }
}
void TagCloud::mouseDown (const juce::MouseEvent& e) { for (int i = 0; i < all.size(); ++i) if (spots[(size_t) i].contains (e.getPosition())) { const auto t = all[i]; if (onPick) onPick (t); return; } }

void Stars::draw (juce::Graphics& g, juce::Rectangle<float> a, int lit)
{
    const auto w = a.getWidth() / 5, s = juce::jmin (w * 0.62f, a.getHeight() * 0.8f);
    for (int i = 0; i < 5; ++i) { juce::Path p; p.addPolygon ({ a.getX() + w * ((float) i + 0.5f), a.getCentreY() }, 6, s * 0.5f, 0.5236f); if (i < lit) { g.setColour (spark); g.fillPath (p); } else { g.setColour (palette.edge); g.strokePath (p, juce::PathStrokeType (1)); } }
}

//==============================================================================
BrowsePanel::BrowsePanel (Catalog& c) : catalog (c)
{
    setTitle ("Preset browser"); setWantsKeyboardFocus (true);
    search.setTitle ("Search"); search.setFont (font (14.0f)); search.setIndents (8, 5); search.setTextToShowWhenEmpty ("Search names, categories, tags and notes", palette.edge.brighter (0.2f)); search.onTextChange = [this] { catalog.filter.text = search.getText(); refresh(); }; search.addKeyListener (this); search.setInputRestrictions (80);
    order.setTitle ("Order"); order.addItem ("By category", 1); order.addItem ("By name", 2); order.addItem ("By rating", 3); order.onChange = [this] { catalog.filter.order = (Catalog::Order) juce::jmax (0, order.getSelectedId() - 1); refresh(); };
    clear.onClick = [this] { const auto kept = catalog.filter.order; catalog.filter = {}; catalog.filter.order = kept; search.setText ({}, false); refresh(); };
    list.setModel (this); list.setRowHeight (27); list.setTitle ("Presets"); list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack); list.setOutlineThickness (0); list.addKeyListener (this);
    cloud.setTooltip ("Shows only the presets that have every lit tag"); cloud.setTitle ("Tags"); cloud.onPick = [this] (const juce::String& t) { auto& on = catalog.filter.tags; if (on.contains (t, true)) on.removeString (t, true); else on.add (t); refresh(); };
    stars.onPick = [this] (int n) { mark (current, [n] (auto& e) { e.stars = n; }); }; heart.onClick = [this] { mark (current, [] (auto& e) { e.favourite = ! e.favourite; }); };
    tags.setTitle ("Tags of this preset"); tags.setTooltip ("Separate the tags with commas"); tags.setFont (font (12.5f)); tags.setIndents (7, 5); tags.setInputRestrictions (200); tags.onReturnKey = [this] { writeText(); }; tags.onFocusLost = [this] { writeText(); };
    remark.setTitle ("Notes"); remark.setMultiLine (true); remark.setReturnKeyStartsNewLine (true); remark.setFont (font (12.5f)); remark.setIndents (7, 6); remark.setInputRestrictions (2000); remark.setTextToShowWhenEmpty ("Where you used it, what to change...", palette.edge.brighter (0.2f)); remark.onFocusLost = [this] { writeText(); }; for (auto* t : { &tags, &remark }) t->onEscapeKey = [this] { detail(); grabKeyboardFocus(); };
    done.onClick = [this] { close(); }; keep.onClick = [this] { close(); if (onSave) onSave(); }; file.onClick = [this] { if (onOpenFile) onOpenFile(); };
    finder.setTooltip ("Shows the file of this preset"); finder.onClick = [this] { if (const auto* e = chosen(); e != nullptr && e->factory < 0) e->file.revealToUser(); }; trash.setTooltip ("Moves the file of this preset to the Trash. You can put it back from there"); trash.onClick = [this] { if (const auto* e = chosen(); e != nullptr && e->factory < 0 && onTrash) { const auto f = e->file; onTrash (f); } };
    for (auto* t : { &search, &tags, &remark }) { t->setColour (juce::TextEditor::outlineColourId, palette.seam); t->setColour (juce::TextEditor::focusedOutlineColourId, palette.accent); } list.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, palette.edge);
    for (juce::Component* x : std::initializer_list<juce::Component*> { &search, &order, &clear, &side, &cloud, &list, &heart, &stars, &tags, &remark, &done, &keep, &file, &finder, &trash }) addAndMakeVisible (x);
}

void BrowsePanel::open (const juce::String& id)
{ catalog.scan(); message.clear(); current = id; search.setText (catalog.filter.text, false); order.setSelectedId ((int) catalog.filter.order + 1, juce::dontSendNotification); setVisible (true); toFront (false); refresh(); detail(); if (isShowing()) search.grabKeyboardFocus(); }
void BrowsePanel::close() { if (! isVisible()) return; writeText(); setVisible (false); if (onClose) onClose(); }
void BrowsePanel::follow (const juce::String& id) { if (id == current) return; writeText(); current = id; if (isVisible()) { refresh(); detail(); } }

void BrowsePanel::refresh()
{
    shown = catalog.visible(); auto& f = catalog.filter; list.updateContent(); auto row = -1; for (int i = 0; i < (int) shown.size(); ++i) if (catalog.all[(size_t) shown[(size_t) i]].id == current) row = i;
    if (row >= 0) list.selectRow (row); else list.deselectAllRows(); list.repaint(); cloud.show (catalog.tags(), f.tags); clear.setEnabled (! f.plain());
    const auto tally = [this] (auto&& test) { return (int) std::count_if (catalog.all.begin(), catalog.all.end(), test); }; std::vector<SideList::Row> r;
    r.push_back ({ "All presets", (int) catalog.all.size(), ! f.favourites && f.owner == Catalog::Owner::all && f.category.isEmpty(), false, [this] { auto& x = catalog.filter; x.favourites = false; x.owner = Catalog::Owner::all; x.category.clear(); refresh(); } });
    r.push_back ({ "Favorites", tally ([] (const auto& e) { return e.favourite; }), f.favourites, false, [this] { catalog.filter.favourites = ! catalog.filter.favourites; refresh(); } });
    for (const auto o : { Catalog::Owner::factory, Catalog::Owner::user }) r.push_back ({ o == Catalog::Owner::factory ? "Factory" : "Yours", tally ([o] (const auto& e) { return (e.factory >= 0) == (o == Catalog::Owner::factory); }), f.owner == o, false, [this, o] { auto& x = catalog.filter.owner; x = x == o ? Catalog::Owner::all : o; refresh(); } });
    r.push_back ({ "Category", 0, false, true, {} }); for (const auto& [n, k] : catalog.categories()) r.push_back ({ n, k, f.category == n, false, [this, name = n] { auto& x = catalog.filter.category; x = x == name ? juce::String() : name; refresh(); } });
    side.show (std::move (r)); if (getWidth() > 0) resized(); repaint();
}
void BrowsePanel::detail()
{
    const auto* e = chosen(); const auto there = e != nullptr, own = there && e->factory < 0; for (juce::Component* c : std::initializer_list<juce::Component*> { &heart, &stars, &tags, &remark }) c->setEnabled (there); finder.setVisible (own); trash.setVisible (own);
    heart.setToggleState (there && e->favourite, juce::dontSendNotification); stars.show (there ? e->stars : 0); tags.setText (there ? e->tags.joinIntoString (", ") : juce::String(), false); remark.setText (there ? e->remark : juce::String(), false); repaint();
}
template <typename Do> void BrowsePanel::mark (const juce::String& id, Do&& change)
{ if (catalog.find (id) == nullptr) return; const auto fine = catalog.mark (id, change); message = fine ? juce::String() : juce::String ("Could not write Marks.xml"); refresh(); detail(); }
/** Mots et remarques s'écrivent quand on quitte leur case. */
void BrowsePanel::writeText()
{
    const auto* e = chosen(); if (e == nullptr) return; const auto t = Catalog::cleanTags (tags.getText()); const auto r = remark.getText(); if (t == e->tags && r == e->remark) return;
    mark (current, [&] (auto& x) { x.tags = t; x.remark = r; });
}

void BrowsePanel::pick (int row)
{ if (! juce::isPositiveAndBelow (row, (int) shown.size())) return; writeText(); if (! juce::isPositiveAndBelow (row, (int) shown.size())) return; const auto e = catalog.all[(size_t) shown[(size_t) row]]; current = e.id; list.selectRow (row); if (onLoad) onLoad (e); detail(); }
void BrowsePanel::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (e.x > 30) { pick (row); return; } const auto id = catalog.all[(size_t) shown[(size_t) row]].id; mark (id, [] (auto& x) { x.favourite = ! x.favourite; });
}
bool BrowsePanel::keyPressed (const juce::KeyPress& k, juce::Component*)
{
    if (k == juce::KeyPress::escapeKey) { if (catalog.filter.text.isNotEmpty()) { search.setText ({}, false); catalog.filter.text.clear(); refresh(); } else close(); return true; }
    if (k == juce::KeyPress::returnKey) { if (list.getSelectedRow() < 0 && ! shown.empty()) pick (0); close(); return true; }
    if (k == juce::KeyPress::downKey || k == juce::KeyPress::upKey) { const auto now = list.getSelectedRow(), n = (int) shown.size(); if (n > 0) pick (now < 0 ? 0 : juce::jlimit (0, n - 1, now + (k == juce::KeyPress::downKey ? 1 : -1))); return true; }
    return false;
}

void BrowsePanel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, (int) shown.size())) return; const auto& e = catalog.all[(size_t) shown[(size_t) row]]; auto a = juce::Rectangle<int> (w, h).toFloat().reduced (0, 1);
    if (selected) { g.setColour (palette.accent.withAlpha (0.28f)); g.fillRoundedRectangle (a, 5); g.setColour (palette.accent); g.drawRoundedRectangle (a.reduced (0.5f), 5, 1); } else if (row % 2 == 0) { g.setColour (palette.night.withAlpha (0.3f)); g.fillRoundedRectangle (a, 5); }
    const auto spot = a.removeFromLeft (30).withSizeKeepingCentre (13, 13); g.setColour (e.favourite ? spark : palette.seam); g.fillPath (glyph (Glyph::spark), juce::AffineTransform::scale (13).translated (spot.getX(), spot.getY()));
    Stars::draw (g, a.removeFromRight (84).reduced (8, 6), e.stars); g.setColour (palette.text); g.setFont (font (13.0f, selected)); g.drawText (e.name, a.removeFromLeft (170), juce::Justification::centredLeft);
    g.setColour (palette.accent); g.setFont (font (11.5f)); g.drawText (e.category, a.removeFromLeft (84), juce::Justification::centredLeft); g.setColour (palette.soft); g.drawText (e.tags.joinIntoString (", "), a, juce::Justification::centredLeft);
}

void BrowsePanel::paint (juce::Graphics& g)
{
    frame.paint (g, getLocalBounds(), 0, [this] (juce::Graphics& b) { shared::style::drawBackground (b, getLocalBounds().toFloat(), palette); shared::style::drawCard (b, getLocalBounds().toFloat(), palette); });
    const auto* e = chosen(); auto a = about; g.setColour (palette.text); g.setFont (font (18.0f, true)); g.drawText (e != nullptr ? e->name : juce::String ("Unsaved sound"), a.removeFromTop (24), juce::Justification::centredLeft);
    g.setColour (palette.soft); g.setFont (font (12.0f)); g.drawText (e == nullptr ? juce::String ("Save it to rate it and write notes") : e->category + (e->factory >= 0 ? ", factory" : ", yours"), a.removeFromTop (18), juce::Justification::centredLeft);
    g.drawText ("Rating", stars.getX(), stars.getY() - 18, 100, 16, juce::Justification::centredLeft); g.drawText ("Tags", tags.getX(), tags.getY() - 18, 100, 16, juce::Justification::centredLeft); g.drawText ("Notes", remark.getX(), remark.getY() - 18, 100, 16, juce::Justification::centredLeft);
    const auto said = message.isNotEmpty() ? message : catalog.problem; g.setColour (said.isNotEmpty() ? spark : palette.soft); g.drawText (said.isNotEmpty() ? said : juce::String ((int) shown.size()) + (shown.size() == 1 ? " preset" : " presets") + ". A click loads it, the arrows go to the next one", count, juce::Justification::centredLeft);
    if (shown.empty()) { g.setColour (palette.soft); g.setFont (font (14.0f)); g.drawText ("Nothing matches these filters", list.getBounds(), juce::Justification::centred); }
}
void BrowsePanel::resized()
{
    auto a = getLocalBounds().reduced (14, 12); auto left = a.removeFromLeft (180); a.removeFromLeft (14); auto right = a.removeFromRight (290); a.removeFromRight (16);
    auto foot = left.removeFromBottom (26); clear.setBounds (foot); left.removeFromBottom (8); side.setBounds (left);
    auto top = a.removeFromTop (28); order.setBounds (top.removeFromRight (120)); top.removeFromRight (8); search.setBounds (top); a.removeFromTop (9); const auto h = cloud.needed (a.getWidth()); cloud.setBounds (a.removeFromTop (h)); a.removeFromTop (9); count = a.removeFromBottom (20); list.setBounds (a);
    auto r = right.removeFromTop (28); done.setBounds (r.removeFromRight (28)); r.removeFromRight (6); file.setBounds (r.removeFromRight (92)); r.removeFromRight (6); keep.setBounds (r.removeFromRight (92)); right.removeFromTop (16);
    about = right.removeFromTop (46); right.removeFromTop (8); heart.setBounds (right.removeFromTop (28).removeFromLeft (110)); right.removeFromTop (30); stars.setBounds (right.removeFromTop (24).removeFromLeft (130)); right.removeFromTop (28); tags.setBounds (right.removeFromTop (28)); right.removeFromTop (28);
    auto last = right.removeFromBottom (28); right.removeFromBottom (10); finder.setBounds (last.removeFromLeft (141)); last.removeFromLeft (8); trash.setBounds (last); remark.setBounds (right);
}
}
