#include "SoundView.h"

namespace limaille
{
using shared::style::keyOf;

SoundView::SoundView (Processor& p, int o, Kind k) : View (p), index (o), kind (k) { still = rim; hint(); }
void SoundView::showSieve (bool s) { sieve = s; held = -1; hint(); repaint(); }
void SoundView::hint()
{
    setTooltip (sieve ? "Click to add a point, drag to shape the filter, double-click a point to remove it" : kind == Kind::multisample ? "Keys from left to right, velocity from bottom to top"
              : kind == Kind::sample ? "Drag the markers to set start, end and loop" : "Drag the markers to set the range, drag elsewhere to move the position");
}

juce::int64 SoundView::state() const
{
    const auto& d = plugin.display(); const auto playing = d.voices.load() > 0; const auto on = plugin.plain (oscParam (index, osc::on)) > 0.5f;
    auto k = keyOf (on, sieve, plugin.sources.arrivals(), plugin.sources.busy (index), plugin.soundOf (index).isEmpty());
    for (const auto i : { src::start, src::end, src::loopStart, src::loopEnd, src::loop, src::fade, src::slices, src::sieve, src::sieveShift }) k = keyOf (k, get (i));
    k = keyOf (k, plugin.plain (oscParam (index, osc::pos))); if (sieve) return keyOf (k, plugin.drawings.load());
    if (playing && on) { k = keyOf (k, juce::roundToInt (d.head[index].load() * 600)); if (kind == Kind::granular) for (int i = 0; i < d.grains[index].load(); ++i) k = keyOf (k, juce::roundToInt (d.grain[index][i].load() * 300)); }
    return k;
}

void SoundView::paint (juce::Graphics& g)
{
    const auto m = plugin.sources.hold (index);
    canvas.paint (g, getLocalBounds(), sieve, [this] (juce::Graphics& b)
    {
        drawBack (b); if (! sieve) return; const auto s = screen(); b.setColour (palette.seam.withAlpha (0.5f));
        for (const auto hz : { 100.0f, 1000.0f, 10000.0f }) b.fillRect (s.getX() + s.getWidth() * std::log2 (hz / 20) / 9.965784f, s.getY(), 1.0f, s.getHeight());
    },
    [&] (Canvas& c) { if (sieve) drawSieve (c, m.get()); else if (m != nullptr) { if (kind == Kind::multisample) drawZones (c, *m); else drawSound (c, *m); } c.restore (rim); });
    juce::String text; auto colour = palette.soft; auto where = juce::Justification::centred;
    if (plugin.sources.busy (index)) text = "Loading...";
    else if (plugin.sources.failed (index)) { text = plugin.sources.problem (index); colour = spark; }
    else if (m == nullptr) text = plugin.soundOf (index).isEmpty() ? "Drop a file here" : juce::String();
    else if (! sieve) { text = m->note; if (kind == Kind::spectral && m->spectrum() != nullptr && m->spectrum()->cut) text = "Spectral reads the first 30 seconds"; where = juce::Justification::topRight; }
    if (text.isEmpty()) return;
    g.setColour (colour); g.setFont (font (11.5f)); g.drawFittedText (text, getLocalBounds().reduced (8, 5), where, 2);
}

void SoundView::drawSound (Canvas& c, const Material& m)
{
    const auto s = screen(); const auto on = plugin.plain (oscParam (index, osc::on)) > 0.5f; const auto a = juce::jmin (get (src::start), get (src::end)), b = juce::jmax (get (src::start), get (src::end));
    const auto xOf = [&] (float n) { return s.getX() + n * s.getWidth(); }; const auto looped = (Loop) (int) get (src::loop) != Loop::off && (kind != Kind::sample || (Slices) (int) get (src::slices) == Slices::off);
    const auto l0 = juce::jmax (a, juce::jmin (get (src::loopStart), get (src::loopEnd))), l1 = juce::jmin (b, juce::jmax (get (src::loopStart), get (src::loopEnd)));
    if (kind == Kind::sample && looped && l1 > l0) c.rect ({ xOf (l0), s.getY(), (l1 - l0) * s.getWidth(), s.getHeight() }, palette.accent.withAlpha (0.1f));
    // Le son en grains dressés : pleins dans la zone jouée, éteints dehors.
    const auto count = juce::jmax (1, (int) (s.getWidth() / 2.6f)); const auto tall = s.getHeight() * 0.46f, middle = s.getCentreY();
    for (int i = 0; i < count; ++i)
    {
        auto low = 0.0f, high = 0.0f; for (int k = i * Material::columns / count, e = juce::jmax (k + 1, (i + 1) * Material::columns / count); k < e; ++k) { low = juce::jmin (low, m.overview[(size_t) k].x); high = juce::jmax (high, m.overview[(size_t) k].y); }
        const auto n = ((float) i + 0.5f) / (float) count; const auto inside = on && n >= a && n <= b;
        c.grain (xOf (n), middle - tall * 0.5f * (high + low), 0, juce::jmax (0.4f, tall * 0.5f * (high - low)), 1.3f, inside ? palette.accent.withAlpha (0.85f) : palette.edge.withAlpha (0.7f));
    }
    const auto line = [&] (float n, juce::Colour ink, float wide) { c.rect ({ xOf (n) - wide * 0.5f, s.getY(), wide, s.getHeight() }, ink); };
    if (kind == Kind::sample)
    {
        const auto cut = (Slices) (int) get (src::slices); if (cut == Slices::hits) { for (const auto h : m.hits) line (a + (b - a) * (float) h / (float) m.clip().length, palette.soft.withAlpha (0.8f), 1); }
        else if (cut != Slices::off) for (int k = 1, n = 2 << (int) cut; k < n; ++k) line (a + (b - a) * (float) k / (float) n, palette.soft.withAlpha (0.8f), 1);
    }
    if (kind == Kind::sample && looped) for (const auto n : { l0, l1 }) { line (n, palette.accent, 1); c.rect ({ xOf (n) - 3, s.getBottom() - 6, 6, 6 }, palette.accent); }
    for (const auto n : { a, b }) { line (n, palette.text.withAlpha (0.9f), 1); c.rect ({ xOf (n) - 3, s.getY(), 6, 6 }, palette.text); }
    if (! on) return;
    const auto& d = plugin.display(); const auto playing = d.voices.load() > 0; const auto head = playing ? d.head[index].load() : kind == Kind::sample ? -1.0f : a + (b - a) * plugin.plain (oscParam (index, osc::pos));
    if (playing && kind == Kind::granular) for (int i = 0; i < d.grains[index].load(); ++i) if (const auto x = d.grain[index][i].load(); x >= 0 && x <= 1) c.grain (xOf (x), s.getY() + s.getHeight() * (0.12f + 0.76f * (float) ((i * 7) % Trace::most) / Trace::most), 1.6f, 0, 2.2f, spark.withAlpha (0.8f));
    if (head >= 0 && head <= 1) line (head, spark, 1.5f);
}

void SoundView::drawZones (Canvas& c, const Material& m)
{
    const auto s = screen(); auto first = 127, last = 0; for (const auto& z : m.zones) { first = juce::jmin (first, (int) z.root - 12, juce::jmax (24, z.lowKey)); last = juce::jmax (last, (int) z.root + 12, juce::jmin (108, z.highKey)); }
    first = juce::jlimit (0, 127, first); last = juce::jlimit (first + 1, 128, last + 1);
    const auto xOf = [&] (int n) { return s.getX() + s.getWidth() * (float) (juce::jlimit (first, last, n) - first) / (float) (last - first); }; const auto yOf = [&] (int v) { return s.getBottom() - s.getHeight() * (float) v / 128; };
    for (size_t i = 0; i < m.zones.size(); ++i)
    {
        const auto& z = m.zones[i]; const juce::Rectangle<float> r (juce::Point<float> (xOf (z.lowKey), yOf (z.highVelocity + 1)), juce::Point<float> (xOf (z.highKey + 1), yOf (z.lowVelocity)));
        c.rect (r.reduced (0.75f), palette.accent.withAlpha (i % 2 ? 0.2f : 0.32f)); const auto x = 0.5f * (xOf ((int) z.root) + xOf ((int) z.root + 1)); c.rect ({ x - 1, r.getY() + 1, 2, juce::jmax (0.0f, r.getHeight() - 2) }, palette.accent.withAlpha (0.8f));
    }
}

void SoundView::drawSieve (Canvas& c, const Material*)
{
    const auto s = screen(); const auto shape = plugin.sieve (index); const auto count = c.columns(); heights.assign ((size_t) count, 0); const auto live = get (src::sieve) > 0.001f; const auto move = get (src::sieveShift) / 12 / 9.965784f;
    const auto yOf = [&] (float y) { return s.getBottom() - y * s.getHeight(); }; const auto at = [&] (int i, float by) { return yOf (shape.at (juce::jlimit (0.0f, 1.0f, (c.toPoints (i) - s.getX()) / s.getWidth() - by))); };
    if (std::abs (move) > 0.001f && live) { for (int i = 0; i < count; ++i) heights[(size_t) i] = at (i, move); c.curve (heights, 1, spark.withAlpha (0.8f), 6); }
    for (int i = 0; i < count; ++i) heights[(size_t) i] = at (i, 0);
    const auto ink = live ? palette.accent : palette.edge; c.below (heights, 0.3f, 0.05f, ink); c.curve (heights, 1.6f, ink, 6);
    for (const auto& p : shape.points) c.grain (s.getX() + p.x * s.getWidth(), yOf (p.y), 0, 0, 6, palette.text);
}

int SoundView::markerNear (float x) const
{
    const auto s = screen(); auto best = -1; auto distance = 9.0f; const auto look = [&] (int k) { const auto d = std::abs (s.getX() + get (k) * s.getWidth() - x); if (d < distance) { distance = d; best = k; } };
    look (src::start); look (src::end); if (kind == Kind::sample && (Loop) (int) get (src::loop) != Loop::off) { distance += 0.01f; look (src::loopStart); look (src::loopEnd); }
    return best;
}
int SoundView::pointNear (juce::Point<float> p, const Shape& shape) const
{ const auto s = screen(); for (size_t i = 0; i < shape.points.size(); ++i) if (p.getDistanceFrom ({ s.getX() + shape.points[i].x * s.getWidth(), s.getBottom() - shape.points[i].y * s.getHeight() }) < 9) return (int) i; return -1; }

/** « held » : un point de la courbe, ou le paramètre qu'on tire (src, ou -2 pour la position). */
void SoundView::mouseDown (const juce::MouseEvent& e)
{
    held = -1; const auto s = screen();
    if (sieve)
    {
        auto shape = plugin.sieve (index); held = pointNear (e.position, shape); if (held >= 0 || e.getNumberOfClicks() > 1) return;
        const auto x = juce::jlimit (0.002f, 0.998f, (e.position.x - s.getX()) / s.getWidth()), y = juce::jlimit (0.0f, 1.0f, (s.getBottom() - e.position.y) / s.getHeight()); auto at = 0; while (at < (int) shape.points.size() && shape.points[(size_t) at].x < x) ++at;
        auto p = shape.points[(size_t) juce::jmax (0, at - 1)]; p.x = x; p.y = y; p.curve = 0; shape.points.insert (shape.points.begin() + at, p); held = at; plugin.setSieve (index, shape); if (get (src::sieve) < 0.001f) plugin.change (srcParam (index, src::sieve), 1);
        return;
    }
    if (kind == Kind::multisample || plugin.sources.hold (index) == nullptr) return;
    if (const auto k = markerNear (e.position.x); k >= 0) { held = k; plugin.parameter (srcParam (index, k)).beginChangeGesture(); }
    else if (kind != Kind::sample) { held = -2; plugin.parameter (oscParam (index, osc::pos)).beginChangeGesture(); mouseDrag (e); }
}
void SoundView::mouseDrag (const juce::MouseEvent& e)
{
    if (held == -1) return; const auto s = screen(); const auto x = juce::jlimit (0.0f, 1.0f, (e.position.x - s.getX()) / s.getWidth());
    if (sieve)
    {
        auto shape = plugin.sieve (index); const auto last = (int) shape.points.size() - 1; if (held > last) return; auto& p = shape.points[(size_t) held]; p.y = juce::jlimit (0.0f, 1.0f, (s.getBottom() - e.position.y) / s.getHeight());
        if (held > 0 && held < last) p.x = juce::jlimit (shape.points[(size_t) held - 1].x, shape.points[(size_t) held + 1].x, x);
        plugin.setSieve (index, shape); return;
    }
    if (held == -2) { const auto a = juce::jmin (get (src::start), get (src::end)), b = juce::jmax (get (src::start), get (src::end)); plugin.parameter (oscParam (index, osc::pos)).setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, (x - a) / juce::jmax (0.001f, b - a))); }
    else plugin.parameter (srcParam (index, held)).setValueNotifyingHost (x);
}
void SoundView::mouseUp (const juce::MouseEvent&)
{ if (! sieve && held != -1) plugin.parameter (held == -2 ? oscParam (index, osc::pos) : srcParam (index, held)).endChangeGesture(); held = -1; }
void SoundView::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! sieve) return; auto shape = plugin.sieve (index); const auto i = pointNear (e.position, shape);
    if (i > 0 && i + 1 < (int) shape.points.size()) { shape.points.erase (shape.points.begin() + i); held = -1; plugin.setSieve (index, shape); }
}

//==============================================================================
Picker::Picker (Processor& p, int o) : juce::Button ("Sound"), plugin (p), index (o) { setTitle ("Sound or wavetable"); setTooltip ("Choose a sound, or drop a file on this oscillator"); tick(); }
void Picker::tick()
{
    const auto now = keyOf (plugin.drawings.load(), plugin.sources.arrivals(), (int) plugin.engineOf (index), plugin.plain (oscParam (index, osc::table)), plugin.sources.failed (index)); if (now == key) return;
    key = now; shown = plugin.nameOfSound (index); lost = plugin.sources.failed (index); repaint();
}
void Picker::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f); g.setColour (palette.night.withAlpha (0.65f)); g.fillRoundedRectangle (area, 5); g.setColour (lost ? spark : over ? palette.edge : palette.seam); g.drawRoundedRectangle (area, 5, 1);
    juce::Path arrow; const auto x = (float) getWidth() - 11, y = (float) getHeight() * 0.5f; arrow.startNewSubPath (x - 3, y - 1.5f); arrow.lineTo (x, y + 1.5f); arrow.lineTo (x + 3, y - 1.5f); g.setColour (palette.soft); g.strokePath (arrow, juce::PathStrokeType (1.4f));
    g.setColour (lost ? spark : palette.text); g.setFont (font (12.0f)); g.drawFittedText (shown, getLocalBounds().withTrimmedLeft (7).withTrimmedRight (19), juce::Justification::centredLeft, 1, 0.75f);
}
void Picker::choose (int i)
{
    if (plugin.engineOf (index) == Kind::wavetable) { plugin.setWave (index, {}); plugin.change (oscParam (index, osc::table), (float) i); }
    else plugin.setSound (index, "factory:" + juce::String (factorySounds[i].name));
    tick();
}
void Picker::browse (bool asTable)
{
    const auto instrument = ! asTable && plugin.engineOf (index) == Kind::multisample; chooser = std::make_unique<juce::FileChooser> (asTable ? "Open a wavetable" : instrument ? "Open an SFZ instrument" : "Open a sound", juce::File(), instrument ? "*.sfz" : "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, asTable] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) plugin.openFile (index, c.getResult(), asTable); });
}
/** Le dessin d'une table, pris vers son milieu : calculé une fois, sans construire la table. */
static std::unique_ptr<juce::Drawable> tableIcon (int table, bool chosen)
{
    static std::map<int, juce::Path> known; auto& path = known[table]; if (path.isEmpty()) path = waveIcon (detail::frameOf (table, 0.45), { 0, 0, 30, 16 });
    auto d = std::make_unique<juce::DrawablePath>(); d->setPath (path); d->setFill (juce::Colours::transparentBlack); d->setStrokeFill (chosen ? palette.accent : palette.soft); d->setStrokeThickness (1.2f); return d;
}
juce::PopupMenu Picker::menu()
{
    juce::PopupMenu m; const auto kind = plugin.engineOf (index); const auto wave = kind == Kind::wavetable; const auto now = wave ? plugin.waveOf (index) : plugin.soundOf (index); const auto own = now.isNotEmpty() && ! now.startsWith ("factory:");
    if (wave) for (const auto& group : tableGroups)
    {
        juce::PopupMenu family; auto here = false;
        for (const auto i : group.tables) { const auto chosen = ! own && (int) plugin.plain (oscParam (index, osc::table)) == i; here |= chosen; juce::PopupMenu::Item item (tableNames[(size_t) i]); item.setTicked (chosen).setImage (tableIcon (i, chosen)).setAction ([this, i] { choose (i); }); family.addItem (std::move (item)); }
        m.addSubMenu (group.name, family, true, nullptr, here);
    }
    else for (int i = 0; i < (int) std::size (factorySounds); ++i) if (const auto& s = factorySounds[i]; s.instrument == (kind == Kind::multisample) && ! s.old) m.addItem (s.name, true, now == "factory:" + juce::String (s.name), [this, i] { choose (i); });
    m.addSeparator(); if (own) m.addItem (plugin.nameOfSound (index), true, true, [] {});
    m.addItem (plugin.sources.failed (index) ? "Locate the file..." : wave ? "Open a wavetable..." : kind == Kind::multisample ? "Open an SFZ..." : "Open a sound...", [this, wave] { browse (wave); });
    if (const auto f = own ? import::resolve (now, {}) : juce::File(); f != juce::File())
    {
        m.addItem ("Show in Finder", [f] { f.revealToUser(); });
        if (! wave && import::isSound (f)) m.addItem ("Use as a wavetable", [this, f] { plugin.openFile (index, f, true); });
        if (wave) m.addItem ("Use as a sample", [this, f] { plugin.openFile (index, f, false); });
    }
    return m;
}
void Picker::showMenu() { menu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withParentComponent (menuHome (*this)).withMinimumWidth (getWidth()).withStandardItemHeight (26)); }
void Picker::step (int way)
{
    std::vector<int> all; auto at = -1; const auto kind = plugin.engineOf (index);
    if (kind == Kind::wavetable) { const auto own = plugin.waveOf (index).isNotEmpty(); for (const auto& group : tableGroups) for (const auto i : group.tables) { if (! own && (int) plugin.plain (oscParam (index, osc::table)) == i) at = (int) all.size(); all.push_back (i); } }
    else for (int i = 0; i < (int) std::size (factorySounds); ++i) if (const auto& f = factorySounds[i]; f.instrument == (kind == Kind::multisample) && ! f.old) { if (plugin.soundOf (index) == "factory:" + juce::String (f.name)) at = (int) all.size(); all.push_back (i); }
    if (const auto n = (int) all.size(); n > 0) choose (all[(size_t) (at < 0 ? (way > 0 ? 0 : n - 1) : (at + way + n) % n)]);
}

//==============================================================================
WarpMenu::WarpMenu (Processor& p, int o, int w, bool wave, bool spec) : juce::Button ("Warp " + juce::String (w + 1)), plugin (p), index (o), which (w), wavetable (wave), spectral (spec)
{
    setTitle (getName()); setTooltip ("Bends the wave. FM, PD, AM and RM listen to another oscillator, chosen in the same menu");
    for (const auto k : { osc::warp1, osc::warp2, osc::from, osc::from2 }) links.add (new juce::ParameterAttachment (p.parameter (oscParam (o, k)), [this] (float) { repaint(); }));
}
juce::String WarpMenu::text() const
{
    float p[osc::count]; for (const auto k : { osc::from, osc::from2 }) p[k] = plugin.plain (oscParam (index, k)); const auto w = (Warp) (int) plugin.plain (oscParam (index, which == 0 ? osc::warp1 : osc::warp2));
    const auto name = juce::String (warpNames[(size_t) w]); return listens (w) ? name + " (" + juce::String (warpSources[(size_t) warpSourceOf (p, which)]).replace ("Osc ", "") + ")" : name;
}
void WarpMenu::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto area = getLocalBounds().toFloat().reduced (0.5f); g.setColour (palette.night.withAlpha (0.65f)); g.fillRoundedRectangle (area, 5); g.setColour (over ? palette.edge : palette.seam); g.drawRoundedRectangle (area, 5, 1);
    juce::Path arrow; const auto x = (float) getWidth() - 10, y = (float) getHeight() * 0.5f; arrow.startNewSubPath (x - 3, y - 1.5f); arrow.lineTo (x, y + 1.5f); arrow.lineTo (x + 3, y - 1.5f); g.setColour (palette.soft); g.strokePath (arrow, juce::PathStrokeType (1.4f));
    const auto t = text(); g.setColour (t == "Off" ? palette.soft : palette.text); g.setFont (font (12.0f)); g.drawFittedText (t, getLocalBounds().withTrimmedLeft (6).withTrimmedRight (17), juce::Justification::centredLeft, 1, 0.75f);
}
/** Un enregistrement n'a pas de cycle à déformer : ne restent que les effets qui ont un sens pour lui. */
bool WarpMenu::usable (Warp w) const { return wavetable || w == Warp::off || w == Warp::fold || w == Warp::am || w == Warp::rm || ((w == Warp::fm || w == Warp::pd) && ! spectral); }
juce::PopupMenu WarpMenu::menu()
{
    juce::PopupMenu m; const auto now = text(); const auto put = [&] (juce::PopupMenu& to, Warp w) { const auto n = juce::String (warpNames[(size_t) w]); to.addItem (n, usable (w), now == n, [this, w] { choose (w, 0); }); };
    put (m, Warp::off); const std::pair<const char*, std::vector<Warp>> families[] { { "Sync", { Warp::sync, Warp::softSync } }, { "Bend", { Warp::bendPlus, Warp::bendMinus, Warp::bendIn, Warp::bendOut } }, { "Shape", { Warp::squeeze, Warp::skew, Warp::mirror, Warp::stairs, Warp::fold } } };
    for (const auto& [name, list] : families) { juce::PopupMenu sub; for (const auto w : list) put (sub, w); m.addSubMenu (name, sub); }
    m.addSeparator();
    for (const auto w : { Warp::fm, Warp::pd, Warp::am, Warp::rm })
    { juce::PopupMenu sub; for (int k = 0; k < (int) warpSources.size(); ++k) sub.addItem ("From " + juce::String (warpSources[(size_t) k]) + (k == index ? " (itself)" : ""), usable (w), now.startsWith (warpNames[(size_t) w]) && now.contains ("(" + juce::String (warpSources[(size_t) k]).replace ("Osc ", "") + ")"), [this, w, k] { choose (w, k); }); m.addSubMenu (warpNames[(size_t) w], sub, usable (w)); }
    return m;
}
void WarpMenu::clicked() { menu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withParentComponent (menuHome (*this)).withStandardItemHeight (26)); }
void WarpMenu::choose (Warp w, int from)
{
    plugin.history.whole ("Warp", [&]
    {
        const auto q = [this] (int k) { return oscParam (index, k); };
        if (listens (w))
        {
            // La seconde suivait la première : elle garde ce qu'elle écoutait.
            if (which == 0 && plugin.plain (q (osc::from2)) < 0.5f && listens ((Warp) (int) plugin.plain (q (osc::warp2)))) plugin.change (q (osc::from2), plugin.plain (q (osc::from)) + 1);
            if (which == 0) plugin.change (q (osc::from), (float) from); else plugin.change (q (osc::from2), (float) from + 1);
        }
        plugin.change (q (which == 0 ? osc::warp1 : osc::warp2), (float) (int) w);
    });
}
}
