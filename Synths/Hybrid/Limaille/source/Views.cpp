#include "Views.h"
#include <set>

namespace limaille
{
using shared::style::keyOf;

//==============================================================================
Control::Control (Processor& p, int index, juce::String name, Kind k) : plugin (p), param (index), kind (k), title (std::move (name))
{
    const auto& spec = specs()[(size_t) index];
    dial.setLookAndFeel (&look.getObject());
    dial.setName (title); dial.setTitle (p.title (index));
    dial.setSliderStyle (kind == Kind::knob ? juce::Slider::RotaryHorizontalVerticalDrag : juce::Slider::LinearBar);
    dial.setTextBoxStyle (kind == Kind::knob ? juce::Slider::TextBoxBelow : juce::Slider::NoTextBox, false, 60, 14);
    if (kind == Kind::bar) dial.setSliderSnapsToMousePosition (false);
    dial.setMouseDragSensitivity (180);
    addAndMakeVisible (dial); addChildComponent (depth);
    attachment = std::make_unique<juce::SliderParameterAttachment> (p.parameter (index), dial);
    dial.setDoubleClickReturnValue (true, spec.def);
    const auto full = index >= fxAt && index < busAt ? p.family (index) + ": " + p.title (index) : p.title (index); dial.setTooltip (spec.target > 0 ? full + ". Drag an LFO, an envelope or a macro onto it to make it move, or right-click" : full);
    setBufferedToImage (true);
    refresh (true);
}

void Control::resized()
{
    auto area = getLocalBounds();
    if (kind == Kind::knob) area.removeFromTop (12);
    dial.setBounds (area);
    if (kind == Kind::knob) { const auto round = area.withTrimmedBottom (14).toFloat(); const auto r = 0.5f * juce::jmin (round.getWidth(), round.getHeight()) * 0.8f; depth.setBounds (juce::Rectangle<float> (13, 13).withCentre (round.getCentre().translated (r, -r)).toNearestInt()); }
}

void Control::paint (juce::Graphics& g)
{
    if (kind != Kind::knob) return;
    // Pendant qu'on règle une modulation, sa source et sa quantité prennent la place du nom.
    const auto s = telling && ! slots.empty() ? slots.back() : -1; g.setColour (s >= 0 ? spark : palette.soft); g.setFont (font (12.0f));
    g.drawFittedText (s >= 0 ? juce::String (sourceNames[(size_t) plugin.plain (slotParam (s, slot::source))]) + " " + juce::String (juce::roundToInt (100 * plugin.plain (slotParam (s, slot::amount)))) + "%" : title, getLocalBounds().removeFromTop (13), juce::Justification::centred, 1, 0.75f);
}

void Control::paintOverChildren (juce::Graphics& g)
{
    if (! slots.empty() || aimed || invited) ring (g);
}

/** L'anneau : des grains autour du bouton. Dans l'étendue modulée ils brillent et se couchent dans le sens du mouvement ;
    ailleurs ils restent dressés, comme de la limaille au repos. */
void Control::ring (juce::Graphics& g)
{
    if (kind == Kind::bar)
    {
        const auto area = getLocalBounds().toFloat().reduced (3, 0); if (invited && ! aimed) { g.setColour (spark.withAlpha (0.5f)); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 5, 1); if (slots.empty()) return; } g.setColour (spark);
        if (aimed) { g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 5, 1.5f); return; }
        g.fillRoundedRectangle (area.getX() + area.getWidth() * low, area.getBottom() - 3, juce::jmax (2.0f, area.getWidth() * (high - low)), 2, 1);
        return;
    }
    auto area = dial.getBounds().toFloat().withTrimmedBottom (14);
    const auto radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 1.0f; const auto centre = area.getCentre();
    const auto rotary = dial.getRotaryParameters(); constexpr int grains = 27;
    juce::Path lit, dim;
    for (int i = 0; i < grains; ++i)
    {
        const auto n = (float) i / (grains - 1), angle = rotary.startAngleRadians + n * (rotary.endAngleRadians - rotary.startAngleRadians);
        const auto inside = aimed || (! slots.empty() && n >= low - 0.02f && n <= high + 0.02f);
        const auto tilt = angle + (inside ? juce::MathConstants<float>::halfPi * 0.8f : 0.0f);
        const auto at = centre.getPointOnCircumference (radius, angle); const juce::Point<float> way { std::sin (tilt), -std::cos (tilt) };
        const auto half = inside ? 1.9f : 1.0f;
        (inside ? lit : dim).addLineSegment ({ at - way * half, at + way * half }, inside ? 1.6f : 1.0f);
    }
    g.setColour (invited ? spark.withAlpha (0.6f) : palette.edge); g.fillPath (dim); g.setColour (spark); g.fillPath (lit);
}

void Control::say (bool on) { if (on == telling) return; telling = on; repaint(); }
void Control::Depth::paint (juce::Graphics& g)
{ const auto dot = getLocalBounds().toFloat().withSizeKeepingCentre (7, 7); g.setColour (palette.night); g.fillEllipse (dot.expanded (1.5f)); g.setColour (isMouseOverOrDragging() ? spark.brighter (0.5f) : spark); g.fillEllipse (dot); }
void Control::Depth::mouseDown (const juce::MouseEvent& e)
{
    slot = -1; if (e.mods.isPopupMenu()) { owner.showMenu(); return; } if (owner.slots.empty()) return;
    slot = owner.slots.back(); before = owner.plugin.plain (slotParam (slot, slot::amount)); owner.plugin.parameter (slotParam (slot, slot::amount)).beginChangeGesture(); owner.say (true);
}
void Control::Depth::mouseDrag (const juce::MouseEvent& e)
{ if (slot < 0) return; auto& p = owner.plugin.parameter (slotParam (slot, slot::amount)); p.setValueNotifyingHost (p.convertTo0to1 (juce::jlimit (-1.0f, 1.0f, before + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 150.0f))); owner.repaint(); }
void Control::Depth::mouseUp (const juce::MouseEvent& e)
{ if (slot >= 0) owner.plugin.parameter (slotParam (slot, slot::amount)).endChangeGesture(); slot = -1; if (! getLocalBounds().contains (e.getPosition())) owner.say (false); repaint(); }

void Control::refresh (bool matrixChanged)
{
    if (target() == 0) return;
    if (matrixChanged)
    {
        slots.clear();
        for (int s = 0; s < slotCount; ++s) if (plugin.plain (slotParam (s, slot::source)) > 0.5f && (int) plugin.plain (slotParam (s, slot::target)) == target()) slots.push_back (s);
        depth.setVisible (kind == Kind::knob && ! slots.empty()); juce::StringArray list; for (const auto k : slots) list.add (sourceNames[(size_t) plugin.plain (slotParam (k, slot::source))]);
        depth.setTooltip (list.joinIntoString (", ") + ". Drag up or down to set how much it moves this knob, right-click to remove it");
    }
    if (slots.empty()) { if (shown != 0) { shown = 0; repaint(); } return; }
    const auto base = plugin.parameter (param).getValue(); low = high = base;
    for (const auto s : slots)
    {
        if (plugin.plain (slotParam (s, slot::on)) < 0.5f) continue;
        const auto a = plugin.plain (slotParam (s, slot::amount));
        if (plugin.plain (slotParam (s, slot::bipolar)) > 0.5f) { low -= std::abs (a); high += std::abs (a); } else { low += juce::jmin (0.0f, a); high += juce::jmax (0.0f, a); }
    }
    low = juce::jlimit (0.0f, 1.0f, low); high = juce::jlimit (0.0f, 1.0f, high);
    const auto k = keyOf (low, high, (int) slots.size()); if (k != shown) { shown = k; repaint(); }
}

void Control::showMenu()
{
    juce::PopupMenu menu; menu.addSectionHeader (param >= fxAt && param < busAt ? plugin.family (param) + ": " + plugin.title (param) : plugin.title (param));
    menu.addItem ("Reset", [this] { plugin.change (param, specs()[(size_t) param].def); });
    for (const auto s : slots)
    {
        const auto from = juce::String (sourceNames[(size_t) plugin.plain (slotParam (s, slot::source))]);
        const auto on = plugin.plain (slotParam (s, slot::on)) > 0.5f, both = plugin.plain (slotParam (s, slot::bipolar)) > 0.5f;
        juce::PopupMenu link;
        link.addItem ("Bypass", true, ! on, [this, s, on] { plugin.change (slotParam (s, slot::on), on ? 0.0f : 1.0f); });
        link.addItem ("Bipolar", true, both, [this, s, both] { plugin.change (slotParam (s, slot::bipolar), both ? 0.0f : 1.0f); });
        link.addItem ("Remove", [this, s] { plugin.disconnect (s); });
        menu.addSubMenu (from + "  " + juce::String (juce::roundToInt (100 * plugin.plain (slotParam (s, slot::amount)))) + " %", link);
    }
    if (target() > 0)
    {
        juce::PopupMenu add; const auto group = [&] (const char* name, int from, int to) { juce::PopupMenu m; for (int i = from; i < to; ++i) m.addItem (sourceNames[(size_t) i], [this, i] { plugin.connect (i, target(), 0.25f); }); add.addSubMenu (name, m); };
        group ("LFOs", source::lfo1, source::macro1); group ("Envelopes", source::env1, source::lfo1); group ("Macros", source::macro1, source::velocity); group ("Playing", source::velocity, source::lfoY1); group ("LFOs, second output", source::lfoY1, source::count);
        menu.addSubMenu ("Modulate with", add);
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withParentComponent (menuHome (*this)).withMaximumNumColumns (1));
}

void Control::Dial::mouseDown (const juce::MouseEvent& e)
{
    menu = e.mods.isPopupMenu(); deep = -1;
    if (menu) { owner.showMenu(); return; }
    if (e.mods.isAltDown() && ! owner.slots.empty())
    { deep = owner.slots.back(); before = owner.plugin.plain (slotParam (deep, slot::amount)); owner.plugin.parameter (slotParam (deep, slot::amount)).beginChangeGesture(); return; }
    juce::Slider::mouseDown (e);
}
void Control::Dial::mouseDrag (const juce::MouseEvent& e)
{
    if (menu) return;
    if (deep >= 0) { auto& p = owner.plugin.parameter (slotParam (deep, slot::amount)); p.setValueNotifyingHost (p.convertTo0to1 (juce::jlimit (-1.0f, 1.0f, before + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 150.0f))); return; }
    juce::Slider::mouseDrag (e);
}
void Control::Dial::mouseUp (const juce::MouseEvent& e)
{
    if (menu) return;
    if (deep >= 0) { owner.plugin.parameter (slotParam (deep, slot::amount)).endChangeGesture(); deep = -1; return; }
    juce::Slider::mouseUp (e);
}

//==============================================================================
Menu::Menu (Processor& p, int index, Content content)
    : attachment (p.parameter (index), [this] (float v) { setSelectedId (juce::roundToInt (v) + 1, juce::dontSendNotification); })
{
    auto& root = *getRootMenu();
    const auto& spec = specs()[(size_t) index];
    if (content == Content::targets) fillTargets (p);
    else if (index == filterParam (0, filter::type) || index == filterParam (1, filter::type)) for (const auto& group : filterGroups) { juce::PopupMenu m; for (const auto i : group.items) m.addItem (i + 1, spec.choices[(size_t) i]); root.addSubMenu (group.name, m); }
    else if (content == Content::choices) for (size_t i = 0; i < spec.choices.size(); ++i) root.addItem ((int) i + 1, spec.choices[i]);
    else if (content == Content::sources)
    {
        root.addItem (1, "None");
        const auto group = [&] (const char* name, int from, int to) { juce::PopupMenu m; for (int i = from; i < to; ++i) m.addItem (i + 1, sourceNames[(size_t) i]); root.addSubMenu (name, m); };
        group ("Envelopes", source::env1, source::lfo1); group ("LFOs", source::lfo1, source::macro1); group ("LFOs, second output", source::lfoY1, source::count);
        group ("Macros", source::macro1, source::velocity); group ("Playing", source::velocity, source::lfoY1);
    }
    setTitle (p.parameter (index).getName (64));
    onChange = [this] { if (const auto id = getSelectedId(); id > 0) attachment.setValueAsCompleteGesture ((float) (id - 1)); };
    attachment.sendInitialUpdate();
}

/** Les réglages modulables, par famille. Les effets y figurent sous leur nom du moment ; une place vide n'y est pas. */
void Menu::fillTargets (Processor& p)
{
    clear (juce::dontSendNotification); auto& root = *getRootMenu(); root.addItem (1, "None");
    juce::PopupMenu family; juce::String name;
    const auto flush = [&] { if (name.isNotEmpty() && family.getNumItems() > 0) root.addSubMenu (name, family); family.clear(); };
    for (int i = 0; i < liveCount; ++i)
    {
        const auto& s = specs()[(size_t) i]; if (s.target == 0) continue;
        const auto effect = i >= fxAt && i < busAt; if (effect && (p.kind ((i - fxAt) / fx::count) == Fx::none || p.title (i) == "Unused")) continue;
        const auto f = p.family (i); if (f != name) { flush(); name = f; }
        family.addItem (s.target + 1, effect ? f + ": " + p.title (i) : p.title (i));
    }
    flush(); attachment.sendInitialUpdate();
}

RouteBox::RouteBox (Processor& p, int route, int filter, const juce::String& text)
    : juce::Button (text), plugin (p), param (route), number (filter), link (p.parameter (route), [this] (float v) { const auto now = (Route) juce::roundToInt (v); lit = now == Route::both || now == (number == 0 ? Route::filter1 : Route::filter2); repaint(); })
{ link.sendInitialUpdate(); }
void RouteBox::clicked()
{
    const auto now = (Route) (int) plugin.plain (param); const auto other = now == Route::both || now == (number == 0 ? Route::filter2 : Route::filter1); const auto mine = number == 0 ? Route::filter1 : Route::filter2, theirs = number == 0 ? Route::filter2 : Route::filter1;
    link.setValueAsCompleteGesture ((float) (int) (lit ? (other ? theirs : Route::direct) : (other ? Route::both : mine)));
}
void RouteBox::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f); g.setColour (lit ? palette.accent : palette.night.withAlpha (0.65f)); g.fillRoundedRectangle (area, 4); g.setColour (over ? palette.edge : palette.seam); g.drawRoundedRectangle (area, 4, 1);
    g.setColour (lit ? palette.night : palette.soft); g.setFont (font (11.5f, true)); g.drawText (getName(), area, juce::Justification::centred);
}

juce::Path waveIcon (const std::vector<double>& cycle, juce::Rectangle<float> area)
{
    juce::Path p; if (cycle.empty()) return p; const auto [low, high] = std::minmax_element (cycle.begin(), cycle.end()); const auto middle = 0.5 * (*low + *high), half = juce::jmax (1.0e-9, 0.5 * (*high - *low));
    constexpr int points = 128; for (int i = 0; i <= points; ++i) { const auto v = cycle[juce::jmin (cycle.size() - 1, cycle.size() * (size_t) i / points + cycle.size() / (4 * points))]; const juce::Point<float> at (area.getX() + area.getWidth() * (float) i / points, area.getCentreY() - 0.5f * area.getHeight() * (float) ((v - middle) / half)); if (i == 0) p.startNewSubPath (at.withY (area.getCentreY())); p.lineTo (at); }
    p.lineTo (area.getRight(), area.getCentreY()); return p;
}
static std::vector<double> subCycle (int k) { switch (k) { case 1: return detail::frameOf (19, 0); case 2: return detail::frameOf (20, 0); case 3: return detail::frameOf (21, 0); case 4: return detail::frameOf (6, 0.6); case 5: return detail::frameOf (25, 0.4); default: return detail::frameOf (18, 0); } }
ShapeGrid::Shape::Shape (int k) : juce::Button (subNames[(size_t) k]), cycle (subCycle (k)) { setTitle ("Sub shape: " + getName()); setTooltip (getName()); }
void ShapeGrid::Shape::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f); const auto lit = getToggleState(); g.setColour (lit ? palette.accent.withAlpha (0.22f) : palette.night.withAlpha (0.65f)); g.fillRoundedRectangle (area, 4); g.setColour (lit ? palette.accent : over ? palette.edge : palette.seam); g.drawRoundedRectangle (area, 4, 1);
    g.setColour (lit ? palette.accent : over ? palette.text : palette.soft); g.strokePath (waveIcon (cycle, area.reduced (8, 6)), juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
ShapeGrid::ShapeGrid (Processor& p) : link (p.parameter (subAt + sub::shape), [this] (float v) { for (int i = 0; i < shapes.size(); ++i) shapes[i]->setToggleState (subOrder[i] == juce::roundToInt (v), juce::dontSendNotification); })
{
    for (const auto k : subOrder) { auto* s = shapes.add (new Shape (k)); addAndMakeVisible (s); s->onClick = [this, k] { link.setValueAsCompleteGesture ((float) k); }; }
    link.sendInitialUpdate();
}
void ShapeGrid::resized() { const auto w = (getWidth() - 6) / 3, h = (getHeight() - 3) / 2; for (int i = 0; i < shapes.size(); ++i) shapes[i]->setBounds (i % 3 * (w + 3), i / 3 * (h + 3), w, h); }

void Chip::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (selected ? palette.seam : palette.night.withAlpha (0.5f)); g.fillRoundedRectangle (area, 5);
    g.setColour (selected ? palette.accent : palette.seam); g.drawRoundedRectangle (area, 5, 1);
    g.setColour (selected ? palette.text : palette.soft); g.setFont (font (11.5f, selected));
    g.drawFittedText (text, getLocalBounds().reduced (4, 0), juce::Justification::centred, 1, 0.8f);
    if (isMouseOver() && text.length() < 7) { g.setColour (palette.soft); for (int x = 0; x < 2; ++x) for (int y = -1; y <= 1; ++y) g.fillEllipse (juce::Rectangle<float> (1.8f, 1.8f).withCentre ({ area.getX() + 5 + 3.2f * (float) x, area.getCentreY() + 3.4f * (float) y })); } // on peut l'attraper
    if (uses > 0) { g.setColour (spark); g.fillEllipse (area.getRight() - 7, area.getY() + 3, 4, 4); }
}

//==============================================================================
juce::int64 WaveView::state() const
{
    const auto on = plugin.plain (oscParam (index, osc::on)) > 0.5f; const auto t = (int) plugin.plain (oscParam (index, osc::table));
    const auto playing = plugin.display().voices.load() > 0;
    const auto pos = playing ? plugin.display().pos[index].load() : plugin.plain (oscParam (index, osc::pos));
    return keyOf (on, t, juce::roundToInt (pos * 400), TableStore::get().ready (t) != nullptr, plugin.sources.arrivals(), plugin.sources.failed (index));
}

void WaveView::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const auto on = plugin.plain (oscParam (index, osc::on)) > 0.5f; const auto t = (int) plugin.plain (oscParam (index, osc::table));
    const auto own = plugin.sources.holdTable (index); const auto* table = own != nullptr ? own.get() : TableStore::get().ready (t);
    const auto pos = juce::jlimit (0.0f, 1.0f, plugin.display().voices.load() > 0 ? plugin.display().pos[index].load() : plugin.plain (oscParam (index, osc::pos)));
    const auto shapes = shapesOf (table); const auto deep = shapes > 1;

    // Chaque forme recule d'un pas vers la droite et vers le haut. Une onde seule prend toute la place.
    const auto inner = area.reduced (9, 9); const auto across = deep ? 0.2f * inner.getWidth() : 0.0f, up = deep ? 0.5f * inner.getHeight() : 0.0f, tall = (deep ? 0.25f : 0.46f) * inner.getHeight(), span = inner.getWidth() - across;
    const auto leftOf = [&] (float depth) { return inner.getX() + depth * across; }; const auto middleOf = [&] (float depth) { return deep ? inner.getBottom() - tall - depth * up : inner.getCentreY(); };
    // Relue dans une version peu riche : le trait reste net sans crénelage.
    constexpr int level = 6; const auto length = table != nullptr ? (float) table->lengthOf (level) : 1.0f;
    const auto reader = [&] (float depth)
    {
        const auto where = depth * (float) (table->frameCount() - 1); const auto f = juce::jmin ((int) where, table->frameCount() - 2);
        return [a = table->frame (level, f), b = table->frame (level, f + 1), m = where - (float) f, length] (float x)
        { const auto k = juce::jlimit (0.0f, length - 0.01f, length * x); const auto j = (int) k; const auto r = k - (float) j; const auto read = [&] (const float* w) { return w[j] + r * (w[j + 1] - w[j]); }; return read (a) + m * (read (b) - read (a)); };
    };

    canvas.paint (g, getLocalBounds(), keyOf (on, t, (juce::int64) (juce::pointer_sized_int) table, plugin.sources.arrivals()), [&] (juce::Graphics& b)
    {
        drawBack (b); const auto ink = on ? palette.accent : palette.edge;
        if (table == nullptr) return;
        if (! deep) { b.setColour (palette.seam); b.drawHorizontalLine (juce::roundToInt (inner.getCentreY()), inner.getX(), inner.getRight()); if (on) return; }
        const auto lines = juce::jmin (shapes, 18); const float dashes[] { 3.2f, 2.2f };
        for (int i = lines - 1; i >= 0; --i)
        {
            const auto depth = lines > 1 ? (float) i / (float) (lines - 1) : 0.0f; const auto shape = reader (depth); juce::Path p;
            for (int k = 0; k <= 110; ++k) { const auto x = (float) k / 110; const juce::Point<float> at (leftOf (depth) + x * span, middleOf (depth) - tall * shape (x)); if (k == 0) p.startNewSubPath (at); else p.lineTo (at); }
            juce::Path filings; juce::PathStrokeType (1.0f).createDashedStroke (filings, p, dashes, 2); b.setColour (ink.withAlpha ((on ? 0.62f : 0.5f) - 0.38f * depth)); b.fillPath (filings);
        }
    }, [&] (Canvas& c)
    {
        if (! on || table == nullptr) return;
        const auto count = c.columns(); const auto left = leftOf (pos), middle = middleOf (pos); heights.assign ((size_t) count, middle); const auto shape = reader (pos);
        for (int i = 0; i < count; ++i) heights[(size_t) i] = middle - tall * shape (juce::jlimit (0.0f, 1.0f, (c.toPoints (i) - left) / span));
        c.stretch (heights, 1.8f, palette.text.interpolatedWith (palette.accent, 0.2f), left, left + span); c.restore (rim);
    });
}

int WaveView::shapesOf (const shared::Wavetable* t)
{
    if (t == nullptr) return 0; const auto n = t->frameCount(); if (n > 2) return n;
    const auto *a = t->frame (6, 0), *b = t->frame (6, n - 1); for (int i = 0; i < t->lengthOf (6); ++i) if (std::abs (a[i] - b[i]) > 1.0e-4f) return n; return 1; // une onde seule est rangée deux fois dans sa table
}
int WaveView::shapesOf (Processor& p, int osc) { const auto own = p.sources.holdTable (osc); return shapesOf (own != nullptr ? own.get() : TableStore::get().ready ((int) p.plain (oscParam (osc, osc::table)))); }

//==============================================================================
juce::int64 FilterView::state() const
{
    juce::int64 k = 0; for (int i = 0; i < filter::count; ++i) k = keyOf (k, plugin.plain (filterParam (index, i)));
    const auto cut = plugin.display().voices.load() > 0 ? plugin.display().cut[index].load() : plugin.plain (filterParam (index, filter::cut));
    return keyOf (k, juce::roundToInt (std::log2 (cut) * 24));
}

float FilterView::response (float hz) const
{
    const auto get = [this] (int k) { return plugin.plain (filterParam (index, k)); };
    const auto cut = plugin.display().voices.load() > 0 ? plugin.display().cut[index].load() : get (filter::cut);
    return filterResponse ((FilterType) (int) get (filter::type), cut, get (filter::res), get (filter::shape), get (filter::mix), get (filter::level), hz);
}

float filterResponse (FilterType type, float cut, float res, float shape, float mix, float level, float hz)
{
    using C = std::complex<float>;
    const auto k = 2 * (1 - res) * (1 - res) + 0.04f, wide = 1.6f - 0.6f * res;
    const C s { 0, hz / cut }; const auto one = C (1.0f), up = C (0, hz / (cut * (1 + 3 * shape))), down = C (0, hz * (1 + 3 * shape) / cut);
    const auto low = [&] (C x, float d) { return one / (x * x + d * x + one); }; const auto high = [&] (C x, float d) { return x * x * low (x, d); }; const auto band = [&] (C x, float d) { return std::sqrt (2 * d) * x * low (x, d); };
    C h = one;
    switch (type)
    {
        case FilterType::low12: h = low (s, k); break;
        case FilterType::low24: h = low (s, wide) * low (up, k); break;
        case FilterType::ladder: case FilterType::ladder6: case FilterType::ladder12: case FilterType::ladder18:
        {
            const auto p = one / (one + s); const auto p4 = p * p * p * p; h = (1 + 2.05f * res) / (one + 4.1f * res * p4);
            for (int i = type == FilterType::ladder6 ? 1 : type == FilterType::ladder12 ? 2 : type == FilterType::ladder18 ? 3 : 4; i > 0; --i) h *= p;
            break;
        }
        case FilterType::low6: h = one / (one + s) * (one + 3 * res * s * low (s, 1.2f - 0.9f * res)); break;
        case FilterType::high6: h = s / (one + s) * (one + 3 * res * s * low (s, 1.2f - 0.9f * res)); break;
        case FilterType::low18: h = one / (one + s) * low (up, k); break;
        case FilterType::high18: h = s / (one + s) * high (down, k); break;
        case FilterType::low36: h = low (s, 1.93f) * low (C (0, hz / (cut * (1 + 1.5f * shape))), 1.41f) * low (up, k); break;
        case FilterType::high36: h = high (s, 1.93f) * high (C (0, hz * (1 + 1.5f * shape) / cut), 1.41f) * high (down, k); break;
        case FilterType::notch24: { const C far { 0, hz / (cut * (1.6f + 3 * shape)) }; h = (one - k * s * low (s, k)) * (one - k * far * low (far, k)); break; }
        case FilterType::morph: { const auto a = juce::jmax (0.0f, 1 - 2 * shape), b = 1 - std::abs (2 * shape - 1), c = juce::jmax (0.0f, 2 * shape - 1); h = a * low (s, k) + b * band (s, k) + c * high (s, k); break; }
        case FilterType::phaser: { C a = one; const auto apart = std::exp2 (1.5f * shape); for (const auto by : { 1 / apart, 1.0f, apart }) { const C x { 0, hz / (cut * by) }; const auto pass = (one - x) / (one + x); a *= pass * pass; } const auto feed = 0.85f * res; h = 0.5f * (1 - 0.5f * feed) * (one + a / (one - feed * a)); break; }
        case FilterType::reducer: { const auto x = 1.5707963f * hz / cut; h = x > 0.001f ? std::sin (x) / x : 1.0f; break; }
        case FilterType::combMinus: h = (1 - 0.45f * res) / (one + 0.985f * std::sqrt (res) * std::polar (1.0f, -6.2831853f * hz / cut)); break;
        case FilterType::flanger: { const auto late = std::polar (1.0f, -6.2831853f * hz / cut); h = 0.6f * (1 - 0.45f * res) * (one + late / (one - 0.9f * res * late)); break; }
        case FilterType::high12: h = high (s, k); break;
        case FilterType::high24: h = high (s, wide) * high (down, k); break;
        case FilterType::band12: h = band (s, k); break;
        case FilterType::band24: h = band (s, k) * band (up, k); break;
        case FilterType::notch: h = one - k * s * low (s, k); break;
        case FilterType::peak: h = one + 4 * res * s * low (s, 0.4f + 0.6f * (1 - res)); break;
        case FilterType::comb: h = (1 - 0.45f * res) / (one - 0.985f * std::sqrt (res) * std::polar (1.0f, -6.2831853f * hz / cut)); break;
        case FilterType::vowel:
        {
            static constexpr float bands[5][3] { { 320, 800, 2400 }, { 500, 1000, 2500 }, { 750, 1300, 2600 }, { 500, 1850, 2500 }, { 300, 2300, 3000 } };
            const auto at = shape * 4; const auto i = juce::jmin (3, (int) at); const auto m = at - (float) i, q = 0.35f - 0.29f * res; h = 0;
            for (int b = 0; b < 3; ++b) { const C x { 0, hz / ((bands[i][b] + m * (bands[i + 1][b] - bands[i][b])) * juce::jlimit (0.25f, 4.0f, cut / 1000)) }; h += (b == 0 ? 1.6f : b == 1 ? 1.2f : 0.8f) * q * x * low (x, q); }
            break;
        }
    }
    return 20 * std::log10 (std::abs (mix * h + (1 - mix)) * level + 1.0e-5f);
}

void FilterView::paint (juce::Graphics& g)
{
    const auto on = plugin.plain (filterParam (index, filter::on)) > 0.5f; const auto inner = getLocalBounds().toFloat().reduced (2);
    canvas.paint (g, getLocalBounds(), 0, [&] (juce::Graphics& b)
    {
        drawBack (b); b.setColour (palette.seam.withAlpha (0.5f));
        for (const auto hz : { 100.0f, 1000.0f, 10000.0f }) b.fillRect (inner.getX() + inner.getWidth() * std::log2 (hz / 20) / std::log2 (1000.0f), inner.getY(), 1.0f, inner.getHeight());
    },
    [&] (Canvas& c)
    {
        // Un calcul toutes les quatre colonnes suffit à une courbe aussi lisse ; le peigne, lui, a besoin de toutes.
        const auto count = c.columns(), step = std::set<FilterType> { FilterType::comb, FilterType::combMinus, FilterType::flanger, FilterType::reducer }.count ((FilterType) (int) plugin.plain (filterParam (index, filter::type))) > 0 ? 1 : 4; heights.assign ((size_t) count, 0);
        const auto at = [&] (int i) { const auto n = juce::jlimit (0.0f, 1.0f, (c.toPoints (i) - inner.getX()) / inner.getWidth()); return inner.getY() + inner.getHeight() * (18 - juce::jlimit (-42.0f, 21.0f, response (20 * std::exp2 (n * std::log2 (1000.0f))))) / 58; };
        auto last = at (0);
        for (int i = 0; i < count; i += step) { const auto next = at (juce::jmin (count - 1, i + step)); for (int k = 0; k < step && i + k < count; ++k) heights[(size_t) (i + k)] = last + (next - last) * (float) k / (float) step; last = next; }
        const auto colour = on ? palette.accent : palette.edge; c.below (heights, 0.28f, 0.02f, colour); c.curve (heights, on ? 1.6f : 1.0f, colour); c.restore (rim);
    });
}

//==============================================================================
static void dot (juce::Graphics& g, juce::Point<float> p, float r, juce::Colour c)
{ g.setColour (c.withAlpha (0.3f)); g.fillEllipse (juce::Rectangle<float> (4 * r, 4 * r).withCentre (p)); g.setColour (c); g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (p)); }

juce::int64 EnvelopeView::state() const
{ juce::int64 k = keyOf (index, near, held); for (int i = 0; i < env::count; ++i) k = keyOf (k, plugin.plain (envParam (index, i))); return k; }

juce::Rectangle<float> EnvelopeView::level() const
{ const auto inner = getLocalBounds().toFloat().reduced (8); const auto tall = std::round (inner.getHeight() * plugin.display().env[index].load()); return { (float) getWidth() - 6, inner.getBottom() - tall, 3, tall }; }
void EnvelopeView::follow() { moveMark (level()); }

void EnvelopeView::paint (juce::Graphics& g)
{
    drawing.paint (g, getLocalBounds(), state(), [&] (juce::Graphics& layer) { drawBack (layer); drawCurve (layer); });
    g.setColour (spark); g.fillRect (level());
}

/** Chaque étape prend une largeur qui grandit doucement avec sa durée : une attaque courte reste visible. */
EnvelopeView::Shape EnvelopeView::shape() const
{
    const auto part = [this] (int k) { return std::sqrt (plugin.plain (envParam (index, k))); };
    const float parts[] { part (env::delay), part (env::attack), part (env::hold), part (env::decay), 0.35f, part (env::release) };
    Shape s; s.inner = getLocalBounds().toFloat().reduced (8); s.sustain = plugin.plain (envParam (index, env::sustain)); s.total = 0; for (const auto p : parts) s.total += p; s.total = juce::jmax (s.total, 1.6f);
    s.x[0] = s.inner.getX(); for (int i = 0; i < 6; ++i) s.x[i + 1] = s.x[i] + parts[i] / s.total * s.inner.getWidth();
    return s;
}

void EnvelopeView::drawCurve (juce::Graphics& g) const
{
    const auto s = shape(); const auto get = [this] (int k) { return plugin.plain (envParam (index, k)); }; juce::Path line; line.startNewSubPath (s.x[0], s.up (0));
    const auto segment = [&] (int part, float start, float end, float curve) { constexpr int steps = 24; for (int i = 1; i <= steps; ++i) { const auto n = (float) i / steps; line.lineTo (s.x[part] + n * (s.x[part + 1] - s.x[part]), s.up (start + (end - start) * curved (n, curve))); } };
    segment (0, 0, 0, 0); segment (1, 0, 1, get (env::attackCurve)); segment (2, 1, 1, 0); segment (3, 1, s.sustain, get (env::decayCurve)); segment (4, s.sustain, s.sustain, 0); segment (5, s.sustain, 0, get (env::releaseCurve));
    auto fill = line; fill.lineTo (s.x[0], s.up (0)); fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient::vertical (palette.accent.withAlpha (0.3f), s.inner.getY(), palette.accent.withAlpha (0.02f), s.inner.getBottom())); g.fillPath (fill);
    glow (g, line, palette.accent, 1.8f);
    for (int h = handles; --h >= 0;) if (const auto at = placeOf (h)) { const auto lit = h == (held != none ? held : near); dot (g, *at, h >= attackBend ? 2.0f : 3.0f, lit ? spark : h >= attackBend ? palette.accent : palette.text); }
}

std::optional<juce::Point<float>> EnvelopeView::placeOf (int h) const
{
    const auto s = shape(); const auto bend = [&] (int part, float start, float end, int curve) -> std::optional<juce::Point<float>>
    { if (h != held && (s.x[part + 1] - s.x[part] < 22 || std::abs (end - start) < 0.08f)) return {}; return juce::Point<float> { 0.5f * (s.x[part] + s.x[part + 1]), s.up (start + (end - start) * curved (0.5f, plugin.plain (envParam (index, curve)))) }; };
    switch (h)
    {
        case start: return juce::Point<float> { s.x[1], s.up (0) };
        case peak: return juce::Point<float> { s.x[2], s.up (1) };
        case plateau: return s.x[3] - s.x[2] < 1 ? std::optional<juce::Point<float>>() : juce::Point<float> { s.x[3], s.up (1) };
        case corner: return juce::Point<float> { s.x[4], s.up (s.sustain) };
        case finish: return juce::Point<float> { s.x[6], s.up (0) };
        case attackBend: return bend (1, 0, 1, env::attackCurve);
        case decayBend: return bend (3, 1, s.sustain, env::decayCurve);
        case releaseBend: return bend (5, s.sustain, 0, env::releaseCurve);
        default: return {};
    }
}

int EnvelopeView::handleAt (juce::Point<float> p) const
{
    // À égalité, le point le plus utile gagne : l'attaque avant le départ, la chute avant le maintien.
    auto best = (int) none; auto distance = 11.0f;
    for (const auto h : { corner, peak, finish, plateau, start, attackBend, decayBend, releaseBend }) if (const auto at = placeOf (h)) if (const auto d = at->getDistanceFrom (p); d < distance - 0.5f) { distance = d; best = h; }
    return best;
}

std::vector<int> EnvelopeView::paramsOf (int h) const
{
    switch (h)
    {
        case start: return { envParam (index, env::delay) };
        case peak: return { envParam (index, env::attack) };
        case plateau: return { envParam (index, env::hold) };
        case corner: return { envParam (index, env::decay), envParam (index, env::sustain) };
        case finish: return { envParam (index, env::release) };
        case attackBend: return { envParam (index, env::attackCurve) };
        case decayBend: return { envParam (index, env::decayCurve) };
        case releaseBend: return { envParam (index, env::releaseCurve) };
        default: return {};
    }
}

void EnvelopeView::hover (int h)
{
    if (h == near) return; near = h; repaint();
    setMouseCursor (h == none ? juce::MouseCursor::NormalCursor : h == corner ? juce::MouseCursor::UpDownLeftRightResizeCursor : h >= attackBend ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::LeftRightResizeCursor);
}
void EnvelopeView::drop() { for (const auto p : paramsOf (held)) plugin.parameter (p).endChangeGesture(); held = none; }

void EnvelopeView::mouseDown (const juce::MouseEvent& e)
{
    drop(); auto h = handleAt (e.position); if (h == peak && e.mods.isAltDown()) h = plateau; if (h == none) return;
    // L'échelle du dessin est gelée au départ : le point suit la main même si la courbe se resserre pour tenir dans l'écran.
    const auto s = shape(); held = h; from = e.position; scale = s.total / s.inner.getWidth(); const auto all = paramsOf (h); wide = std::sqrt (plugin.plain (all[0])); tall = h == corner ? s.sustain : h >= attackBend ? s.up (0) - placeOf (h)->y : 0;
    for (const auto p : all) plugin.parameter (p).beginChangeGesture(); repaint();
}

void EnvelopeView::mouseDrag (const juce::MouseEvent& e)
{
    if (held == none) return; const auto set = [this] (int p, float v) { auto& to = plugin.parameter (p); const auto n = specs()[(size_t) p].toNorm (v); if (std::abs (n - to.getValue()) > 1.0e-6f) to.setValueNotifyingHost (n); };
    const auto s = shape(); const auto move = e.position - from; const auto all = paramsOf (held);
    if (held >= attackBend)
    {
        const auto start = held == attackBend ? 0.0f : held == decayBend ? 1.0f : s.sustain, end = held == attackBend ? 1.0f : held == decayBend ? s.sustain : 0.0f; if (std::abs (end - start) < 0.01f) return;
        const auto middle = juce::jlimit (0.0181f, 0.9819f, ((tall - move.y) / s.inner.getHeight() - start) / (end - start)); set (all[0], juce::jlimit (-1.0f, 1.0f, 0.25f * std::log (middle / (1 - middle)))); // l'inverse de « curved » à mi-pente
    }
    else
    {
        const auto w = juce::jmax (0.0f, wide + move.x * scale); set (all[0], w * w); if (held == corner) set (all[1], juce::jlimit (0.0f, 1.0f, tall - move.y / s.inner.getHeight()));
    }
    tick();
}

void EnvelopeView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto h = handleAt (e.position); drop(); if (h == none) return;
    for (const auto p : paramsOf (h)) { auto& to = plugin.parameter (p); to.beginChangeGesture(); to.setValueNotifyingHost (specs()[(size_t) p].toNorm (specs()[(size_t) p].def)); to.endChangeGesture(); }
}

//==============================================================================
juce::int64 LfoView::state() const
{
    juce::int64 k = index; for (const auto i : { lfo::type, lfo::phase, lfo::mode }) k = keyOf (k, plugin.plain (lfoParam (index, i)));
    return keyOf (k, plugin.drawings.load(), grid);
}

/** Le point qui court sur le dessin, s'il y en a un. */
std::optional<juce::Point<float>> LfoView::runner() const
{
    const auto& d = plugin.display(); const auto phase = d.lfoPhase[index].load(), x = d.lfoX[index].load(), y = d.lfoY[index].load(); const auto kind = type();
    if (phase < 0) return {};
    return kind == LfoType::drawn ? place (phase, x) : kind == LfoType::path ? place (x, y) : place (1, x);
}
void LfoView::follow() { const auto p = runner(); moveMark (p ? juce::Rectangle<float> (16, 16).withCentre (*p) : juce::Rectangle<float>()); }

void LfoView::paint (juce::Graphics& g)
{
    const auto kind = type();
    drawing.paint (g, getLocalBounds(), keyOf (index, (int) kind, grid, plugin.drawings.load()), [&] (juce::Graphics& b) { drawBack (b); drawShape (b, kind); });
    if (const auto p = runner()) dot (g, *p, 3.5f, spark);
}

void LfoView::drawShape (juce::Graphics& g, LfoType kind) const
{
    const auto s = screen();
    g.setColour (palette.seam.withAlpha (0.45f));
    for (int i = 0; i <= grid; ++i) g.fillRect (s.getX() + s.getWidth() * (float) i / (float) grid, s.getY(), 1.0f, s.getHeight());
    for (int i = 0; i <= 4; ++i) g.fillRect (s.getX(), s.getY() + s.getHeight() * (float) i / 4, s.getWidth(), 1.0f);

    if (kind == LfoType::drawn)
    {
        const auto shape = plugin.shape (index); juce::Path line; const auto steps = (int) s.getWidth();
        for (int i = 0; i <= steps; ++i) { const auto x = (float) i / (float) steps; const auto p = place (x, shape.at (x)); if (i == 0) line.startNewSubPath (p); else line.lineTo (p); }
        auto fill = line; fill.lineTo (s.getBottomRight()); fill.lineTo (s.getBottomLeft()); fill.closeSubPath(); g.setColour (palette.accent.withAlpha (0.12f)); g.fillPath (fill);
        glow (g, line, palette.accent, 1.8f);
        for (const auto& p : shape.points) dot (g, place (p.x, p.y), 3, palette.text);
    }
    else if (kind == LfoType::path)
    {
        const auto path = plugin.path (index); juce::Path line; for (size_t i = 0; i < path.points.size(); ++i) { const auto p = place (path.points[i].first, path.points[i].second); if (i == 0) line.startNewSubPath (p); else line.lineTo (p); }
        line.closeSubPath(); glow (g, line, palette.accent, 1.8f); for (const auto& [x, y] : path.points) dot (g, place (x, y), 3, palette.text);
    }
    else
    {
        // Aperçu : la même machine, jouée d'avance avec un tirage fixe.
        LfoState sim; Random random; sim.start (random); static const LfoTables tables; float p[lfo::count] {}; p[lfo::type] = (float) (int) kind;
        juce::Path line, second; constexpr int steps = 480;
        for (int i = 0; i <= steps; ++i) { sim.advance (p, tables, 1, 16.0f / steps, random); const auto x = (float) i / steps; for (auto [path, v] : { std::pair { &line, sim.x() }, { &second, sim.y() } }) if (i == 0) path->startNewSubPath (place (x, v)); else path->lineTo (place (x, v)); }
        g.setColour (palette.edge); g.strokePath (second, juce::PathStrokeType (1.2f)); glow (g, line, palette.accent, 1.6f);
    }
}

juce::Point<float> LfoView::read (juce::Point<float> p, bool snap) const
{
    const auto s = screen(); auto x = juce::jlimit (0.0f, 1.0f, (p.x - s.getX()) / s.getWidth()), y = juce::jlimit (0.0f, 1.0f, (s.getBottom() - p.y) / s.getHeight());
    if (snap) { const auto cell = 1.0f / (float) grid; const auto near = std::round (x / cell) * cell; if (std::abs (near - x) < cell * 0.3f) x = near; const auto level = std::round (y * 8) / 8; if (std::abs (level - y) < 0.03f) y = level; }
    return { x, y };
}

int LfoView::pointNear (juce::Point<float> p) const
{
    auto best = -1; auto distance = 9.0f; const auto look = [&] (int i, juce::Point<float> at) { const auto d = at.getDistanceFrom (p); if (d < distance) { distance = d; best = i; } };
    if (type() == LfoType::drawn) { const auto s = plugin.shape (index); for (size_t i = 0; i < s.points.size(); ++i) look ((int) i, place (s.points[i].x, s.points[i].y)); }
    if (type() == LfoType::path) { const auto s = plugin.path (index); for (size_t i = 0; i < s.points.size(); ++i) look ((int) i, place (s.points[i].first, s.points[i].second)); }
    return best;
}

void LfoView::mouseDown (const juce::MouseEvent& e)
{
    held = pointNear (e.position); bent = -1;
    if (held < 0 && type() == LfoType::drawn)
    {
        const auto shape = plugin.shape (index); const auto x = read (e.position, false).x;
        for (size_t i = 1; i < shape.points.size(); ++i) if (x <= shape.points[i].x) { bent = (int) i - 1; bentFrom = shape.points[i - 1].curve; break; }
    }
}

void LfoView::mouseDrag (const juce::MouseEvent& e)
{
    const auto at = read (e.position, ! e.mods.isShiftDown());
    if (type() == LfoType::path && held >= 0) { auto p = plugin.path (index); if ((size_t) held < p.points.size()) { p.points[(size_t) held] = { at.x, at.y }; plugin.setPath (index, p); } return; }
    if (type() != LfoType::drawn) return;
    auto s = plugin.shape (index); const auto last = (int) s.points.size() - 1;
    if (held >= 0 && held <= last)
    {
        auto& p = s.points[(size_t) held]; p.y = at.y;
        p.x = held == 0 ? 0.0f : held == last ? 1.0f : juce::jlimit (s.points[(size_t) held - 1].x, s.points[(size_t) held + 1].x, at.x);
    }
    else if (bent >= 0 && bent < last)
    {
        const auto rising = s.points[(size_t) bent + 1].y >= s.points[(size_t) bent].y ? 1.0f : -1.0f;
        s.points[(size_t) bent].curve = juce::jlimit (-1.0f, 1.0f, bentFrom - rising * (float) e.getDistanceFromDragStartY() / 90.0f);
    }
    else return;
    plugin.setShape (index, s);
}

void LfoView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto near = pointNear (e.position); const auto at = read (e.position, ! e.mods.isShiftDown());
    if (type() == LfoType::drawn)
    {
        auto s = plugin.shape (index);
        if (near > 0 && near + 1 < (int) s.points.size()) s.points.erase (s.points.begin() + near);
        else if (near < 0 && (int) s.points.size() < Shape::maxPoints)
        { auto i = s.points.begin(); while (i != s.points.end() && i->x <= at.x) ++i; if (i == s.points.end()) --i; s.points.insert (i, { at.x, at.y, 0 }); }
        plugin.setShape (index, s);
    }
    else if (type() == LfoType::path)
    {
        auto p = plugin.path (index);
        if (near >= 0) { if (p.points.size() > 2) p.points.erase (p.points.begin() + near); }
        else if ((int) p.points.size() < Shape::maxPoints)
        {
            // Inséré dans le côté le plus proche du clic.
            size_t best = 0; auto distance = 1.0e9f;
            for (size_t i = 0; i < p.points.size(); ++i)
            { const auto &a = p.points[i], &b = p.points[(i + 1) % p.points.size()]; juce::Point<float> on; const auto d = juce::Line<float> (a.first, a.second, b.first, b.second).getDistanceFromPoint (at, on); if (d < distance) { distance = d; best = i; } }
            p.points.insert (p.points.begin() + (int) best + 1, { at.x, at.y });
        }
        plugin.setPath (index, p);
    }
}

//==============================================================================
void LevelView::paint (juce::Graphics& g)
{
    const auto draw = [this] (bool on)
    {
        return [this, on] (juce::Graphics& b)
        {
            // Le fond du bandeau, repris au même endroit de son dégradé : la vue est opaque et rien n'est repeint dessous.
            const auto top = 12.0f - (float) getY(); b.setGradientFill (juce::ColourGradient::vertical (palette.panelTop, top, palette.panel, top + shared::style::headerHeight)); b.fillAll();
            for (int i = 0; i < 2; ++i) for (int s = 0; s < segments; ++s)
            {
                b.setColour (on ? palette.accent.withMultipliedAlpha (0.55f + 0.45f * (float) s / segments) : palette.seam.withAlpha (0.45f));
                b.fillRoundedRectangle ((float) xOf (s), (float) (i * getHeight() / 2) + 1, (float) (xOf (s + 1) - xOf (s)) - 1.5f, (float) getHeight() / 2 - 3, 1);
            }
        };
    };
    for (int i = 0; i < 2; ++i)
    {
        auto& r = rows[(size_t) i]; const auto y = i * getHeight() / 2, h = getHeight() / 2; const auto split = xOf (r.lit);
        { juce::Graphics::ScopedSaveState keep (g); if (g.reduceClipRegion (0, y, split, h)) lit.paint (g, getLocalBounds(), 1, draw (true)); }
        { juce::Graphics::ScopedSaveState keep (g); if (g.reduceClipRegion (split, y, getWidth() - split, h)) dim.paint (g, getLocalBounds(), 0, draw (false)); }
        if (r.mark > 0) { g.setColour (palette.text); g.fillRect (xOf (r.mark) - 2, y, 2, h - 1); }
        if (const juce::Rectangle<int> t (0, y, 12, h); g.clipRegionIntersects (t)) { g.setColour (palette.soft); g.setFont (font (11.0f)); g.drawText (i == 0 ? "L" : "R", t, juce::Justification::centredLeft); }
        if (const juce::Rectangle<int> t (getWidth() - 54, y, 54, h); g.clipRegionIntersects (t)) { g.setColour (palette.text); g.setFont (font (11.0f)); g.drawText (r.text, t, juce::Justification::centredRight); }
    }
}

void LevelView::tick()
{
    const auto write = --wait <= 0; if (write) wait = 6; // les chiffres ne changent que cinq fois par seconde : au-delà ils sont illisibles
    for (int i = 0; i < 2; ++i)
    {
        auto& r = rows[(size_t) i]; const auto y = i * getHeight() / 2, h = getHeight() / 2;
        const auto db = juce::Decibels::gainToDecibels (r.source.take(), floorDb); r.level = juce::jmax (db, r.level - 1.2f);
        if (db >= r.peak) { r.peak = db; r.hold = 45; } else if (--r.hold < 0) r.peak = juce::jmax (floorDb, r.peak - 0.8f);
        const auto place = [] (float v) { return juce::jlimit (0, segments, juce::roundToInt (segments * (1 - v / floorDb))); };
        const auto change = [&] (int& held, int now) { if (now == held) return; const auto a = xOf (juce::jmin (held, now)) - 2, b = xOf (juce::jmax (held, now)) + 1; held = now; repaint (a, y + 1, b - a, h - 3); };
        change (r.lit, place (r.level)); change (r.mark, place (r.peak));
        if (write) { const auto t = r.peak <= floorDb ? juce::String ("-inf") : juce::String (r.peak, 1) + " dB"; if (t != r.text) { r.text = t; repaint (getWidth() - 54, y, 54, h); } }
    }
}
}
