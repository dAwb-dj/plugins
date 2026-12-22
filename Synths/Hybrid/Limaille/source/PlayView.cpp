#include "PlayView.h"

namespace limaille
{
juce::Path glyph (Glyph g)
{
    juce::Path p, out; const auto line = [&] (std::initializer_list<juce::Point<float>> pts) { auto first = true; for (const auto q : pts) { if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; } };
    switch (g)
    {
        case Glyph::record: p.addEllipse (0.22f, 0.22f, 0.56f, 0.56f); return p;
        case Glyph::open: line ({ { 0.5f, 0.08f }, { 0.5f, 0.6f } }); line ({ { 0.28f, 0.4f }, { 0.5f, 0.62f }, { 0.72f, 0.4f } }); line ({ { 0.12f, 0.66f }, { 0.12f, 0.9f }, { 0.88f, 0.9f }, { 0.88f, 0.66f } }); break;
        case Glyph::save: line ({ { 0.5f, 0.62f }, { 0.5f, 0.1f } }); line ({ { 0.28f, 0.3f }, { 0.5f, 0.08f }, { 0.72f, 0.3f } }); line ({ { 0.12f, 0.66f }, { 0.12f, 0.9f }, { 0.88f, 0.9f }, { 0.88f, 0.66f } }); break;
        case Glyph::undo: line ({ { 0.34f, 0.12f }, { 0.12f, 0.34f }, { 0.34f, 0.56f } }); p.startNewSubPath (0.14f, 0.34f); p.lineTo (0.6f, 0.34f); p.cubicTo (0.96f, 0.34f, 0.96f, 0.88f, 0.6f, 0.88f); p.lineTo (0.34f, 0.88f); break;
        case Glyph::clear: line ({ { 0.2f, 0.2f }, { 0.8f, 0.8f } }); line ({ { 0.8f, 0.2f }, { 0.2f, 0.8f } }); break;
        case Glyph::copy: p.addRectangle (0.12f, 0.12f, 0.52f, 0.52f); line ({ { 0.78f, 0.36f }, { 0.88f, 0.36f }, { 0.88f, 0.88f }, { 0.36f, 0.88f }, { 0.36f, 0.78f } }); break;
        case Glyph::add: line ({ { 0.5f, 0.14f }, { 0.5f, 0.86f } }); line ({ { 0.14f, 0.5f }, { 0.86f, 0.5f } }); break;
        case Glyph::remove: line ({ { 0.14f, 0.5f }, { 0.86f, 0.5f } }); break;
        case Glyph::left: line ({ { 0.64f, 0.16f }, { 0.3f, 0.5f }, { 0.64f, 0.84f } }); break;
        case Glyph::right: line ({ { 0.36f, 0.16f }, { 0.7f, 0.5f }, { 0.36f, 0.84f } }); break;
        case Glyph::pen: line ({ { 0.14f, 0.86f }, { 0.22f, 0.6f }, { 0.68f, 0.14f }, { 0.86f, 0.32f }, { 0.4f, 0.78f }, { 0.14f, 0.86f } }); break;
        case Glyph::redo: p = glyph (Glyph::undo); p.applyTransform (juce::AffineTransform::scale (-1, 1).translated (1, 0)); return p;
        case Glyph::spark: for (int i = 0; i < 4; ++i) { const auto t = (float) i * 0.7854f; const juce::Point<float> way { std::cos (t), std::sin (t) }, mid { 0.5f, 0.5f }; const auto far = i % 2 == 0 ? 0.44f : 0.3f; line ({ mid - way * far, mid + way * far }); } break;
    }
    juce::PathStrokeType (0.12f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (out, p); return out;
}

void GlyphButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f); const auto on = getToggleState(); const auto red = shape == Glyph::record;
    g.setColour (on ? (red ? juce::Colour (0xffd94f45) : palette.accent) : palette.night.withAlpha (down ? 0.9f : 0.65f)); g.fillRoundedRectangle (area, 5); g.setColour (over ? palette.edge : palette.seam); g.drawRoundedRectangle (area, 5, 1);
    const auto ink = ! isEnabled() ? palette.edge : on ? palette.night : over ? palette.text : palette.soft; auto r = area; const auto text = getButtonText(); const auto side = juce::jmin (12.0f, area.getHeight() - 8);
    auto spot = text.isEmpty() ? r.withSizeKeepingCentre (side, side) : r.removeFromLeft (side + 12).withSizeKeepingCentre (side, side);
    g.setColour (red && ! on && isEnabled() ? juce::Colour (0xffe8685e) : ink); g.fillPath (glyph (shape), juce::AffineTransform::scale (spot.getWidth(), spot.getHeight()).translated (spot.getX(), spot.getY()));
    if (text.isNotEmpty()) { g.setColour (ink); g.setFont (font (12.0f)); g.drawText (text, r.withTrimmedRight (4), juce::Justification::centredLeft); }
}

Field::Field (const char* name, double low, double high, double step, double home, Text t, const char* help, std::function<void (double)> use)
{
    setName (name); setTitle (name); setTooltip (help); textFromValueFunction = std::move (t); setSliderStyle (juce::Slider::LinearBar); setTextBoxStyle (juce::Slider::NoTextBox, false, 60, 14); setSliderSnapsToMousePosition (false); setMouseDragSensitivity (180);
    setRange (low, high, step); setDoubleClickReturnValue (true, home); setValue (home, juce::dontSendNotification); onValueChange = [this, act = std::move (use)] { act (getValue()); };
}
Pick::Pick (const char* name, const std::vector<std::string>& items, const char* help, std::function<void (int)> use)
{ for (size_t i = 0; i < items.size(); ++i) addItem (items[i], (int) i + 1); setTitle (name); setTooltip (help); onChange = [this, act = std::move (use)] { if (getSelectedId() > 0) act (getSelectedId() - 1); }; }

//==============================================================================
static constexpr float laneTall[] { 22, 22, 46, 76, 44, 44, 26 }; static constexpr const char* laneNames[] { "Step", "Key", "Shift", "Velocity", "Length", "Chance", "Repeat" };
juce::Rectangle<float> ArpView::cell (int l, int step, int count) const
{
    const auto a = getLocalBounds().toFloat().reduced (8, 6).withTrimmedLeft (56); auto all = 0.0f, before = 0.0f; for (int i = 0; i < laneCount; ++i) { if (i < l) before += laneTall[i]; all += laneTall[i]; }
    const auto k = (a.getHeight() - 4.0f * (laneCount - 1)) / all, w = a.getWidth() / (float) count; return { a.getX() + w * (float) step, a.getY() + before * k + 4.0f * (float) l, w, laneTall[l] * k };
}
void ArpView::paint (juce::Graphics& g)
{
    const auto a = plugin.arp (slot); const auto now = plugin.player.step.load();
    drawing.paint (g, getLocalBounds(), state(), [&] (juce::Graphics& b)
    {
        drawBack (b);
        for (int l = 0; l < laneCount; ++l)
        {
            b.setColour (palette.soft); b.setFont (font (11.0f)); b.drawText (laneNames[l], cell (l, 0, a.length).withX (12).withWidth (52), juce::Justification::centredLeft);
            for (int i = 0; i < a.length; ++i)
            {
                const auto& s = a.steps[(size_t) i]; const auto c = cell (l, i, a.length).reduced (1.5f, 0); const auto lit = s.on; const auto ink = lit ? palette.accent : palette.edge;
                b.setColour (i % 4 == 0 ? palette.night.withAlpha (0.55f) : palette.night.withAlpha (0.32f)); b.fillRoundedRectangle (c, 3);
                const auto bar = [&] (float v) { b.setColour (ink.withAlpha (0.8f)); b.fillRoundedRectangle (c.withTrimmedTop (c.getHeight() * (1 - v)), 3); };
                const auto word = [&] (const juce::String& t, juce::Colour k) { b.setColour (k); b.setFont (font (11.0f, true)); b.drawFittedText (t, c.toNearestInt(), juce::Justification::centred, 1, 0.6f); };
                switch (l)
                {
                    case play: if (lit) { b.setColour (palette.accent); b.fillRoundedRectangle (c, 3); } word (juce::String (i + 1), lit ? palette.night : palette.edge); break;
                    case key: word (s.key == 0 ? juce::String ("-") : juce::String (s.key), s.key == 0 ? palette.edge : lit ? spark : palette.edge); break;
                    case shift: { const auto y = c.getCentreY(), h = c.getHeight() * 0.5f * (float) s.shift / 24; b.setColour (palette.seam); b.fillRect (c.withHeight (1).withY (y)); if (s.shift != 0) { b.setColour (ink.withAlpha (0.8f)); b.fillRoundedRectangle (c.withY (juce::jmin (y, y - h)).withHeight (std::abs (h)), 2); word ((s.shift > 0 ? "+" : "") + juce::String (s.shift), palette.text); } break; }
                    case velocity: bar (s.velocity); break;
                    case gate: bar (s.gate / 2); break;
                    case chance: bar (s.chance); break;
                    default: if (s.ratchet > 1) { b.setColour (lit ? spark : palette.edge); const auto w = c.getWidth() / (float) s.ratchet; for (int r = 0; r < s.ratchet; ++r) b.fillRoundedRectangle (c.getX() + w * (float) r + 0.7f, c.getY() + 4, juce::jmax (1.0f, w - 1.4f), c.getHeight() - 8, 1); } else word ("1", palette.edge); break;
                }
            }
        }
    });
    if (now >= 0 && now < a.length && plugin.slotNow (false) == slot) { auto c = cell (0, now, a.length).getUnion (cell (laneCount - 1, now, a.length)); g.setColour (spark); g.drawRoundedRectangle (c.reduced (0.5f), 3, 1.5f); }
}
void ArpView::follow()
{ const auto n = plugin.player.step.load(); const auto count = plugin.arp (slot).length; moveMark (n >= 0 && n < count && plugin.slotNow (false) == slot ? cell (0, n, count).getUnion (cell (laneCount - 1, n, count)).expanded (2) : juce::Rectangle<float>()); }

void ArpView::touch (juce::Point<float> at, bool first)
{
    auto a = plugin.arp (slot); const auto was = a; const auto c0 = cell (0, 0, a.length); const auto i = juce::jlimit (0, a.length - 1, (int) ((at.x - c0.getX()) / c0.getWidth()));
    if (first) { lane = -1; if (at.x < c0.getX()) return; for (int l = 0; l < laneCount; ++l) if (const auto c = cell (l, i, a.length); at.y >= c.getY() - 2 && at.y <= c.getBottom() + 2) lane = l; }
    if (lane < 0) return; auto& s = a.steps[(size_t) i]; const auto c = cell (lane, i, a.length); const auto v = juce::jlimit (0.0f, 1.0f, (c.getBottom() - at.y) / c.getHeight());
    switch (lane)
    {
        case play: if (first) raising = ! s.on; s.on = raising; break;
        case key: if (first) s.key = (s.key + 1) % 9; break;
        case shift: s.shift = juce::roundToInt ((2 * v - 1) * 24); break;
        case velocity: s.velocity = std::round (v * 100) / 100; break;
        case gate: s.gate = juce::jmax (0.05f, std::round (v * 40) / 20); break;
        case chance: s.chance = std::round (v * 20) / 20; break;
        default: if (first) s.ratchet = s.ratchet % 8 + 1; break;
    }
    if (a.text() != was.text()) plugin.setArp (slot, a);
}
void ArpView::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && onEdit)
    {
        // Le clic droit choisit une touche ou un nombre de répétitions sans passer par toutes les valeurs.
        const auto a = plugin.arp (slot); const auto c0 = cell (0, 0, a.length); const auto i = juce::jlimit (0, a.length - 1, (int) ((e.position.x - c0.getX()) / c0.getWidth())); const auto keys = cell (key, i, a.length).contains (e.position); if (! keys && ! cell (ratchet, i, a.length).contains (e.position)) return;
        juce::PopupMenu m; for (int k = keys ? 0 : 1; k <= 8; ++k) m.addItem (keys ? (k == 0 ? juce::String ("Follow the shape") : "Held key " + juce::String (k)) : juce::String (k) + (k == 1 ? " hit" : " hits"), true, k == (keys ? a.steps[(size_t) i].key : a.steps[(size_t) i].ratchet), [this, i, k, keys] { onEdit(); auto b = plugin.arp (slot); (keys ? b.steps[(size_t) i].key : b.steps[(size_t) i].ratchet) = k; plugin.setArp (slot, b); });
        lane = -1; m.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withParentComponent (getTopLevelComponent())); return;
    }
    if (onEdit) onEdit(); touch (e.position, true);
}
void ArpView::mouseDrag (const juce::MouseEvent& e) { if (lane >= 0) touch (e.position, false); }
void ArpView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (lane < shift || lane == ratchet) return; // pas et touches : le clic simple suffit, il ne doit pas compter double
    auto a = plugin.arp (slot); const auto c0 = cell (0, 0, a.length); auto& s = a.steps[(size_t) juce::jlimit (0, a.length - 1, (int) ((e.position.x - c0.getX()) / c0.getWidth()))];
    if (lane == shift) s.shift = 0; else if (lane == velocity) s.velocity = 1; else if (lane == gate) s.gate = 1; else s.chance = 1; plugin.setArp (slot, a); lane = -1;
}

//==============================================================================
void RollView::centre()
{ const auto c = plugin.phrase (juce::jmax (0, slot)); if (c.notes.empty()) { low = 48; return; } auto a = 127, b = 0; for (const auto& n : c.notes) { a = juce::jmin (a, n.note); b = juce::jmax (b, n.note); } low = juce::jlimit (0, 128 - rows, (a + b) / 2 - rows / 2); }

void RollView::paint (juce::Graphics& g)
{
    if (slot < 0) return; const auto c = plugin.phrase (slot); const auto r = roll(), s = strip();
    const auto& picked = late.empty() ? chosen : late; const auto isPicked = [&] (int i) { return std::find (picked.begin(), picked.end(), i) != picked.end(); }; auto key = state(); for (const auto i : picked) key = key * 31 + i + 1;
    drawing.paint (g, getLocalBounds(), key, [&] (juce::Graphics& b)
    {
        drawBack (b); const auto tall = r.getHeight() / (float) rows; const auto root = (int) plugin.plain (playAt + play::root), scale = (int) plugin.plain (playAt + play::scale);
        for (int i = 0; i < rows; ++i)
        {
            const auto n = low + i, tone = n % 12; const auto black = juce::MidiMessage::isMidiNoteBlack (n), inside = inScale (n, root, scale) == n; const juce::Rectangle<float> row (r.getX(), yOf (n), r.getWidth(), tall);
            b.setColour (inside ? (black ? palette.night.withAlpha (0.45f) : palette.night.withAlpha (0.2f)) : palette.night.withAlpha (0.8f)); b.fillRect (row.withTrimmedBottom (0.6f));
            const auto k = row.withX (6).withWidth (30); b.setColour (black ? juce::Colour (0xff1b2026) : juce::Colour (0xffb4bec8)); b.fillRect (k.withTrimmedBottom (0.8f)); if (tone == 0) { b.setColour (palette.panel); b.setFont (font (juce::jmin (10.0f, tall + 1.5f), true)); b.drawText (juce::MidiMessage::getMidiNoteName (n, true, true, 3), k.withTrimmedRight (3), juce::Justification::centredRight); }
        }
        const auto step = c.length / juce::jmax (0.0625f, grid) * 1.0f > r.getWidth() / 5 ? 1.0f : juce::jmax (0.0625f, grid);
        for (int i = 0; (float) i * step <= c.length + 0.001f; ++i) { const auto at = (float) i * step; const auto bar = std::abs (at / 4 - std::round (at / 4)) < 0.001f, beat = std::abs (at - std::round (at)) < 0.001f; b.setColour (palette.edge.withAlpha (bar ? 0.9f : beat ? 0.45f : 0.18f)); for (const auto& z : { r, s }) b.fillRect (xOf (at, c), z.getY(), 1.0f, z.getHeight()); }
        {
            juce::Graphics::ScopedSaveState keep (b); b.reduceClipRegion (r.toNearestInt());
            for (int i = 0; i < (int) c.notes.size(); ++i) { const auto& n = c.notes[(size_t) i]; if (n.start >= c.length) continue; const auto box2 = juce::Rectangle<float> (xOf (n.start, c), yOf (n.note), juce::jmax (3.0f, n.length / c.length * r.getWidth()) - 1, tall - 0.8f); b.setColour ((isPicked (i) ? spark : palette.accent).withAlpha (0.45f + 0.55f * n.velocity)); b.fillRoundedRectangle (box2, 2); b.setColour (palette.night.withAlpha (0.6f)); b.fillRect (box2.withLeft (box2.getRight() - 2).reduced (0, 2)); }
        }
        b.setColour (palette.night.withAlpha (0.4f)); b.fillRect (s); b.setColour (palette.soft); b.setFont (font (10.5f)); b.drawFittedText (lane == 0 ? juce::String ("Vel") : "M" + juce::String (lane), juce::Rectangle<float> (6, s.getY(), 30, 16).toNearestInt(), juce::Justification::centred, 1);
        if (lane == 0) for (int i = 0; i < (int) c.notes.size(); ++i) { const auto& n = c.notes[(size_t) i]; if (n.start >= c.length) continue; const auto x = xOf (n.start, c) + 1, y = s.getBottom() - n.velocity * s.getHeight(); b.setColour (isPicked (i) ? spark : palette.accent); b.fillRect (x, y, 2.0f, s.getBottom() - y); b.fillEllipse (x - 2, y - 2, 6, 6); }
        else
        {
            const auto& l = c.lanes[(size_t) lane - 1]; const auto spot = [&] (ClipPoint p) { return juce::Point<float> (xOf (p.x, c), s.getBottom() - p.y * s.getHeight()); };
            if (l.empty()) { b.setColour (palette.edge); b.setFont (font (12.0f)); b.drawText ("Click to add a point: the clip then moves " + plugin.macroName (lane - 1), s, juce::Justification::centred); }
            else { juce::Path p; p.startNewSubPath (s.getX(), spot (l.front()).y); for (const auto& q : l) p.lineTo (spot (q)); p.lineTo (s.getRight(), spot (l.back()).y); juce::Graphics::ScopedSaveState keep (b); b.reduceClipRegion (s.toNearestInt().expanded (4)); b.setColour (spark); b.strokePath (p, juce::PathStrokeType (1.6f)); for (const auto& q : l) b.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (spot (q))); }
        }
    });
    if (act == Act::box) { g.setColour (spark.withAlpha (0.15f)); g.fillRect (box); g.setColour (spark); g.drawRect (box, 1); }
    if (const auto x = plugin.player.position.load(); x >= 0 && plugin.slotNow (true) == slot) { g.setColour (palette.text); g.fillRect (xOf (juce::jmin (x, c.length), c), r.getY(), 1.5f, s.getBottom() - r.getY()); }
}
void RollView::follow()
{ const auto x = plugin.player.position.load(); if (slot < 0) return; moveMark (x >= 0 && plugin.slotNow (true) == slot ? juce::Rectangle<float> (xOf (x, plugin.phrase (slot)) - 2, roll().getY(), 6, strip().getBottom() - roll().getY()) : juce::Rectangle<float>()); }

int RollView::find (juce::Point<float> p, const Phrase& c) const
{ const auto n = noteAt (p.y); const auto b = beatAt (p.x, c), slack = 3 * c.length / roll().getWidth(); for (int i = (int) c.notes.size(); --i >= 0;) { const auto& q = c.notes[(size_t) i]; if (q.note == n && b >= q.start - 0.3f * slack && b <= juce::jmax (q.start + q.length, q.start + slack)) return i; } return -1; }

void RollView::mouseMove (const juce::MouseEvent& e)
{
    if (slot < 0) return; const auto c = plugin.phrase (slot); auto kind = juce::MouseCursor::NormalCursor;
    if (roll().contains (e.position)) if (const auto i = find (e.position, c); i >= 0) { const auto& n = c.notes[(size_t) i]; kind = xOf (n.start + n.length, c) - e.position.x < juce::jmin (7.0f, 0.35f * n.length / c.length * roll().getWidth()) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::DraggingHandCursor; }
    setMouseCursor (kind);
}

void RollView::mouseDown (const juce::MouseEvent& e)
{
    if (slot < 0) return; grabKeyboardFocus(); act = Act::none; touched = false; auto c = plugin.phrase (slot); before = c; from = e.position; const auto touch = [this] { if (! touched && onEdit) onEdit(); touched = true; };
    if (strip().expanded (3, 4).contains (e.position))
    {
        const auto x = juce::jlimit (0.0f, c.length, beatAt (e.position.x, c)), y = juce::jlimit (0.0f, 1.0f, (strip().getBottom() - e.position.y) / strip().getHeight());
        if (lane == 0) { act = Act::velocity; mouseDrag (e); return; }
        auto& l = c.lanes[(size_t) lane - 1]; held = -1; for (int i = 0; i < (int) l.size(); ++i) if (std::abs (xOf (l[(size_t) i].x, c) - e.position.x) < 7 && std::abs (strip().getBottom() - l[(size_t) i].y * strip().getHeight() - e.position.y) < 9) held = i;
        if (e.mods.isPopupMenu()) { if (held >= 0) { touch(); l.erase (l.begin() + held); plugin.setPhrase (slot, c); } held = -1; return; }
        touch(); if (held < 0) { const auto at = snap (x); held = 0; while (held < (int) l.size() && l[(size_t) held].x <= at) ++held; l.insert (l.begin() + held, { at, y }); plugin.setPhrase (slot, c); }
        before = c; act = Act::point; return;
    }
    if (! roll().contains (e.position)) return;
    const auto i = find (e.position, c);
    if (e.mods.isPopupMenu()) { if (i >= 0) { if (! isChosen (i)) chosen = { i }; erase(); } return; }
    if (e.mods.isShiftDown()) { act = Act::box; box = { from, from }; return; }
    if (i >= 0)
    {
        if (! isChosen (i)) chosen = { i }; held = i; const auto& n = c.notes[(size_t) i];
        act = xOf (n.start + n.length, c) - e.position.x < juce::jmin (7.0f, 0.35f * n.length / c.length * roll().getWidth()) ? Act::stretch : Act::move;
    }
    else
    {
        if ((int) c.notes.size() >= clipNotes) return; touch(); const auto start = juce::jlimit (0.0f, c.length, grid > 0 ? std::floor (beatAt (e.position.x, c) / grid) * grid : beatAt (e.position.x, c)); const ClipNote n { start, grid > 0 ? grid : 0.25f, juce::jlimit (0, 127, noteAt (e.position.y)), 0.8f };
        c.notes.push_back (n); c.tidy(); held = 0; for (int k = 0; k < (int) c.notes.size(); ++k) if (c.notes[(size_t) k].start == n.start && c.notes[(size_t) k].note == n.note) held = k; chosen = { held }; plugin.setPhrase (slot, c); before = c; act = Act::stretch;
    }
    repaint();
}

void RollView::mouseDrag (const juce::MouseEvent& e)
{
    if (act == Act::none || slot < 0) return; const auto touch = [this] { if (! touched && onEdit) onEdit(); touched = true; };
    if (act == Act::box)
    {
        box = juce::Rectangle<float> (from, e.position).getIntersection (roll()); chosen.clear(); const auto c = plugin.phrase (slot);
        for (int i = 0; i < (int) c.notes.size(); ++i) { const auto& n = c.notes[(size_t) i]; if (box.intersects (juce::Rectangle<float> (xOf (n.start, c), yOf (n.note), juce::jmax (2.0f, n.length / c.length * roll().getWidth()), roll().getHeight() / (float) rows))) chosen.push_back (i); } repaint(); return;
    }
    auto c = before; const auto shift = (e.position.x - from.x) / roll().getWidth() * c.length, y = juce::jlimit (0.0f, 1.0f, (strip().getBottom() - e.position.y) / strip().getHeight());
    if (act == Act::velocity)
    {
        c = plugin.phrase (slot); auto best = 9.0f; for (const auto& n : c.notes) best = juce::jmin (best, std::abs (xOf (n.start, c) - e.position.x)); if (best >= 9) return;
        touch(); for (int i = 0; i < (int) c.notes.size(); ++i) if (auto& n = c.notes[(size_t) i]; std::abs (xOf (n.start, c) - e.position.x) <= best + 0.5f && (chosen.size() < 2 || isChosen (i) || ! isChosen (find ({ xOf (n.start, c), yOf (n.note) + 1 }, c)))) n.velocity = juce::jmax (0.01f, y);
        plugin.setPhrase (slot, c); return;
    }
    if (act == Act::point)
    { auto& l = c.lanes[(size_t) lane - 1]; if (held < 0 || held >= (int) l.size()) return; auto& p = l[(size_t) held]; const auto a = held > 0 ? l[(size_t) held - 1].x : 0.0f, b = held + 1 < (int) l.size() ? l[(size_t) held + 1].x : c.length; p = { juce::jlimit (a, juce::jmax (a, b), snap (beatAt (e.position.x, c))), y }; plugin.setPhrase (slot, c); return; }

    // Déplacer ou étirer : le calcul part toujours de l'état au clic, rien ne se cumule. L'ordre des notes ne change qu'au relâchement.
    if (held < 0 || held >= (int) c.notes.size()) return;
    if (act == Act::move)
    {
        const auto& h = before.notes[(size_t) held]; auto dx = grid > 0 && ! e.mods.isCommandDown() ? snap (h.start + shift) - h.start : shift; auto dy = noteAt (e.position.y) - noteAt (from.y); auto first = 1.0e9f, last = 0.0f; auto lowest = 127, highest = 0;
        for (const auto i : chosen) { const auto& n = before.notes[(size_t) i]; first = juce::jmin (first, n.start); last = juce::jmax (last, n.start); lowest = juce::jmin (lowest, n.note); highest = juce::jmax (highest, n.note); }
        dx = juce::jlimit (-first, juce::jmax (-first, c.length - last - 0.01f), dx); dy = juce::jlimit (-lowest, 127 - highest, dy); if (dx == 0 && dy == 0 && ! touched) return; touch(); for (const auto i : chosen) { auto& n = c.notes[(size_t) i]; n.start += dx; n.note += dy; }
    }
    else
    {
        const auto& h = before.notes[(size_t) held]; const auto end = beatAt (e.position.x, c), to = grid > 0 && ! e.mods.isCommandDown() ? snap (end) : end, more = to - h.start - h.length; if (std::abs (more) < 1.0e-5f && ! touched) return;
        touch(); for (const auto i : chosen) { auto& n = c.notes[(size_t) i]; n.length = juce::jmax (grid > 0 ? juce::jmin (grid, n.length) : 0.03f, n.length + more); }
    }
    // Les notes choisies restent choisies une fois remises dans l'ordre.
    std::vector<std::pair<ClipNote, bool>> marked; for (int i = 0; i < (int) c.notes.size(); ++i) marked.push_back ({ c.notes[(size_t) i], isChosen (i) }); const auto lead = c.notes[(size_t) held];
    std::stable_sort (marked.begin(), marked.end(), [] (const auto& p, const auto& q) { return p.first.start < q.first.start; }); const auto stay = chosen; const auto was = held; chosen.clear();
    for (size_t i = 0; i < marked.size(); ++i) { if (marked[i].second) chosen.push_back ((int) i); if (marked[i].first.start == lead.start && marked[i].first.note == lead.note) held = (int) i; } plugin.setPhrase (slot, c); repaint(); late = chosen; chosen = stay; held = was;
}
void RollView::mouseUp (const juce::MouseEvent&) { if ((act == Act::move || act == Act::stretch) && touched && ! late.empty()) chosen = late; late.clear(); act = Act::none; held = -1; repaint(); }

void RollView::erase()
{
    if (chosen.empty() || slot < 0) return; if (onEdit) onEdit(); auto c = plugin.phrase (slot); std::vector<ClipNote> kept; for (int i = 0; i < (int) c.notes.size(); ++i) if (! isChosen (i)) kept.push_back (c.notes[(size_t) i]); c.notes = kept; chosen.clear(); plugin.setPhrase (slot, c); repaint();
}
bool RollView::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) { if (chosen.empty()) return false; erase(); return true; }
    if (k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) { chosen.clear(); for (int i = 0; i < (int) plugin.phrase (slot).notes.size(); ++i) chosen.push_back (i); repaint(); return true; } return false;
}
void RollView::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{ wheel += w.deltaY * 24; const auto n = (int) wheel; if (n == 0) return; wheel -= (float) n; low = juce::jlimit (0, 128 - rows, low + n); repaint(); }

//==============================================================================
void SlotRow::tick() { const auto now = shared::style::keyOf (plugin.drawings.load(), plugin.slotNow (clips)); if (now != shown) { shown = now; repaint(); } }
void SlotRow::paint (juce::Graphics& g)
{
    const auto w = (float) getWidth() / slotsPerBank; const auto now = plugin.slotNow (clips);
    for (int i = 0; i < slotsPerBank; ++i)
    {
        const auto c = juce::Rectangle<float> (w * (float) i, 0, w, (float) getHeight()).reduced (1.5f, 0.5f); const auto on = i == now, full = plugin.state.state.hasProperty (Processor::key (clips ? "clip" : "arp", i));
        g.setColour (on ? palette.accent : palette.night.withAlpha (0.65f)); g.fillRoundedRectangle (c, 4); g.setColour (palette.seam); g.drawRoundedRectangle (c, 4, 1);
        g.setColour (on ? palette.night : full ? palette.text : palette.edge); g.setFont (font (12.0f, true)); g.drawText (juce::String (i + 1), c, juce::Justification::centred); if (full && ! on) { g.setColour (spark); g.fillEllipse (c.getRight() - 7, c.getY() + 3, 4, 4); }
    }
}
void SlotRow::mouseDown (const juce::MouseEvent& e)
{
    const auto i = juce::jlimit (0, slotsPerBank - 1, e.x * slotsPerBank / juce::jmax (1, getWidth())); plugin.record (false);
    if (! e.mods.isPopupMenu()) { plugin.change (playAt + (clips ? play::clip : play::arp), (float) i); return; }
    // Le presse-papiers du système : un motif passe ainsi d'un exemplaire du synthé à l'autre.
    const auto name = Processor::key (clips ? "clip" : "arp", i); const juce::String mark = clips ? "limaille clip:" : "limaille arp:"; const auto held = juce::SystemClipboard::getTextFromClipboard(); juce::PopupMenu m;
    m.addItem ("Copy", [this, i, mark] { juce::SystemClipboard::copyTextToClipboard (mark + juce::String (clips ? plugin.phrase (i).text() : plugin.arp (i).text())); });
    m.addItem ("Paste", held.startsWith (mark), false, [this, i, held, mark] { const auto t = held.substring (mark.length()).toStdString(); if (clips) plugin.setPhrase (i, Phrase::parse (t)); else plugin.setArp (i, Arp::parse (t)); });
    m.addItem ("Clear", plugin.state.state.hasProperty (name), false, [this, name] { plugin.state.state.removeProperty (name, nullptr); });
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withParentComponent (getTopLevelComponent()));
}
}
