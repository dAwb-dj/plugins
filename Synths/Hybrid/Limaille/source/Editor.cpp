#include "Editor.h"

namespace limaille
{
//==============================================================================
OscCard::OscCard (Processor& p, int o) : Card (p)
{
    using namespace osc; const auto q = [o] (int k) { return oscParam (o, k); };
    static constexpr const char* names[] { "A", "B", "C" };
    at = { &toggle (q (on), names[o], true), &menu (q (osc::table)), &add (new WaveView (p, o)),
           &bar (q (oct), "Oct"), &bar (q (semi), "Semi"), &bar (q (fine), "Fine"), &bar (q (coarse), "Pitch"),
           &knob (q (pos), "Position"), &knob (q (level), "Level"), &knob (q (pan), "Pan"), &knob (q (phase), "Phase"), &knob (q (osc::random), "Random"),
           &bar (q (unison), "Voices"), &menu (q (osc::spread)), &menu (q (stack)),
           &knob (q (detune), "Detune"), &knob (q (blend), "Blend"), &knob (q (width), "Width"), &knob (q (posSpread), "Pos Fan"), &knob (q (warpSpread), "Warp Fan"),
           &menu (q (warp1)), &menu (q (warp2)), &menu (q (from)), &bar (q (amount1), "Amt"), &bar (q (amount2), "Amt"), &menu (q (route)) };
    static_cast<Menu*> (at[22])->setTooltip ("Source of the FM, Phase, AM and Ring warps");
    static_cast<Menu*> (at[25])->setTooltip ("Where this oscillator goes");
}
void OscCard::resized()
{
    auto a = getLocalBounds().reduced (8); auto r = a.removeFromTop (22); at[0]->setBounds (r.removeFromLeft (52)); at[1]->setBounds (r); a.removeFromTop (5);
    at[2]->setBounds (a.removeFromTop (a.getHeight() - 246)); a.removeFromTop (6);
    r = a.removeFromTop (20); spread (r.removeFromTop (20), { at[3], at[4] }); a.removeFromTop (4); spread (a.removeFromTop (20), { at[5], at[6] }); a.removeFromTop (4);
    spread (a.removeFromTop (58), { at[7], at[8], at[9], at[10], at[11] }, 2); a.removeFromTop (4);
    spread (a.removeFromTop (20), { at[12], at[13], at[14] }); a.removeFromTop (3);
    spread (a.removeFromTop (58), { at[15], at[16], at[17], at[18], at[19] }, 2); a.removeFromTop (4);
    spread (a.removeFromTop (20), { at[20], at[21], at[22] }); a.removeFromTop (4); spread (a.removeFromTop (20), { at[23], at[24], at[25] });
}

SubCard::SubCard (Processor& p) : Card (p)
{ at = { &toggle (subAt + sub::on, "Sub", true), &menu (subAt + sub::shape), &bar (subAt + sub::oct, "Octave"), &menu (subAt + sub::route), &knob (subAt + sub::level, "Level"), &knob (subAt + sub::pan, "Pan") }; }
void SubCard::resized()
{ auto a = getLocalBounds().reduced (8); at[0]->setBounds (a.removeFromTop (22)); for (int i = 1; i < 4; ++i) { a.removeFromTop (6); at[(size_t) i]->setBounds (a.removeFromTop (21)); } a.removeFromTop (12); spread (a.removeFromTop (62), { at[4], at[5] }); }

NoiseCard::NoiseCard (Processor& p) : Card (p)
{ at = { &toggle (noiseAt + noise::on, "Noise", true), &menu (noiseAt + noise::type), &menu (noiseAt + noise::route), &knob (noiseAt + noise::level, "Level"), &knob (noiseAt + noise::colour, "Color"), &knob (noiseAt + noise::width, "Width") }; }
void NoiseCard::resized()
{ auto a = getLocalBounds().reduced (8); at[0]->setBounds (a.removeFromTop (22)); for (int i = 1; i < 3; ++i) { a.removeFromTop (6); at[(size_t) i]->setBounds (a.removeFromTop (21)); } a.removeFromTop (12); spread (a.removeFromTop (62), { at[3], at[4], at[5] }, 0); }

FilterCard::FilterCard (Processor& p, int f) : Card (p)
{
    using namespace filter; const auto q = [f] (int k) { return filterParam (f, k); };
    at = { &toggle (q (on), f == 0 ? "Filter 1" : "Filter 2", true), &menu (q (type)), &add (new FilterView (p, f)), &knob (q (cut), "Cutoff"), &knob (q (res), "Reso"), &knob (q (drive), "Drive"), &knob (q (shape), "Shape"),
           &knob (q (filter::mix), "Mix"), &knob (q (key), "Key"), &knob (q (split), "L/R"), &knob (q (level), "Level") };
}
void FilterCard::resized()
{
    auto a = getLocalBounds().reduced (8); auto r = a.removeFromTop (22); at[0]->setBounds (r.removeFromLeft (110)); at[1]->setBounds (r.removeFromRight (120)); a.removeFromTop (5);
    r = a.removeFromBottom (60); spread (r, { at[3], at[4], at[5], at[6], at[7], at[8], at[9], at[10] }, 0); a.removeFromBottom (5); at[2]->setBounds (a);
}

StripCard::StripCard (Processor& p, const char* title, int on, int route, std::vector<std::pair<int, const char*>> knobs) : Card (p)
{
    if (on >= 0) power = &toggle (on, title, true); else heading = title;
    if (route >= 0) way = &menu (route);
    for (const auto& [k, name] : knobs) at.push_back (&knob (k, name));
}
void StripCard::resized()
{
    auto a = getLocalBounds().reduced (10); auto r = a.removeFromTop (22); if (power != nullptr) power->setBounds (r); a.removeFromTop (8);
    r = a.removeFromTop (22); if (way != nullptr) way->setBounds (r); a.removeFromTop (14);
    auto first = true; for (auto* c : at) { c->setBounds (a.removeFromTop (first ? 128 : 84)); a.removeFromTop (12); first = false; }
}

MatrixCard::MatrixCard (Processor& p, int from, int to) : Card (p)
{
    for (int s = from; s < to; ++s)
        rows.push_back ({ &toggle (slotParam (s, slot::on), ""), &menu (slotParam (s, slot::source), Menu::Content::sources), &bar (slotParam (s, slot::amount), ""), &menu (slotParam (s, slot::target), Menu::Content::targets),
                          &menu (slotParam (s, slot::via), Menu::Content::sources), &bar (slotParam (s, slot::curve), ""), &toggle (slotParam (s, slot::bipolar), "") });
}
void MatrixCard::resized()
{
    auto a = getLocalBounds().reduced (10, 8); a.removeFromTop (18); const auto h = a.getHeight() / juce::jmax (1, (int) rows.size());
    const int widths[] { 30, 100, 112, 166, 100, 70, 26 };
    for (auto& row : rows) { auto r = a.removeFromTop (h).withSizeKeepingCentre (a.getWidth(), 20); for (size_t i = 0; i < 7; ++i) { row[i]->setBounds (r.removeFromLeft (widths[i])); r.removeFromLeft (4); } }
}
void MatrixCard::paint (juce::Graphics& g)
{
    Card::paint (g); g.setColour (palette.soft); g.setFont (font (11.0f)); auto x = 10; const int widths[] { 30, 100, 112, 166, 100, 70, 40 }; const char* names[] { "On", "Source", "Amount", "Target", "Via", "Curve", "+/-" };
    for (int i = 0; i < 7; ++i) { g.drawText (names[i], x + 2, 6, widths[i], 18, juce::Justification::centredLeft); x += widths[i] + 4; }
}

VoiceCard::VoiceCard (Processor& p) : Card (p)
{
    heading = "Voices"; mode = std::make_unique<shared::style::Choice> (p.state, "mode", palette, "Poly, one voice with new envelopes, or one voice that slides"); addAndMakeVisible (*mode);
    at = { &knob (globalAt + global::voices, "Polyphony"), &knob (globalAt + global::glide, "Glide"), &knob (globalAt + global::velocity, "Velocity"), &toggle (globalAt + global::glideAlways, "Glide on every note") };
}
void VoiceCard::resized() { auto a = getLocalBounds().reduced (24, 10); a.removeFromTop (54); mode->setBounds (a.removeFromTop (32)); a.removeFromTop (44); spread (a.removeFromTop (150), { at[0], at[1], at[2] }); a.removeFromTop (34); at[3]->setBounds (a.removeFromTop (22)); }
PitchCard::PitchCard (Processor& p) : Card (p)
{
    heading = "Pitch and routing";
    at = { &knob (globalAt + global::tune, "Tune"), &knob (globalAt + global::drift, "Drift"), &knob (globalAt + global::bendUp, "Bend Up"), &knob (globalAt + global::bendDown, "Bend Down"), &toggle (globalAt + global::series, "Filter 1 feeds filter 2") };
}
void PitchCard::resized() { auto a = getLocalBounds().reduced (24, 10); a.removeFromTop (130); spread (a.removeFromTop (150), { at[0], at[1], at[2], at[3] }); a.removeFromTop (34); at[4]->setBounds (a.removeFromTop (22)); }

//==============================================================================
static int usesOf (Processor& p, std::initializer_list<int> sources)
{ auto n = 0; for (int s = 0; s < slotCount; ++s) for (const auto k : { slot::source, slot::via }) for (const auto wanted : sources) n += (int) p.plain (slotParam (s, k)) == wanted; return n; }

EnvelopeCard::EnvelopeCard (Processor& p) : Card (p)
{
    for (int e = 0; e < envCount; ++e)
    {
        auto& chip = add (new Chip (source::env1 + e, e == 0 ? "Env 1 Vol" : "Env " + juce::String (e + 1))); chip.onPick = [this, e] { select (e); }; tabs[(size_t) e] = &chip;
        const char* names[] { "Delay", "Attack", "Hold", "Decay", "Sustain", "Release", "A Curve", "D Curve", "R Curve" };
        for (int k = 0; k < env::count; ++k) sets[(size_t) e].push_back (&knob (envParam (e, k), names[k]));
    }
    view = &add (new EnvelopeView (p)); select (0);
}
void EnvelopeCard::select (int e) { current = e; view->select (e); for (int i = 0; i < envCount; ++i) { tabs[(size_t) i]->setSelected (i == e); for (auto* c : sets[(size_t) i]) c->setVisible (i == e); } }
void EnvelopeCard::resized()
{
    auto a = getLocalBounds().reduced (8); spread (a.removeFromTop (22), { tabs[0], tabs[1], tabs[2], tabs[3] }); a.removeFromTop (6); const auto row = a.removeFromBottom (62); a.removeFromBottom (6); view->setBounds (a);
    for (auto& set : sets) { auto r = row; const auto w = r.getWidth() / env::count; for (auto* c : set) c->setBounds (r.removeFromLeft (w)); }
}
void EnvelopeCard::tick (bool changed) { Card::tick (changed); if (changed) for (int e = 0; e < envCount; ++e) tabs[(size_t) e]->setUses (usesOf (plugin, { source::env1 + e })); }

struct Starter { const char* name; const char* shape; };
static constexpr Starter starters[] { { "Triangle", "0,0,0;0.5,1,0;1,0,0" }, { "Round", "0,0,-0.35;0.25,0.5,0.35;0.5,1,-0.35;0.75,0.5,0.35;1,0,0" }, { "Ramp Up", "0,0,0;1,1,0" }, { "Ramp Down", "0,1,0;1,0,0" }, { "Gate", "0,1,0;0.5,1,0;0.5,0,0;1,0,0" },
                                      { "Hit", "0,1,0.6;1,0,0" }, { "Swell", "0,0,-0.5;0.9,1,0;1,0,0" }, { "Steps", "0,0,0;0.25,0,0;0.25,0.33,0;0.5,0.33,0;0.5,0.67,0;0.75,0.67,0;0.75,1,0;1,1,0" } };

LfoCard::LfoCard (Processor& p) : Card (p)
{
    for (int l = 0; l < lfoCount; ++l)
    {
        using namespace lfo; const auto q = [l] (int k) { return lfoParam (l, k); };
        auto& chip = add (new Chip (source::lfo1 + l, "LFO " + juce::String (l + 1))); chip.onPick = [this, l] { select (l); }; tabs[(size_t) l] = &chip;
        sets[(size_t) l] = { &menu (q (type)), &menu (q (lfo::mode)), &menu (q (division)), &toggle (q (sync), "Sync"), &toggle (q (mono), "Mono"),
                             { &knob (q (rate), "Rate"), &knob (q (phase), "Phase"), &knob (q (lfo::delay), "Delay"), &knob (q (rise), "Fade In"), &knob (q (smooth), "Smooth") } };
    }
    view = &add (new LfoView (p));
    for (int i = 0; i < (int) std::size (starters); ++i) shapes.addItem (starters[i].name, i + 1);
    shapes.setTextWhenNothingSelected ("Shape"); shapes.setTitle ("Starting shape"); addAndMakeVisible (shapes);
    shapes.onChange = [this] { if (const auto i = shapes.getSelectedId(); i > 0) { plugin.setShape (current, Shape::parse (starters[i - 1].shape)); shapes.setSelectedId (0, juce::dontSendNotification); } };
    for (const auto n : { 4, 6, 8, 12, 16, 32 }) grid.addItem ("Grid " + juce::String (n), n);
    grid.setTitle ("Grid"); grid.setSelectedId (8, juce::dontSendNotification); grid.onChange = [this] { view->grid = grid.getSelectedId(); view->repaint(); }; addAndMakeVisible (grid);
    select (0);
}
void LfoCard::select (int l)
{
    current = l; view->select (l);
    for (int i = 0; i < lfoCount; ++i)
    {
        const auto on = i == l; auto& s = sets[(size_t) i]; tabs[(size_t) i]->setSelected (on);
        for (juce::Component* c : std::initializer_list<juce::Component*> { s.type, s.mode, s.sync, s.mono }) c->setVisible (on);
        for (auto* c : s.knobs) c->setVisible (on);
        s.division->setVisible (on);
    }
    refreshRate();
}
void LfoCard::refreshRate()
{
    // En synchro la vitesse est une division, sinon des hertz : un seul des deux se montre.
    auto& s = sets[(size_t) current]; const auto sync = plugin.plain (lfoParam (current, lfo::sync)) > 0.5f; s.division->setVisible (sync); s.knobs[0]->setVisible (! sync);
    shapes.setEnabled ((int) plugin.plain (lfoParam (current, lfo::type)) == (int) LfoType::drawn);
}
void LfoCard::resized()
{
    auto a = getLocalBounds().reduced (8); auto r = a.removeFromTop (22); const auto w = (r.getWidth() - 9 * 3) / lfoCount; for (auto* t : tabs) { t->setBounds (r.removeFromLeft (w)); r.removeFromLeft (3); }
    a.removeFromTop (6); auto side = a.removeFromRight (232); a.removeFromRight (8); view->setBounds (a);
    auto row1 = side.removeFromTop (22); side.removeFromTop (5); auto row2 = side.removeFromTop (22); side.removeFromTop (5); auto row3 = side.removeFromTop (20); side.removeFromTop (6);
    auto left = row2.removeFromLeft (114); row2.removeFromLeft (4); shapes.setBounds (left); grid.setBounds (row2);
    const auto cell = side.getWidth() / 5;
    for (auto& s : sets)
    {
        spread (row1, { s.type, s.mode }); auto t = row3; s.sync->setBounds (t.removeFromLeft (118)); s.mono->setBounds (t);
        auto k = side.removeFromTop (0).withHeight (76).withY (side.getY() + 8); for (auto* c : s.knobs) c->setBounds (k.removeFromLeft (cell));
        s.division->setBounds (s.knobs[0]->getBounds().withSizeKeepingCentre (cell, 22).translated (0, 4));
    }
}
void LfoCard::tick (bool changed) { Card::tick (changed); refreshRate(); if (changed) for (int l = 0; l < lfoCount; ++l) tabs[(size_t) l]->setUses (usesOf (plugin, { source::lfo1 + l, source::lfoY1 + l })); }

MacroCard::MacroCard (Processor& p) : Card (p)
{
    for (int m = 0; m < macroCount; ++m)
    {
        const auto i = (size_t) m; chips[i] = &add (new Chip (source::macro1 + m, "M" + juce::String (m + 1))); dials[i] = &knob (macroAt + m, "");
        auto& n = names[i]; n.setEditable (false, true); n.setJustificationType (juce::Justification::centred); n.setFont (font (11.5f)); n.setMinimumHorizontalScale (0.7f); n.setBorderSize ({}); n.setTooltip ("Double-click to rename");
        n.onTextChange = [this, m] { plugin.setMacroName (m, names[(size_t) m].getText()); }; addAndMakeVisible (n);
    }
    tick (true);
}
void MacroCard::resized()
{
    auto a = getLocalBounds().reduced (8); const auto w = a.getWidth() / 4, h = a.getHeight() / 2;
    for (int m = 0; m < macroCount; ++m)
    { auto c = juce::Rectangle<int> (a.getX() + (m % 4) * w, a.getY() + (m / 4) * h, w, h).reduced (3, 2); chips[(size_t) m]->setBounds (c.removeFromTop (18).withSizeKeepingCentre (36, 18)); names[(size_t) m].setBounds (c.removeFromTop (16)); dials[(size_t) m]->setBounds (c.withTop (c.getY() - 12)); names[(size_t) m].toFront (false); }
}
void MacroCard::tick (bool changed)
{
    Card::tick (changed);
    if (const auto d = plugin.drawings.load(); d != shown) { shown = d; for (int m = 0; m < macroCount; ++m) names[(size_t) m].setText (plugin.macroName (m), juce::dontSendNotification); }
    if (changed) for (int m = 0; m < macroCount; ++m) chips[(size_t) m]->setUses (usesOf (plugin, { source::macro1 + m }));
}

PlayCard::PlayCard (Processor& p) : Card (p)
{ const std::pair<int, const char*> all[] { { source::velocity, "Velocity" }, { source::note, "Note" }, { source::wheel, "Wheel" }, { source::bend, "Bend" }, { source::pressure, "Touch" }, { source::random, "Random" }, { source::alternate, "Alternate" } }; for (const auto& [s, n] : all) chips.push_back (&add (new Chip (s, n))); }
void PlayCard::resized() { auto a = getLocalBounds().reduced (7); const auto h = (a.getHeight() - 9) / 4, w = (a.getWidth() - 4) / 2; for (size_t i = 0; i < chips.size(); ++i) chips[i]->setBounds (a.getX() + (int) (i % 2) * (w + 4), a.getY() + (int) (i / 2) * (h + 3), i == 6 ? a.getWidth() : w, h); }
void PlayCard::tick (bool changed) { if (changed) for (auto* c : chips) c->setUses (usesOf (plugin, { c->source })); }

//==============================================================================
/** L'emblème : un aimant en U et des grains de limaille en éventail au-dessus de ses pôles. */
static juce::Path emblem()
{
    juce::Path p; p.startNewSubPath (0.2f, 0.42f); p.lineTo (0.2f, 0.66f); p.cubicTo (0.2f, 1.06f, 0.8f, 1.06f, 0.8f, 0.66f); p.lineTo (0.8f, 0.42f);
    for (int i = -2; i <= 2; ++i) { const auto a = 0.42f * (float) i; const juce::Point<float> way { std::sin (a), -std::cos (a) }, from = juce::Point<float> (0.5f, 0.82f) + way * 0.7f; p.startNewSubPath (from); p.lineTo (from + way * 0.16f); }
    return p;
}

Editor::Editor (Processor& p) : AudioProcessorEditor (p), plugin (p), presets (p.state, factoryPresets()), volume (p, globalAt + global::volume, "Volume", Control::Kind::bar), meters (p.peakLeft, p.peakRight), keys (p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&look); setWantsKeyboardFocus (false);
    addAndMakeVisible (presets); addAndMakeVisible (volume); addAndMakeVisible (meters); addAndMakeVisible (voices);
    voices.setFont (font (11.5f)); voices.setJustificationType (juce::Justification::centredRight);
    for (int i = 0; i < pageCount; ++i)
    { auto& t = tabs[(size_t) i]; t.setButtonText (pageNames[i]); t.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i + 1 < pageCount ? juce::Button::ConnectedOnRight : 0)); t.onClick = [this, i] { show (i); }; addAndMakeVisible (t); }
    common.push_back (std::make_unique<EnvelopeCard> (p)); common.push_back (std::make_unique<LfoCard> (p)); common.push_back (std::make_unique<MacroCard> (p)); common.push_back (std::make_unique<PlayCard> (p));
    for (auto& c : common) addAndMakeVisible (*c);
    using K = juce::MidiKeyboardComponent;
    for (auto [id, c] : std::initializer_list<std::pair<int, juce::Colour>> { { K::whiteNoteColourId, juce::Colour (0xffc9d1d9) }, { K::blackNoteColourId, juce::Colour (0xff1b2026) }, { K::keySeparatorLineColourId, palette.edge }, { K::mouseOverKeyOverlayColourId, palette.accent.withAlpha (0.4f) },
                                                                                 { K::keyDownOverlayColourId, palette.accent }, { K::textLabelColourId, palette.panel }, { K::shadowColourId, juce::Colours::transparentBlack }, { K::upDownButtonBackgroundColourId, palette.panel }, { K::upDownButtonArrowColourId, palette.soft } }) keys.setColour (id, c);
    keys.setAvailableRange (24, 108); keys.setScrollButtonsVisible (false); keys.setOctaveForMiddleC (3); addAndMakeVisible (keys);
    setSize (1320, 848); show (0); startTimerHz (rate);
}
Editor::~Editor() { setLookAndFeel (nullptr); }

/** Une page n'est construite qu'à sa première ouverture. */
void Editor::show (int wanted)
{
    if (wanted == page) return;
    auto& cards = pages[(size_t) wanted]; const auto put = [&] (Card* c) { cards.emplace_back (c); addChildComponent (*c); };
    if (cards.empty())
        switch (wanted)
        {
            case 0: for (int o = 0; o < oscCount; ++o) put (new OscCard (plugin, o)); put (new SubCard (plugin)); put (new NoiseCard (plugin)); for (int f = 0; f < filterCount; ++f) put (new FilterCard (plugin, f)); break;
            case 1:
                for (int o = 0; o < oscCount; ++o) { static constexpr const char* n[] { "Osc A", "Osc B", "Osc C" }; put (new StripCard (plugin, n[o], oscParam (o, osc::on), oscParam (o, osc::route), { { oscParam (o, osc::level), "Level" }, { oscParam (o, osc::pan), "Pan" }, { oscParam (o, osc::width), "Width" } })); }
                put (new StripCard (plugin, "Sub", subAt + sub::on, subAt + sub::route, { { subAt + sub::level, "Level" }, { subAt + sub::pan, "Pan" } }));
                put (new StripCard (plugin, "Noise", noiseAt + noise::on, noiseAt + noise::route, { { noiseAt + noise::level, "Level" }, { noiseAt + noise::width, "Width" }, { noiseAt + noise::colour, "Color" } }));
                for (int f = 0; f < filterCount; ++f) put (new StripCard (plugin, f == 0 ? "Filter 1" : "Filter 2", filterParam (f, filter::on), filterParam (f, filter::type), { { filterParam (f, filter::level), "Level" }, { filterParam (f, filter::mix), "Mix" }, { filterParam (f, filter::drive), "Drive" } }));
                break;
            case 2: put (new MatrixCard (plugin, 0, slotCount / 2)); put (new MatrixCard (plugin, slotCount / 2, slotCount)); break;
            default: put (new VoiceCard (plugin)); put (new PitchCard (plugin)); break;
        }
    page = wanted; for (int i = 0; i < pageCount; ++i) { for (auto& c : pages[(size_t) i]) c->setVisible (i == page); tabs[(size_t) i].setToggleState (i == page, juce::dontSendNotification); }
    matrix = -1; resized();
}

void Editor::tick()
{
    juce::int64 now = 17; for (int s = 0; s < slotCount; ++s) for (const auto k : { slot::source, slot::target, slot::via }) now = now * 1000003 + (int) plugin.plain (slotParam (s, k));
    const auto changed = now != matrix; matrix = now;
    if (page >= 0) for (auto& c : pages[(size_t) page]) c->tick (changed);
    for (auto& c : common) c->tick (changed);
    meters.tick();
    if (const auto n = plugin.display().voices.load(); n != shownVoices) { shownVoices = n; voices.setText (juce::String (n) + (n == 1 ? " voice" : " voices"), juce::dontSendNotification); }
}

void Editor::paint (juce::Graphics& g)
{
    background.paint (g, getLocalBounds(), 0, [this] (juce::Graphics& b)
    {
        shared::style::drawBackground (b, getLocalBounds().toFloat(), palette);
        shared::style::drawHeader (b, { 14, 12, (float) getWidth() - 28, shared::style::headerHeight }, palette, JucePlugin_Name, SYNTH_ROLE, emblem(), JucePlugin_VersionString);
    });
}

void Editor::resized()
{
    if (page < 0) return;
    auto a = getLocalBounds().reduced (14, 12); auto head = a.removeFromTop (shared::style::headerHeight).reduced (12, 0); a.removeFromTop (8);
    presets.setBounds (head.getX() + 300, head.getY() + 13, 330, 28); const auto x = head.getX() + 650; for (int i = 0; i < pageCount; ++i) tabs[(size_t) i].setBounds (x + i * 72, head.getY() + 13, 72, 28);
    auto side = head.removeFromRight (308).reduced (0, 6); auto line = side.removeFromBottom (18); volume.setBounds (line.removeFromRight (150)); voices.setBounds (line); voices.setJustificationType (juce::Justification::centredLeft); side.removeFromBottom (3); meters.setBounds (side);
    auto bottom = a.removeFromBottom (92); a.removeFromBottom (8); common[3]->setBounds (bottom.removeFromLeft (150)); bottom.removeFromLeft (8);
    keys.setBounds (bottom); keys.setKeyWidth ((float) bottom.getWidth() / 50.0f);
    auto middle = a.removeFromBottom (222); a.removeFromBottom (8); common[0]->setBounds (middle.removeFromLeft (400)); middle.removeFromLeft (8); common[2]->setBounds (middle.removeFromRight (300)); middle.removeFromRight (8); common[1]->setBounds (middle);

    auto& c = pages[(size_t) page]; const auto even = [&] (int count) { const auto w = (a.getWidth() - 8 * (count - 1)) / count; for (auto& card : c) { card->setBounds (a.removeFromLeft (w)); a.removeFromLeft (8); } };
    if (page == 0)
    {
        for (size_t o = 0; o < 3; ++o) { c[o]->setBounds (a.removeFromLeft (264)); a.removeFromLeft (8); }
        auto column = a.removeFromLeft (136); a.removeFromLeft (8); const auto half = (a.getHeight() - 8) / 2;
        c[3]->setBounds (column.removeFromTop (half)); column.removeFromTop (8); c[4]->setBounds (column); c[5]->setBounds (a.removeFromTop (half)); a.removeFromTop (8); c[6]->setBounds (a);
    }
    else even ((int) c.size());
}
}
