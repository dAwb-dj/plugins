#include "Editor.h"

namespace limaille
{
static juce::Path trace (const Sketch::Frame& f, juce::Rectangle<float> r, int points)
{ juce::Path p; for (int i = 0; i <= points; ++i) { const auto v = f[(size_t) (i * (Sketch::size - 1) / points)]; const juce::Point<float> q (r.getX() + r.getWidth() * (float) i / (float) points, r.getCentreY() - 0.5f * r.getHeight() * juce::jlimit (-1.0f, 1.0f, v)); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } return p; }

void CycleView::paint (juce::Graphics& g)
{
    drawBack (g); const auto r = screen(); g.setColour (palette.edge.withAlpha (0.35f)); for (int i = 0; i <= 8; ++i) g.fillRect (r.getX() + r.getWidth() * (float) i / 8, r.getY(), 1.0f, r.getHeight()); for (const auto k : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) g.fillRect (r.getX(), r.getY() + r.getHeight() * k, r.getWidth(), 1.0f);
    glow (g, trace (desk.now(), r, juce::jmin (1024, getWidth() * 2)), palette.accent, 1.8f);
}
void CycleView::mouseDown (const juce::MouseEvent& e) { desk.before(); last = e.position; start = desk.now(); mouseDrag (e); }
void CycleView::mouseDrag (const juce::MouseEvent& e)
{
    const auto r = screen(); auto& f = desk.now(); if (e.mods.isShiftDown()) { f = start; last = e.mouseDownPosition; }
    const auto place = [&] (juce::Point<float> p) { return juce::Point<float> (juce::jlimit (0.0f, (float) Sketch::size - 1, (p.x - r.getX()) / r.getWidth() * Sketch::size), juce::jlimit (-1.0f, 1.0f, (r.getCentreY() - p.y) / (0.5f * r.getHeight()))); };
    auto a = place (last), b = place (e.position); if (a.x > b.x) std::swap (a, b); for (int i = (int) a.x; i <= (int) b.x; ++i) f[(size_t) i] = b.x - a.x < 1 ? place (e.position).y : a.y + (b.y - a.y) * juce::jlimit (0.0f, 1.0f, ((float) i - a.x) / (b.x - a.x));
    last = e.position; ++desk.version; repaint(); desk.after (false);
}

void HarmonicView::paint (juce::Graphics& g)
{
    if (const auto k = state(); k != read) { read = k; levels = Sketch::harmonics (desk.now()); }
    drawBack (g); const auto r = screen(); const auto w = r.getWidth() / Sketch::shownHarmonics;
    for (int h = 0; h < Sketch::shownHarmonics; ++h)
    {
        const auto c = juce::Rectangle<float> (r.getX() + w * (float) h, r.getY(), w, r.getHeight()).reduced (0.8f, 0); const auto v = juce::jlimit (0.0f, 1.0f, std::sqrt (levels[(size_t) h])); g.setColour (palette.night.withAlpha (0.4f)); g.fillRect (c); g.setColour (palette.accent.withAlpha (0.85f)); g.fillRect (c.withTrimmedTop (c.getHeight() * (1 - v)));
        if (h == 0 || (h + 1) % 8 == 0) { g.setColour (palette.soft); g.setFont (font (10.0f)); g.drawText (juce::String (h + 1), juce::Rectangle<float> (c.getCentreX() - 14, r.getBottom() + 1, 28, 12), juce::Justification::centred); }
    }
}
void HarmonicView::mouseDown (const juce::MouseEvent& e) { desk.before(); mouseDrag (e); }
void HarmonicView::mouseDrag (const juce::MouseEvent& e)
{
    // La hauteur suit la racine du niveau : les harmoniques faibles restent lisibles.
    const auto r = screen(); const auto h = juce::jlimit (1, Sketch::shownHarmonics, 1 + (int) ((e.position.x - r.getX()) / r.getWidth() * Sketch::shownHarmonics)); const auto v = e.mods.isRightButtonDown() ? 0.0f : juce::jlimit (0.0f, 1.0f, (r.getBottom() - e.position.y) / r.getHeight());
    Sketch::setHarmonic (desk.now(), h, v * v); ++desk.version; repaint(); desk.after (false);
}

void FrameStrip::paint (juce::Graphics& g)
{
    drawBack (g); const auto w = wide(); const auto n = (int) desk.table.frames.size();
    for (int i = 0; i < n; ++i)
    {
        const auto c = juce::Rectangle<float> (6 + w * (float) i, 5, w, (float) getHeight() - 10).reduced (1, 0); const auto on = i == desk.frame; g.setColour (on ? palette.accent.withAlpha (0.25f) : palette.night.withAlpha (0.45f)); g.fillRoundedRectangle (c, 3); if (on) { g.setColour (palette.accent); g.drawRoundedRectangle (c, 3, 1); }
        g.setColour (on ? palette.text : palette.accent.withAlpha (0.8f)); g.strokePath (trace (desk.table.frames[(size_t) i], c.reduced (w > 20 ? 3.0f : 1.0f, 12), juce::jmax (12, (int) w)), juce::PathStrokeType (1)); if (w > 18 || i % 8 == 0) { g.setColour (palette.soft); g.setFont (font (10.0f)); g.drawText (juce::String (i + 1), c.reduced (3, 1).withWidth (20), juce::Justification::topLeft); }
    }
}
void FrameStrip::mouseDown (const juce::MouseEvent& e) { desk.frame = at (e.position.x); moved = false; repaint(); }
void FrameStrip::mouseDrag (const juce::MouseEvent& e)
{ const auto to = at (e.position.x); if (to == desk.frame || e.getDistanceFromDragStart() < 6) return; if (! moved) desk.before(); moved = true; auto& f = desk.table.frames; auto held = std::move (f[(size_t) desk.frame]); f.erase (f.begin() + desk.frame); f.insert (f.begin() + to, std::move (held)); desk.frame = to; ++desk.version; repaint(); }

//==============================================================================
struct Idea { const char* name; const char* text; bool harmonic; };
static constexpr Idea ideas[] { { "Bent sine", "sin(tau*x + 3*t*sin(tau*x))", false }, { "Saw into square", "(1-t)*saw(x) + t*square(x)", false }, { "Closing pulse", "tanh(12*(sine(x) - 0.9*t))", false }, { "Ringing cut", "sine(x*(1+floor(12*t))) * (1-x)", false }, { "Fold what is there", "sin(w*(1+6*t))", false }, { "Rough edge", "0.8*w + 0.2*noise(x)", false },
                                { "Falling harmonics", "1/h^(1+2*t)", true }, { "Every third", "max(0, 1-(h%3))/h", true }, { "Moving bump", "exp(-((h-1-30*t)/3)^2)", true }, { "Comb", "abs(cos(h*(0.2+t)))/h", true } };

TableCard::TableCard (Processor& p) : Card (p)
{
    desk.before = [this] { remember(); }; desk.after = [this] (bool last) { send (last); }; cycle = &add (new CycleView (p, desk)); bars = &add (new HarmonicView (p, desk)); strip = &add (new FrameStrip (p, desk));
    for (int o = 0; o < oscCount; ++o) { auto& t = tabs[o]; t.setButtonText ("Osc " + juce::String::charToString ((juce::juce_wchar) ('A' + o))); t.setConnectedEdges ((o > 0 ? juce::Button::ConnectedOnLeft : 0) | (o + 1 < oscCount ? juce::Button::ConnectedOnRight : 0)); t.setTooltip ("Draw the wavetable of this oscillator"); t.onClick = [this, o] { open (o); }; addAndMakeVisible (t); }
    const auto put = [this] (auto* c, auto f) { add (c); c->onClick = f; return c; };
    morph = &add (new Pick ("Between frames", { "Fade between", "Slide harmonics", "Jump" }, "How the table moves from one drawn frame to the next", [this] (int i) { remember(); desk.table.morph = (Sketch::Morph) i; send (true); }));
    starts.setTitle ("Start from"); starts.setTextWhenNothingSelected ("Start from"); starts.setTooltip ("Copies a factory table here, to change it"); starts.addItem ("One sine", 100); for (int i = 0; i < (int) tableNames.size(); ++i) starts.addItem (tableNames[(size_t) i], i + 1); addAndMakeVisible (starts);
    starts.onChange = [this] { const auto i = starts.getSelectedId(); if (i == 0) return; remember(); desk.table = i == 100 ? Sketch() : Sketch::from (*TableStore::get().load (i - 1)); desk.frame = 0; starts.setSelectedId (0, juce::dontSendNotification); send (true); };
    tools.setTitle ("Tools"); tools.setTextWhenNothingSelected ("Tools"); tools.setTooltip ("Changes to the chosen frame"); { const char* names[] { "Smooth", "Full level", "Upside down", "Backwards", "Join the ends", "Align phases", "Soften the top", "Full level, all frames" }; for (int i = 0; i < 8; ++i) tools.addItem (names[i], i + 1); } addAndMakeVisible (tools);
    tools.onChange = [this] { if (const auto i = tools.getSelectedId(); i > 0) { tools.setSelectedId (0, juce::dontSendNotification); use (i); } };
    open_ = put (new GlyphButton (Glyph::open, "Import", "Opens a WAV, AIFF or FLAC file as frames. You can also drop one here"), [this] { chooser = std::make_unique<juce::FileChooser> ("Open a wavetable", juce::File(), "*.wav;*.aif;*.aiff;*.flac"); chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) read (c.getResult()); }); });
    save = put (new GlyphButton (Glyph::save, "Export", "Writes the table to a WAV file, 2048 samples per frame"), [this] { chooser = std::make_unique<juce::FileChooser> ("Export the wavetable", juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("Limaille table.wav"), "*.wav"); chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& c) { if (c.getResult() != juce::File()) write (c.getResult().withFileExtension ("wav")); }); });
    undo = put (new GlyphButton (Glyph::undo, "", "Undo the last change"), [this] { if (past.empty()) return; desk.table = std::move (past.back().first); desk.frame = past.back().second; past.pop_back(); send (true); });
    done = put (new GlyphButton (Glyph::left, "Back", "Back to the oscillators"), [this] { if (onClose) onClose(); });
    more = put (new GlyphButton (Glyph::add, "", "Adds a frame after this one, halfway to the next"), [this] { insert (true); }); twin = put (new GlyphButton (Glyph::copy, "", "Copies this frame"), [this] { insert (false); });
    less = put (new GlyphButton (Glyph::remove, "", "Removes this frame"), [this] { auto& f = desk.table.frames; if (f.size() < 2) return; remember(); f.erase (f.begin() + desk.frame); desk.frame = juce::jmin (desk.frame, (int) f.size() - 1); send (true); });
    kind = &add (new Pick ("Formula for", { "Wave =", "Harmonic =" }, "Wave: the value at x, from 0 to 1 along the cycle. Harmonic: the level of harmonic number h", [] (int) {})); kind->show (0);
    formula.setTitle ("Formula"); formula.setFont (font (13.0f)); formula.setIndents (7, 4); formula.setTextToShowWhenEmpty ("sin(tau*x + 3*t*sin(tau*x))", palette.edge); formula.setTooltip ("x: place in the cycle, t: place in the table, h: harmonic, w: the present wave. Functions: sine saw tri square noise sin cos tanh abs floor sqrt exp log min max"); formula.onReturnKey = [this] { compute (false); }; formula.setInputRestrictions (400); addAndMakeVisible (formula);
    hints.setTitle ("Ideas"); hints.setTextWhenNothingSelected ("Ideas"); hints.setTooltip ("Formulas to start from"); for (int i = 0; i < (int) std::size (ideas); ++i) hints.addItem (ideas[i].name, i + 1); addAndMakeVisible (hints); hints.onChange = [this] { if (const auto i = hints.getSelectedId(); i > 0) { formula.setText (ideas[i - 1].text); kind->show (ideas[i - 1].harmonic ? 1 : 0); hints.setSelectedId (0, juce::dontSendNotification); } };
    one.setButtonText ("This frame"); one.setTooltip ("Computes the formula for this frame"); one.onClick = [this] { compute (false); }; all.setButtonText ("All frames"); all.setTooltip ("Computes the formula for every frame, with t going from 0 to 1. A single frame becomes 16"); all.onClick = [this] { compute (true); }; addAndMakeVisible (one); addAndMakeVisible (all);
}

void TableCard::open (int o)
{
    osc = o; for (int i = 0; i < oscCount; ++i) tabs[i].setToggleState (i == o, juce::dontSendNotification); past.clear(); message.clear(); seen = -1; tick (true);
}
juce::int64 TableCard::source() const { return shared::style::keyOf (plugin.waveOf (osc).hashCode64(), plugin.state.state.getProperty (Processor::key ("drawn", osc)).toString().hashCode64(), (int) plugin.plain (oscParam (osc, osc::table)), osc, ! plugin.waveOf (osc).startsWith ("drawn:") && plugin.sources.busy (osc)); }
void TableCard::fetch()
{
    // La table entendue en ce moment : dessinée ici, importée, ou d'usine.
    seen = source(); desk.frame = 0; const auto wave = plugin.waveOf (osc); if (! (wave.startsWith ("drawn:") && Sketch::parse (plugin.state.state.getProperty (Processor::key ("drawn", osc)).toString().toStdString(), desk.table)))
    { const auto own = wave.isEmpty() ? nullptr : plugin.sources.holdTable (osc); desk.table = Sketch::from (own != nullptr ? *own : *TableStore::get().load ((int) plugin.plain (oscParam (osc, osc::table)))); }
    ++desk.version; refresh();
}
void TableCard::refresh() { morph->show ((int) desk.table.morph); less->setEnabled (desk.table.frames.size() > 1); more->setEnabled ((int) desk.table.frames.size() < Sketch::most); twin->setEnabled ((int) desk.table.frames.size() < Sketch::most); undo->setEnabled (! past.empty()); repaint(); }
void TableCard::tick (bool changed) { if (! isMouseButtonDown (true) && checked != plugin.drawings.load() + plugin.sources.arrivals() * 100003 + (int) plugin.plain (oscParam (osc, osc::table)) * 7919) { checked = plugin.drawings.load() + plugin.sources.arrivals() * 100003 + (int) plugin.plain (oscParam (osc, osc::table)) * 7919; if (source() != seen) { past.clear(); fetch(); } } else if (seen == -1) fetch(); Card::tick (changed); }

void TableCard::remember() { past.emplace_back (desk.table, desk.frame); if (past.size() > 24) past.erase (past.begin()); message.clear(); }
/** Pendant un geste, la table entendue suit avec un peu de retard ; au relâchement elle est exacte. */
void TableCard::send (bool last)
{
    ++desk.version; const auto now = juce::Time::getMillisecondCounter(); if (! last && now - sent < 150) return; sent = now;
    plugin.setDrawn (osc, desk.table); seen = source(); if (last) refresh();
}
void TableCard::insert (bool halfway)
{
    auto& f = desk.table.frames; if ((int) f.size() >= Sketch::most) return; remember(); auto made = desk.now(); if (halfway && desk.frame + 1 < (int) f.size()) { const auto& next = f[(size_t) desk.frame + 1]; for (size_t i = 0; i < made.size(); ++i) made[i] = 0.5f * (made[i] + next[i]); }
    f.insert (f.begin() + desk.frame + 1, std::move (made)); ++desk.frame; send (true);
}
void TableCard::use (int tool)
{
    remember(); auto& f = desk.now(); const auto n = (int) f.size(); const auto old = f;
    switch (tool)
    {
        case 1: for (int i = 0; i < n; ++i) { auto sum = 0.0f; for (int k = -8; k <= 8; ++k) sum += old[(size_t) ((i + k + n) % n)]; f[(size_t) i] = sum / 17; } break;
        case 2: Sketch::level (f); break;
        case 3: for (auto& v : f) v = -v; break;
        case 4: std::reverse (f.begin(), f.end()); break;
        case 5: for (int i = 0; i < n; ++i) f[(size_t) i] -= (old.back() - old.front()) * ((float) i / (float) (n - 1) - 0.5f); break;
        case 6: { auto s = Sketch::spectrum (f); for (int h = 1; h < n / 2; ++h) { s[(size_t) h] = std::complex<double> (0, -std::abs (s[(size_t) h])); s[(size_t) (n - h)] = std::conj (s[(size_t) h]); } s[0] = 0; f = Sketch::wave (std::move (s)); Sketch::level (f); break; }
        case 7: { auto s = Sketch::spectrum (f); for (int h = 1; h < n / 2; ++h) { s[(size_t) h] /= 1 + std::pow (h / 24.0, 2); s[(size_t) (n - h)] = std::conj (s[(size_t) h]); } f = Sketch::wave (std::move (s)); break; }
        default: for (auto& w : desk.table.frames) Sketch::level (w); break;
    }
    send (true);
}
void TableCard::compute (bool every)
{
    const Formula f (formula.getText().toStdString()); if (! f.problem.empty()) { message = f.problem; repaint(); return; } const auto harmonic = kind->getSelectedId() == 2;
    remember(); auto& t = desk.table; if (every && t.frames.size() == 1) { const auto only = t.frames[0]; t.frames.assign (16, only); } if (every) for (int i = 0; i < (int) t.frames.size(); ++i) t.apply (f, i, harmonic); else t.apply (f, desk.frame, harmonic); send (true);
}
bool TableCard::read (const juce::File& f)
{ const auto got = import::table (f); if (got.table == nullptr) { message = got.problem; repaint(); return false; } remember(); desk.table = Sketch::from (*got.table); desk.frame = 0; if (got.table->frameCount() > Sketch::most) message = "Kept 64 of " + juce::String (got.table->frameCount()) + " frames"; send (true); return true; }
bool TableCard::write (const juce::File& f)
{ const auto ok = import::writeTable (f, *desk.table.build()); message = ok ? "Saved " + f.getFileName() : "Could not write " + f.getFileName(); repaint(); return ok; }

void TableCard::paint (juce::Graphics& g)
{ Card::paint (g); g.setFont (font (11.5f)); g.setColour (message.isNotEmpty() ? spark : palette.soft); const auto n = (int) desk.table.frames.size(); g.drawText (message.isNotEmpty() ? message : "Frame " + juce::String (desk.frame + 1) + " of " + juce::String (n) + ". The table is kept inside the project and its presets", note, juce::Justification::centredLeft); }
void TableCard::resized()
{
    auto a = getLocalBounds().reduced (10, 8); auto r = a.removeFromTop (24); const auto left = [&] (juce::Component& c, int w, int gap = 6) { c.setBounds (r.removeFromLeft (w)); r.removeFromLeft (gap); }; const auto right = [&] (juce::Component& c, int w) { c.setBounds (r.removeFromRight (w)); r.removeFromRight (6); };
    left (*done, 66, 14); for (int o = 0; o < oscCount; ++o) left (tabs[o], 58, o == 2 ? 14 : 0); left (starts, 130); left (tools, 100); left (*morph, 140); right (*undo, 28); right (*save, 80); right (*open_, 80); a.removeFromTop (7);
    r = a.removeFromBottom (16); note = r; a.removeFromBottom (4); r = a.removeFromBottom (24); left (*kind, 100); right (all, 92); right (one, 92); right (hints, 90); formula.setBounds (r); a.removeFromBottom (7);
    auto low = a.removeFromBottom (82); a.removeFromBottom (7); auto keys = low.removeFromRight (28); low.removeFromRight (6); for (auto* b : { more, twin, less }) { b->setBounds (keys.removeFromTop (24)); keys.removeFromTop (5); } strip->setBounds (low);
    cycle->setBounds (a.removeFromLeft (a.getWidth() * 57 / 100)); a.removeFromLeft (7); bars->setBounds (a);
}
}
