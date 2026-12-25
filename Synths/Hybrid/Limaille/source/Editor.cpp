#include "Editor.h"

namespace limaille
{
//==============================================================================
OscCard::OscCard (Processor& p, int o) : Card (p), index (o), picker (p, o)
{
    const auto& names = specs()[(size_t) srcParam (o, src::kind)].choices; for (size_t i = 0; i < names.size(); ++i) engines.addItem (names[i], (int) i + 1);
    engines.setTitle ("Engine"); engines.setTooltip ("What this oscillator reads");
    engineLink = std::make_unique<juce::ParameterAttachment> (p.parameter (srcParam (o, src::kind)), [this] (float v) { engines.setSelectedId (juce::roundToInt (v) + 1, juce::dontSendNotification); }); engineLink->sendInitialUpdate();
    engines.onChange = [this] { if (const auto id = engines.getSelectedId(); id > 0) plugin.setEngine (index, (Kind) (id - 1)); };
    sieve.setClickingTogglesState (true); sieve.setTooltip ("Draw the spectral filter"); sieve.onClick = [this] { if (sound != nullptr) sound->showSieve (sieve.getToggleState()); };
    addAndMakeVisible (engines); addAndMakeVisible (picker); addChildComponent (sieve); addChildComponent (pen); addAndMakeVisible (before); addAndMakeVisible (after); before.setTitle ("Previous wave or sound"); after.setTitle ("Next wave or sound"); before.onClick = [this] { picker.step (-1); }; after.onClick = [this] { picker.step (1); }; pen.onClick = [this] { if (auto* e = findParentComponentOfClass<Editor>()) e->editTable (index); }; build();
}

void OscCard::build()
{
    using namespace osc; const auto q = [this] (int k) { return oscParam (index, k); }; const auto s = [this] (int k) { return srcParam (index, k); };
    kind = plugin.engineOf (index); controls.clear(); views.clear(); parts.clear(); sound = nullptr; place = nullptr; loops = -1; sieve.setVisible (kind == Kind::spectral); pen.setVisible (kind == Kind::wavetable); sieve.setToggleState (false, juce::dontSendNotification);
    static constexpr const char* names[] { "Osc A", "Osc B", "Osc C" }; power = &toggle (q (on), names[index], true); choices.clear(); fans.clear(); starts.clear();
    if (kind == Kind::wavetable) { auto& wave = add (new WaveView (plugin, index)); wave.onClick = [this] { picker.clicked(); }; view = &wave; } else view = sound = &add (new SoundView (plugin, index, kind));
    tuning.clear(); for (const auto& [k, name] : std::initializer_list<std::pair<int, const char*>> { { oct, "Oct" }, { semi, "Sem" }, { fine, "Fin" }, { coarse, "Crs" } }) { auto& b = bar (q (k), name); b.bare(); tuning.push_back (&b); }
    const auto key = [&] { auto& t = toggle (s (src::track), "Key"); t.setTooltip ("On: the pitch follows the keyboard"); return static_cast<juce::Component*> (&t); }; const auto root = [&] { return static_cast<juce::Component*> (&bar (s (src::root), "")); };
    switch (kind)
    {
        case Kind::sample:
            perRow = 6; choices = { &menu (s (src::loop)), &menu (s (src::slices)), root(), key() };
            knobs = { &knob (q (pos), "Offset"), &knob (s (src::start), "Start"), &knob (s (src::end), "End"), &knob (s (src::speed), "Speed"), &knob (q (level), "Level"), &knob (q (pan), "Pan"),
                      &knob (s (src::loopStart), "Loop In"), &knob (s (src::loopEnd), "Loop Out"), &knob (s (src::fade), "Fade"), &knob (q (detune), "Detune"), &knob (q (blend), "Blend"), &knob (q (width), "Width") };
            break;
        case Kind::multisample:
            perRow = 4; choices = { key() }; knobs = { &knob (q (pos), "Offset"), &knob (s (src::speed), "Speed"), &knob (q (level), "Level"), &knob (q (pan), "Pan"), &knob (q (detune), "Detune"), &knob (q (blend), "Blend"), &knob (q (width), "Width") };
            break;
        case Kind::granular:
            perRow = 5; choices = { &menu (s (src::loop)), &menu (s (src::window)), root(), key() };
            knobs = { &knob (q (pos), "Position"), &knob (s (src::speed), "Speed"), &knob (s (src::grains), "Grains"), &knob (s (src::size), "Size"), &knob (s (src::spray), "Spray"),
                      &knob (s (src::pitchSpray), "Pitch +/-"), &knob (s (src::panSpray), "Pan +/-"), &knob (s (src::reverse), "Reverse"), &knob (q (level), "Level"), &knob (q (pan), "Pan"),
                      &knob (s (src::start), "Start"), &knob (s (src::end), "End"), &knob (q (detune), "Detune"), &knob (q (blend), "Blend"), &knob (q (width), "Width") };
            break;
        case Kind::spectral:
            perRow = 6; choices = { &menu (s (src::loop)), &sieve, root(), key() };
            knobs = { &knob (q (pos), "Position"), &knob (s (src::speed), "Speed"), &knob (s (src::timbre), "Timbre"), &knob (s (src::sieve), "Spec Filter"), &knob (s (src::sieveShift), "Shift"), &knob (q (level), "Level"),
                      &knob (q (pan), "Pan"), &knob (s (src::start), "Start"), &knob (s (src::end), "End"), &knob (q (detune), "Detune"), &knob (q (blend), "Blend"), &knob (q (width), "Width") };
            break;
        case Kind::wavetable: case Kind::count:
            knobs = { &knob (q (pos), "WT Pos"), &knob (q (detune), "Detune"), &knob (q (blend), "Blend"), &knob (q (pan), "Pan"), &knob (q (amount1), "Warp 1"), &knob (q (amount2), "Warp 2"), &knob (q (level), "Level") };
            starts = { &bar (q (phase), "Phase"), &bar (q (osc::random), "Rand") }; fans = { &bar (q (width), "Width"), &bar (q (posSpread), "Pos Fan"), &bar (q (warpSpread), "Warp Fan") };
            place = static_cast<Control*> (knobs[0]); shapes = -1;
            // Le numéro de la forme, de 1 à la dernière, comme on la compte dans le dessin.
            place->speak ([this] (double v) { return juce::String (1 + juce::roundToInt (v * juce::jmax (0, shapes - 1))); }, [this] (const juce::String& t) { return shapes > 1 ? juce::jlimit (0.0, 1.0, (t.getDoubleValue() - 1) / (shapes - 1)) : 0.0; });
            break;
    }
    voices = { &bar (q (unison), "Unison"), &menu (q (osc::spread)), &menu (q (stack)) }; way = &menu (q (route)); static_cast<Menu*> (way)->setTooltip ("Where this oscillator goes");
    static_cast<Menu*> (voices[1])->setTooltip ("How unison voices spread their detune"); static_cast<Menu*> (voices[2])->setTooltip ("Intervals between unison voices");
    warps.clear(); for (int w = 0; w < 2; ++w) warps.push_back (&add (new WarpMenu (plugin, index, w, kind == Kind::wavetable, kind == Kind::spectral)));
    amounts.clear(); if (kind != Kind::wavetable) amounts = { &bar (q (amount1), "Warp 1"), &bar (q (amount2), "Warp 2") };
    resized(); repaint();
}

void OscCard::tick (bool changed)
{
    if (plugin.engineOf (index) != kind) { build(); changed = true; }
    picker.tick();
    if (place != nullptr) if (const auto n = WaveView::shapesOf (plugin, index); n != shapes) { shapes = n; place->retext(); place->setAlpha (n == 1 ? 0.45f : 1.0f); } // une onde seule : rien à parcourir
    if (kind == Kind::sample) if (const auto now = (plugin.plain (srcParam (index, src::loop)) > 0.5f ? 1 : 0) + (plugin.plain (srcParam (index, src::slices)) > 0.5f ? 2 : 0); now != loops) { loops = now; for (size_t i = 6; i < 9; ++i) knobs[i]->setEnabled (now == 1); choices[0]->setEnabled (now < 2); }
    Card::tick (changed);
}

void OscCard::resized()
{
    if (view == nullptr) return;
    // De haut en bas : le moteur et la sortie, l'onde et son nom, la hauteur, le dessin, puis les réglages. Ce que les tutos ne citent pas est en dernier.
    auto a = getLocalBounds().reduced (8); auto r = a.removeFromTop (22); power->setBounds (r.removeFromLeft (74)); way->setBounds (r.removeFromRight (78)); r.removeFromRight (4); engines.setBounds (r); a.removeFromTop (4);
    r = a.removeFromTop (22); after.setBounds (r.removeFromRight (20)); before.setBounds (r.removeFromRight (20)); r.removeFromRight (3); if (pen.isVisible()) { pen.setBounds (r.removeFromLeft (22)); r.removeFromLeft (3); } picker.setBounds (r); a.removeFromTop (4);
    spread (a.removeFromTop (20), { tuning[0], tuning[1], tuning[2], tuning[3] }, 3); a.removeFromTop (4);
    if (kind == Kind::wavetable)
    {
        spread (a.removeFromBottom (20), { fans[0], fans[1], fans[2] }); a.removeFromBottom (4); spread (a.removeFromBottom (20), { voices[1], voices[2] }); a.removeFromBottom (5);
        auto low = a.removeFromBottom (60); a.removeFromBottom (3); auto high = a.removeFromBottom (84); a.removeFromBottom (4);
        // WT Pos, juste sous le dessin et plus grand que les autres.
        const int columns[] { 58, 62, 43, 43, 42 }; const auto tall = high.removeFromLeft (columns[0]); auto top = high.removeFromTop (20); top.removeFromLeft (4); spread (top, { starts[0], starts[1] }); high.removeFromTop (4); high = high.withLeft (tall.getX()); juce::Rectangle<int> up[5], down[5]; for (int i = 0; i < 5; ++i) { up[i] = high.removeFromLeft (columns[i]); down[i] = low.removeFromLeft (columns[i]); }
        knobs[0]->setBounds (tall); voices[0]->setBounds (up[1].withSizeKeepingCentre (60, 22)); knobs[1]->setBounds (up[2]); knobs[2]->setBounds (up[3]); knobs[3]->setBounds (up[4]);
        knobs[4]->setBounds (down[0]); auto two = down[1].getUnion (down[2]).reduced (2, 0).withSizeKeepingCentre (105, 46); warps[0]->setBounds (two.removeFromTop (21)); warps[1]->setBounds (two.removeFromBottom (21)); knobs[5]->setBounds (down[3]); knobs[6]->setBounds (down[4]);
    }
    else
    {
        spread (a.removeFromBottom (20), { amounts[0], amounts[1] }); a.removeFromBottom (4); spread (a.removeFromBottom (21), { warps[0], warps[1] }); a.removeFromBottom (4); spread (a.removeFromBottom (20), { voices[0], voices[1], voices[2] }); a.removeFromBottom (4);
        const auto rows = ((int) knobs.size() + perRow - 1) / perRow, w = (a.getWidth() + 2) / perRow; auto block = a.removeFromBottom (rows * 60 - 2); for (size_t i = 0; i < knobs.size(); ++i) knobs[i]->setBounds (block.getX() + (int) i % perRow * w, block.getY() + (int) i / perRow * 60, w - 2, 58); a.removeFromBottom (4);
        auto c = a.removeFromBottom (20); a.removeFromBottom (5); if (choices.size() == 1) choices[0]->setBounds (c); else { const int widths[] { 72, 72, 40 }; for (size_t i = 0; i < 3; ++i) { choices[i]->setBounds (c.removeFromLeft (widths[i])); c.removeFromLeft (4); } choices[3]->setBounds (c); }
    }
    view->setBounds (a);
}

bool OscCard::isInterestedInFileDrag (const juce::StringArray& files) { return files.size() == 1 && (import::isSound (files[0]) || import::isInstrument (files[0])); }
void OscCard::fileDragEnter (const juce::StringArray& files, int x, int) { instrument = import::isInstrument (files[0]); const auto now = instrument || x < getWidth() / 2 ? 0 : 1; if (now != zone) { zone = now; repaint(); } }
void OscCard::filesDropped (const juce::StringArray& files, int x, int y) { fileDragEnter (files, x, y); const auto asTable = zone == 1; zone = -1; repaint(); plugin.openFile (index, juce::File (files[0]), asTable); }
void OscCard::paintOverChildren (juce::Graphics& g)
{
    if (zone < 0) return;
    auto a = getLocalBounds().toFloat().reduced (4); g.setColour (palette.night.withAlpha (0.8f)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 8);
    const auto half = [&] (juce::Rectangle<float> r, const juce::String& text, bool lit) { r = r.reduced (4); g.setColour (lit ? palette.accent.withAlpha (0.25f) : palette.panel); g.fillRoundedRectangle (r, 8); g.setColour (lit ? spark : palette.edge); g.drawRoundedRectangle (r, 8, lit ? 2.0f : 1.0f); g.setColour (lit ? palette.text : palette.soft); g.setFont (font (14.0f, true)); g.drawText (text, r, juce::Justification::centred); };
    if (instrument) { half (a, "Multisample", true); return; }
    half (a.removeFromLeft (a.getWidth() / 2), kind == Kind::granular ? "Granular" : kind == Kind::spectral ? "Spectral" : "Sample", zone == 0); half (a, "Wavetable", zone == 1);
}

SubCard::SubCard (Processor& p) : Card (p)
{ at = { &toggle (subAt + sub::on, "Sub", true), &bar (subAt + sub::oct, "Oct"), &add (new ShapeGrid (p)), &menu (subAt + sub::route), &knob (subAt + sub::level, "Level"), &knob (subAt + sub::pan, "Pan") }; }
void SubCard::resized()
{ auto a = getLocalBounds().reduced (8); at[0]->setBounds (a.removeFromTop (22)); const int heights[] { 21, 51, 21 }; for (size_t i = 0; i < 3; ++i) { a.removeFromTop (5); at[i + 1]->setBounds (a.removeFromTop (heights[i])); } spread (a.removeFromBottom (62), { at[4], at[5] }); }

NoiseCard::NoiseCard (Processor& p) : Card (p)
{ at = { &toggle (noiseAt + noise::on, "Noise", true), &menu (noiseAt + noise::type), &menu (noiseAt + noise::route), &knob (noiseAt + noise::level, "Level"), &knob (noiseAt + noise::colour, "Color"), &knob (noiseAt + noise::width, "Width") }; }
void NoiseCard::resized()
{ auto a = getLocalBounds().reduced (8); at[0]->setBounds (a.removeFromTop (22)); for (int i = 1; i < 3; ++i) { a.removeFromTop (6); at[(size_t) i]->setBounds (a.removeFromTop (21)); } a.removeFromTop (12); spread (a.removeFromTop (62), { at[3], at[4], at[5] }, 0); }

FilterCard::FilterCard (Processor& p, int f) : Card (p)
{
    using namespace filter; const auto q = [f] (int k) { return filterParam (f, k); };
    at = { &toggle (q (on), f == 0 ? "Filter 1" : "Filter 2", true), &menu (q (type)), &add (new FilterView (p, f)), &knob (q (cut), "Cutoff"), &knob (q (res), "Res"), &knob (q (split), "Pan"), &knob (q (drive), "Drive"), &knob (q (shape), "Shape"),
           &knob (q (filter::mix), "Mix"), &knob (q (key), "Key"), &knob (q (level), "Level") };
    const std::tuple<const char*, int, const char*> from[] { { "A", oscParam (0, osc::route), "Osc A" }, { "B", oscParam (1, osc::route), "Osc B" }, { "C", oscParam (2, osc::route), "Osc C" }, { "N", noiseAt + noise::route, "Noise" }, { "S", subAt + sub::route, "Sub" } };
    for (const auto& [letter, route, name] : from) { auto& box = add (new RouteBox (p, route, f, letter)); box.setTitle (juce::String (name) + " into filter " + juce::String (f + 1)); box.setTooltip (juce::String (name) + " goes through this filter"); sends.push_back (&box); }
    auto* types = static_cast<Menu*> (at[1]); for (auto* b : { &before, &after }) addAndMakeVisible (*b); before.setTitle ("Previous filter type"); after.setTitle ("Next filter type"); before.onClick = [types] { types->step (-1); }; after.onClick = [types] { types->step (1); };
}
void FilterCard::resized()
{
    auto a = getLocalBounds().reduced (8); auto r = a.removeFromTop (22); at[0]->setBounds (r.removeFromLeft (92)); after.setBounds (r.removeFromRight (20)); before.setBounds (r.removeFromRight (20)); r.removeFromRight (3); at[1]->setBounds (r); a.removeFromTop (5);
    r = a.removeFromBottom (60); spread (r, { at[3], at[4], at[5], at[6], at[7], at[8], at[9], at[10] }, 0); a.removeFromBottom (5);
    auto side = a.removeFromLeft (22); a.removeFromLeft (5); const auto h = (side.getHeight() - 8) / 5; for (auto* c : sends) { c->setBounds (side.removeFromTop (h)); side.removeFromTop (2); } at[2]->setBounds (a);
}

BusCard::BusCard (Processor& p, int b) : Card (p)
{ heading = b == 0 ? "Bus A" : "Bus B"; at = { &knob (busAt + bus::levelA + b, "Return"), &toggle (busAt + bus::insertA + b, "Into main") }; static_cast<Toggle*> (at[1])->setTooltip ("On: the bus goes through the main effects. Off: it is added after them"); }
void BusCard::resized() { auto a = getLocalBounds().reduced (10, 8); a.removeFromTop (20); at[1]->setBounds (a.removeFromTop (22)); a.removeFromTop (juce::jlimit (4, 14, a.getHeight() - 94)); at[0]->setBounds (a.removeFromTop (juce::jmin (94, a.getHeight()))); }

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
    const auto rows = juce::jmax (4, (int) at.size()), h = (a.getHeight() - 6 * (rows - 1)) / rows; for (auto* c : at) { c->setBounds (a.removeFromTop (h)); a.removeFromTop (6); }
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
    const int widths[] { 30, 100, 106, 166, 100, 66, 32 };
    for (auto& row : rows) { auto r = a.removeFromTop (h).withSizeKeepingCentre (a.getWidth(), 20); for (size_t i = 0; i < 7; ++i) { row[i]->setBounds (r.removeFromLeft (widths[i])); r.removeFromLeft (4); } }
}
void MatrixCard::paint (juce::Graphics& g)
{
    Card::paint (g); g.setColour (palette.soft); g.setFont (font (11.0f)); auto x = 10; const int widths[] { 30, 100, 106, 166, 100, 66, 32 }; const char* names[] { "On", "Source", "Amount", "Target", "Via", "Curve", "+/-" };
    for (int i = 0; i < 7; ++i) { g.drawText (names[i], x + 2, 6, widths[i], 18, juce::Justification::centredLeft); x += widths[i] + 4; }
}

void MatrixCard::tick (bool changed)
{
    juce::uint64 mix = 0; for (int u = 0; u < fxCount; ++u) mix = mix * 31 + (juce::uint64) plugin.kind (u); const auto now = (juce::int64) mix;
    if (now != effects) { effects = now; for (auto& row : rows) static_cast<Menu*> (row[3])->fillTargets (plugin); }
    Card::tick (changed);
}

VoiceCard::VoiceCard (Processor& p) : Card (p)
{
    heading = "Voices"; mode = std::make_unique<shared::style::Choice> (p.state, "mode", palette, "Poly, one voice with new envelopes, or one voice that slides"); addAndMakeVisible (*mode);
    at = { &knob (globalAt + global::voices, "Polyphony"), &knob (globalAt + global::glide, "Glide"), &knob (globalAt + global::velocity, "Velocity"), &toggle (globalAt + global::glideAlways, "Glide on every note"), &menu (playAt + play::quality) }; static_cast<Menu*> (at[4])->setTooltip ("Oversampling of the wavetable oscillators. 2x and 4x clean up the top of FM, sync and other strong warps, and use more CPU");
}
void VoiceCard::resized() { auto a = getLocalBounds().reduced (24, 10); a.removeFromTop (54); mode->setBounds (a.removeFromTop (32)); a.removeFromTop (44); spread (a.removeFromTop (150), { at[0], at[1], at[2] }); a.removeFromTop (34); at[3]->setBounds (a.removeFromTop (22)); a.removeFromTop (16); at[4]->setBounds (a.removeFromTop (24).withTrimmedLeft (170).withWidth (120)); }
void VoiceCard::paint (juce::Graphics& g) { Card::paint (g); g.setColour (palette.text); g.setFont (font (12.0f)); g.drawText ("Oscillator oversampling", at[4]->getBounds().withX (at[3]->getX()).withWidth (165), juce::Justification::centredLeft); }
PitchCard::PitchCard (Processor& p) : Card (p)
{
    heading = "Pitch and routing";
    at = { &knob (globalAt + global::tune, "Tune"), &knob (globalAt + global::drift, "Drift"), &knob (globalAt + global::bendUp, "Bend Up"), &knob (globalAt + global::bendDown, "Bend Down"), &toggle (globalAt + global::series, "Filter 1 feeds filter 2"), &menu (playAt + play::mpe), &bar (playAt + play::noteBend, "Note bend") };
    static_cast<Menu*> (at[5])->setTooltip ("For keyboards that send each note on its own channel. The main channel carries the pedal and the wheels. Slide, Aftertouch and Pitch Bend then follow each note");
}
void PitchCard::paint (juce::Graphics& g)
{
    // Mention demandée par la licence des enregistrements.
    Card::paint (g); g.setColour (palette.text.withMultipliedAlpha (0.75f)); g.setFont (font (11.0f));
    g.drawFittedText ("Grand Piano: from Salamander Grand Piano by Alexander Holm, CC BY 3.0,\ncreativecommons.org/licenses/by/3.0. Modified: trimmed, retuned, evened, 16 bits.", getLocalBounds().reduced (24, 14).removeFromBottom (32), juce::Justification::bottomLeft, 2);
}
void PitchCard::resized() { auto a = getLocalBounds().reduced (24, 10); a.removeFromTop (130); spread (a.removeFromTop (150), { at[0], at[1], at[2], at[3] }); a.removeFromTop (34); at[4]->setBounds (a.removeFromTop (22)); a.removeFromTop (16); auto r = a.removeFromTop (24); at[5]->setBounds (r.removeFromLeft (140)); r.removeFromLeft (10); at[6]->setBounds (r.removeFromLeft (140)); }

//==============================================================================
static int usesOf (Processor& p, std::initializer_list<int> sources)
{ auto n = 0; for (int s = 0; s < slotCount; ++s) for (const auto k : { slot::source, slot::via }) for (const auto wanted : sources) n += (int) p.plain (slotParam (s, k)) == wanted; return n; }

EnvelopeCard::EnvelopeCard (Processor& p) : Card (p)
{
    for (int e = 0; e < envCount; ++e)
    {
        auto& chip = add (new Chip (source::env1 + e, "Env " + juce::String (e + 1))); chip.onPick = [this, e] { select (e); }; tabs[(size_t) e] = &chip;
        if (e == 0) chip.setTooltip ("The volume of each note. Drag onto a control to modulate it too");
        for (const auto& [k, name] : std::initializer_list<std::pair<int, const char*>> { { env::attack, "Attack" }, { env::hold, "Hold" }, { env::decay, "Decay" }, { env::sustain, "Sustain" }, { env::release, "Release" }, { env::delay, "Delay" }, { env::attackCurve, "A Curve" }, { env::decayCurve, "D Curve" }, { env::releaseCurve, "R Curve" } })
            sets[(size_t) e].push_back (&knob (envParam (e, k), name));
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
        sets[(size_t) l] = { &menu (q (type)), &menu (q (lfo::mode)), &menu (q (division)), &toggle (q (sync), "BPM"), &toggle (q (mono), "Mono"),
                             { &knob (q (rate), "Rate"), &knob (q (rise), "Rise"), &knob (q (lfo::delay), "Delay"), &knob (q (smooth), "Smooth"), &knob (q (phase), "Phase") } };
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
    auto& s = sets[(size_t) current]; const auto sync = plugin.plain (lfoParam (current, lfo::sync)) > 0.5f; if (s.division->isVisible() != sync) repaint(); s.division->setVisible (sync); s.knobs[0]->setVisible (! sync);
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
void LfoCard::paint (juce::Graphics& g)
{ Card::paint (g); const auto& s = sets[(size_t) current]; if (s.division->isVisible()) { g.setColour (palette.soft); g.setFont (font (12.0f)); g.drawText ("Rate", s.knobs[0]->getBounds().removeFromTop (13), juce::Justification::centred); } }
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

VoicingCard::VoicingCard (Processor& p) : Card (p)
{
    mode = std::make_unique<shared::style::Choice> (p.state, "mode", palette, "Poly, one voice with new envelopes, or one voice that slides"); addAndMakeVisible (*mode);
    at = { &bar (globalAt + global::voices, "Voices"), &bar (globalAt + global::glide, "Porta"), &toggle (globalAt + global::glideAlways, "Always") }; static_cast<Toggle*> (at[2])->setTooltip ("On: every note slides from the last one. Off: only notes that overlap do");
}
void VoicingCard::resized() { auto a = getLocalBounds().reduced (8, 7); mode->setBounds (a.removeFromTop (24)); a.removeFromTop (5); auto r = a.removeFromTop (21); spread (r, { at[0], at[1] }); a.removeFromTop (5); at[2]->setBounds (a.removeFromTop (18).withWidth (90)); }

PlayCard::PlayCard (Processor& p) : Card (p)
{ const std::pair<int, const char*> all[] { { source::velocity, "Velocity" }, { source::note, "Note" }, { source::wheel, "Wheel" }, { source::bend, "Bend" }, { source::pressure, "Aftertouch" }, { source::random, "Random" }, { source::alternate, "Alternate" }, { source::slide, "Slide" } }; for (const auto& [s, n] : all) chips.push_back (&add (new Chip (s, n))); }
void PlayCard::resized() { auto a = getLocalBounds().reduced (7); const auto h = (a.getHeight() - 9) / 4, w = (a.getWidth() - 4) / 2; for (size_t i = 0; i < chips.size(); ++i) chips[i]->setBounds (a.getX() + (int) (i % 2) * (w + 4), a.getY() + (int) (i / 2) * (h + 3), w, h); }
void PlayCard::tick (bool changed) { if (changed) for (auto* c : chips) c->setUses (usesOf (plugin, { c->source })); }

//==============================================================================
FxCard::FxCard (Processor& p, int u) : Card (p), unit (u)
{
    auto& root = *types.getRootMenu(); root.addItem (1, "Empty");
    const std::pair<const char*, std::vector<Fx>> families[] { { "Space", { Fx::reverb, Fx::convolver, Fx::delay } }, { "Distortion", { Fx::distortion } }, { "Modulation", { Fx::chorus, Fx::flanger, Fx::phaser, Fx::shifter, Fx::widener } },
                                                              { "Level and tone", { Fx::compressor, Fx::eq, Fx::filter, Fx::utility } }, { "Splitters", { Fx::splitTwo, Fx::splitThree, Fx::splitSides } } };
    for (const auto& [name, list] : families) { root.addSectionHeader (name); for (const auto f : list) root.addItem ((int) f + 1, kindOf (f).name); }
    types.setTitle ("Effect"); modes.setTitle ("Mode"); lanes.setTitle ("Band"); lanes.setTooltip ("Which band of the splitter this effect works on. All puts the bands back together first");
    const auto tie = [this] (std::unique_ptr<juce::ParameterAttachment>& link, juce::ComboBox& box, int k)
    { link = std::make_unique<juce::ParameterAttachment> (plugin.parameter (fxParam (unit, k)), [&box] (float v) { box.setSelectedId (juce::roundToInt (v) + 1, juce::dontSendNotification); }); link->sendInitialUpdate(); };
    tie (typeLink, types, fx::type); tie (modeLink, modes, fx::mode); tie (laneLink, lanes, fx::lane);
    types.onChange = [this] { if (const auto id = types.getSelectedId(); id > 0) plugin.setUnit (unit, (Fx) (id - 1)); };
    modes.onChange = [this] { if (const auto id = modes.getSelectedId(); id > 0) modeLink->setValueAsCompleteGesture ((float) (id - 1)); };
    lanes.onChange = [this] { if (const auto id = lanes.getSelectedId(); id > 0) laneLink->setValueAsCompleteGesture ((float) (id - 1)); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &types, &grip, &gone }) addChildComponent (c); gone.onClick = [this] { plugin.setUnit (unit, Fx::none); };
    addChildComponent (modes); addChildComponent (lanes); build();
}

void FxCard::build()
{
    kind = plugin.kind (unit); controls.clear(); views.clear(); parts.clear(); power = nullptr; view = nullptr; for (juce::Component* c : std::initializer_list<juce::Component*> { &types, &grip, &gone }) c->setVisible (kind != Fx::none); setMouseCursor (kind == Fx::none ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor); modes.clear (juce::dontSendNotification);
    if (kind != Fx::none)
    {
        const auto& k = kindOf (kind); power = &toggle (fxParam (unit, fx::on), ""); view = &add (new FxView (plugin, unit));
        for (size_t i = 0; i < k.knobs.size(); ++i) knob (fxParam (unit, fx::knob + (int) i), k.knobs[i].name.c_str());
        if (! isSplit (kind)) { knob (fxParam (unit, fx::mix), "Mix"); knob (fxParam (unit, fx::level), "Level"); }
        if (kind != Fx::filter) for (size_t i = 0; i < k.modes.size(); ++i) modes.addItem (k.modes[i], (int) i + 1);
        else for (const auto& group : filterGroups) { juce::PopupMenu m; for (const auto i : group.items) if (i < (int) k.modes.size()) m.addItem (i + 1, k.modes[(size_t) i]); if (m.getNumItems() > 0) modes.getRootMenu()->addSubMenu (group.name, m); }
        modeLink->sendInitialUpdate();
    }
    modes.setVisible (modes.getNumItems() > 0); split = Fx::count; fillLanes(); resized(); repaint();
}

void FxCard::fillLanes()
{
    const auto now = kind == Fx::none || isSplit (kind) ? Fx::none : plugin.splitBefore (unit); if (now == split) return;
    split = now; const auto& names = lanesOf (now); lanes.clear (juce::dontSendNotification); for (size_t i = 0; i < names.size(); ++i) lanes.addItem ("Band: " + juce::String (names[i]), (int) i + 1);
    lanes.setSelectedId (juce::jlimit (1, (int) names.size(), (int) plugin.plain (fxParam (unit, fx::lane)) + 1), juce::dontSendNotification); lanes.setVisible (names.size() > 1); resized();
}

void FxCard::resized()
{
    auto a = getLocalBounds().reduced (8); auto r = a.removeFromTop (22); if (power != nullptr) power->setBounds (r.removeFromLeft (30)); gone.setBounds (r.removeFromRight (22)); r.removeFromRight (2); grip.setBounds (r.removeFromRight (24)); r.removeFromRight (3); types.setBounds (r); if (kind == Fx::none) return;
    a.removeFromTop (5); auto strip = a.removeFromTop (46);
    if (modes.isVisible() || lanes.isVisible()) { auto side = strip.removeFromLeft (112); strip.removeFromLeft (6); if (modes.isVisible()) modes.setBounds (side.removeFromTop (21)); side.removeFromTop (4); lanes.setBounds (side.removeFromTop (21)); }
    if (view != nullptr) view->setBounds (strip);
    a.removeFromTop (5); const auto h = (a.getHeight() - 2) / 2, w = a.getWidth() / 5; for (size_t i = 0; i < controls.size(); ++i) controls[i]->setBounds (a.getX() + (int) (i % 5) * w, a.getY() + (int) (i / 5) * (h + 2), w, h);
}

void FxCard::tick (bool changed)
{
    if (plugin.kind (unit) != kind) { build(); changed = true; }
    fillLanes();
    if (const auto s = kindOf (kind).find ("Sync"); s >= 0) if (const auto now = plugin.plain (fxParam (unit, fx::knob + s)) > 0.5f; now != synced) { synced = now; for (auto* c : controls) c->retext(); }
    if (kind == Fx::compressor) for (size_t i = 6; i < 8; ++i) controls[i]->setEnabled (plugin.plain (fxParam (unit, fx::mode)) > 0.5f); // les gains de bande n'existent qu'en trois bandes
    if (kind == Fx::distortion) controls[4]->setEnabled (! Distortion::smooth ((int) plugin.plain (fxParam (unit, fx::mode))));
    Card::tick (changed);
}

void FxCard::paint (juce::Graphics& g)
{
    if (kind != Fx::none) { Card::paint (g); return; }
    // Une place libre n'est qu'un contour : ce qui sonne se voit d'abord.
    const auto over = isMouseOver(); const auto area = getLocalBounds().toFloat().reduced (1); g.setColour (palette.panel.withAlpha (over ? 0.8f : 0.35f)); g.fillRoundedRectangle (area, 8);
    juce::Path edge, dashed; edge.addRoundedRectangle (area, 8); const float dashes[] { 5, 4 }; juce::PathStrokeType (1).createDashedStroke (dashed, edge, dashes, 2); g.setColour (over ? palette.accent : palette.seam); g.fillPath (dashed);
    const auto centre = getLocalBounds().getCentre(); g.setColour (over ? palette.accent : palette.edge); g.fillRect (centre.x - 7, centre.y - 13, 14, 2); g.fillRect (centre.x - 1, centre.y - 19, 2, 14);
    static constexpr const char* racks[] { "Slot ", "Bus A, slot ", "Bus B, slot " }; g.setColour (over ? palette.text : palette.soft.withAlpha (0.7f)); g.setFont (font (12.0f)); g.drawText (over ? juce::String ("Add an effect") : racks[rackOf (unit)] + juce::String (unit - rackStart[rackOf (unit)] + 1), getLocalBounds().withTop (centre.y + 2).withHeight (20), juce::Justification::centred);
}
void FxCard::mouseDown (const juce::MouseEvent& e)
{
    if (kind != Fx::none) return;
    types.getRootMenu()->showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (juce::Rectangle<int> (1, 1).withPosition (e.getScreenPosition())).withParentComponent (menuHome (*this)), [card = juce::Component::SafePointer<FxCard> (this)] (int id) { if (card != nullptr && id > 1) card->plugin.setUnit (card->unit, (Fx) (id - 1)); });
}
void FxCard::paintOverChildren (juce::Graphics& g) { if (aimed) { g.setColour (spark); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1), 8, 2); } }
void FxCard::Grip::paint (juce::Graphics& g)
{ g.setColour (isMouseOver() ? palette.text : palette.soft); const auto c = getLocalBounds().toFloat().getCentre(); for (int x = -1; x <= 1; ++x) for (int y = -1; y <= 1; y += 2) g.fillEllipse (juce::Rectangle<float> (3, 3).withCentre (c.translated ((float) x * 6, (float) y * 3))); }

void FxCard::showMenu()
{
    juce::PopupMenu m, places; static constexpr const char* names[] { "Main", "Bus A", "Bus B" };
    for (int r = 0; r < 3; ++r) if (r != rackOf (unit)) { auto free = -1; for (int u = rackStart[r]; u < rackStart[r + 1] && free < 0; ++u) if (plugin.kind (u) == Fx::none) free = u; places.addItem (names[r], free >= 0, false, [this, free] { plugin.moveUnit (unit, free); }); }
    m.addItem ("Duplicate", [this] { plugin.copyUnit (unit); }); m.addSubMenu ("Move to", places); m.addItem ("Remove", [this] { plugin.setUnit (unit, Fx::none); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&grip).withParentComponent (menuHome (*this)));
}

//==============================================================================
FxShelf::FxShelf (Processor& p) : Card (p)
{
    heading = "Add an effect";
    const auto family = [this] (const char* name, int column, std::initializer_list<std::tuple<Fx, const char*, const char*>> list)
    { Family f { name, column, {}, {} }; for (const auto& [kind, title, help] : list) { auto* i = new Item (*this, kind, title, help); parts.emplace_back (i); addAndMakeVisible (i); f.items.push_back (i); } families.push_back (std::move (f)); };
    family ("Space", 0, { { Fx::reverb, "Reverb", "Halls, plates and rooms" }, { Fx::convolver, "Convolver", "Rings the sound through a church, a spring, a tank..." }, { Fx::delay, "Delay", "Echoes in time with the song: stereo, ping pong, tape, tap" } });
    family ("Distortion", 0, { { Fx::distortion, "Distortion", "15 styles, from warm tube to bitcrush, with a filter before and after" } });
    family ("Splitters", 0, { { Fx::splitTwo, "Low / High", "Splits the sound so that the next effects can work on the lows or the highs alone" }, { Fx::splitThree, "Low / Mid / High", "Splits the sound in three bands for the next effects" }, { Fx::splitSides, "Mid / Side", "Splits the centre from the sides for the next effects" } });
    family ("Modulation", 1, { { Fx::chorus, "Chorus", "Thickens with slowly moving copies" }, { Fx::flanger, "Flanger", "Jet-like sweep" }, { Fx::phaser, "Phaser", "Soft swirling notches" }, { Fx::shifter, "Freq Shift", "Moves every frequency by the same amount, for metallic and rising tones" }, { Fx::widener, "Widener", "Detuned copies on both sides: what tutorials often call hyper or dimension" } });
    family ("Level and tone", 1, { { Fx::compressor, "Compressor", "Evens out the level. Multiband with Upward gives the loud, dense EDM sound" }, { Fx::eq, "EQ", "Low, mid and high, with cuts" }, { Fx::filter, "Filter", "The 26 filters of the synth, as an effect" }, { Fx::utility, "Utility", "Pan, width, mono lows, phase" } });
}
void FxShelf::resized()
{
    int y[] { 31, 31 }; const auto w = (getWidth() - 22) / 2;
    for (auto& f : families) { const auto x = 8 + f.column * (w + 6); auto& at = y[f.column]; f.title = { x + 2, at, w, 16 }; at += 17; for (auto* i : f.items) { i->setBounds (x, at, w, 20); at += 21; } at += 5; }
}
void FxShelf::paint (juce::Graphics& g) { Card::paint (g); g.setColour (palette.soft); g.setFont (font (11.5f)); for (const auto& f : families) g.drawText (f.name, f.title, juce::Justification::centredLeft); if (full) { g.setColour (spark); g.drawText ("Rack full", getLocalBounds().removeFromTop (32).withTrimmedRight (10), juce::Justification::centredRight); } }
void FxShelf::show (int r) { rack = r; tick (true); }
void FxShelf::tick (bool)
{
    auto taken = 0; for (int u = rackStart[rack]; u < rackStart[rack + 1]; ++u) taken += plugin.kind (u) != Fx::none; if (const auto now = taken == rackStart[rack + 1] - rackStart[rack]; now != full) { full = now; repaint(); }
    for (auto& f : families) for (auto* i : f.items) { auto n = 0; for (int u = rackStart[rack]; u < rackStart[rack + 1]; ++u) n += plugin.kind (u) == i->kind; if (n != i->uses || i->isEnabled() == full) { i->uses = n; i->setEnabled (! full); i->repaint(); } }
}
FxShelf::Item::Item (FxShelf& s, Fx f, const char* name, const char* help) : juce::Button (name), shelf (s), kind (f) { setTitle ("Add " + juce::String (kindOf (f).name)); setTooltip (juce::String (help) + ". Click to add, or drag onto a slot"); }
void FxShelf::Item::clicked() { if (shelf.plugin.addUnit (shelf.rack, kind) >= 0) { shelf.tick (true); if (shelf.onAdd) shelf.onAdd(); } }
void FxShelf::Item::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto a = getLocalBounds().toFloat().reduced (0.5f); g.setColour (over ? palette.accent.withAlpha (down ? 0.4f : 0.2f) : palette.night.withAlpha (0.5f)); g.fillRoundedRectangle (a, 5); g.setColour (over ? palette.accent : palette.seam); g.drawRoundedRectangle (a, 5, 1);
    g.setColour (! isEnabled() && uses == 0 ? palette.edge : uses > 0 ? palette.accent : palette.text); g.setFont (font (12.0f, uses > 0)); g.drawFittedText (getName(), getLocalBounds().withTrimmedLeft (7).withTrimmedRight (17), juce::Justification::centredLeft, 1, 0.75f);
    const auto c = juce::Point<float> (a.getRight() - 9, a.getCentreY()); if (over || uses == 0) { g.setColour (over ? palette.text : palette.edge); g.fillRect (juce::Rectangle<float> (7, 1.4f).withCentre (c)); g.fillRect (juce::Rectangle<float> (1.4f, 7).withCentre (c)); }
    else if (uses > 1) g.drawText (juce::String (uses), juce::Rectangle<float> (14, 14).withCentre (c), juce::Justification::centred); else g.fillEllipse (juce::Rectangle<float> (4, 4).withCentre (c));
}

//==============================================================================
KeyCard::KeyCard (Processor& p) : Card (p)
{
    heading = "Play"; mode = std::make_unique<shared::style::Choice> (p.state, "play_mode", palette, "Keys: what you play. Arp: the held chord runs through a pattern. Clip: keys launch a clip"); addAndMakeVisible (*mode);
    auto &root = menu (playAt + play::root), &scale = menu (playAt + play::scale); auto& shift = bar (playAt + play::transpose, "Transpose"); root.setTooltip ("Key of the scale"); scale.setTooltip ("Every note moves to the nearest one of this scale. All Notes changes nothing"); at = { &root, &scale, &shift };
    for (int o = 0; o < oscCount; ++o) zones.push_back ({ &bar (playAt + play::lowKey + o, "From"), &bar (playAt + play::highKey + o, "To"), &bar (playAt + play::lowVelocity + o, "Vel from"), &bar (playAt + play::highVelocity + o, "Vel to") });
}
void KeyCard::resized()
{
    auto a = getLocalBounds().reduced (12, 10); a.removeFromTop (24); mode->setBounds (a.removeFromTop (30)); a.removeFromTop (34); auto r = a.removeFromTop (22); at[0]->setBounds (r.removeFromLeft (64)); r.removeFromLeft (4); at[1]->setBounds (r); a.removeFromTop (6); at[2]->setBounds (a.removeFromTop (22)); a.removeFromTop (38);
    for (auto& z : zones) { auto b = a.removeFromTop (46); a.removeFromTop (12); b.removeFromLeft (24); spread (b.removeFromTop (21), { z[0], z[1] }); b.removeFromTop (4); spread (b, { z[2], z[3] }); }
}
void KeyCard::paint (juce::Graphics& g)
{
    Card::paint (g); g.setColour (palette.soft); g.setFont (font (12.0f)); g.drawText ("Key and scale", 12, at[0]->getY() - 20, 200, 18, juce::Justification::centredLeft); g.drawText ("Keys and velocities of each oscillator", 12, zones[0][0]->getY() - 22, 240, 18, juce::Justification::centredLeft);
    g.setColour (palette.text); g.setFont (font (14.0f, true)); for (int o = 0; o < oscCount; ++o) g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + o)), 12, zones[(size_t) o][0]->getY(), 20, 46, juce::Justification::centredLeft);
}

//==============================================================================
template <typename Use> void PatternCard::onArp (Use&& use) { remember(); auto a = plugin.arp (slot()); use (a); plugin.setArp (slot(), a); }
template <typename Use> void PatternCard::onClip (Use&& use) { remember(); auto c = plugin.phrase (slot()); use (c); c.tidy(); plugin.setPhrase (slot(), c); }

static juce::String percent (double v) { return juce::String (juce::roundToInt (v * 100)) + " %"; }
static juce::String whole (double v) { return juce::String (juce::roundToInt (v)); }

PatternCard::PatternCard (Processor& p) : Card (p)
{
    for (int i = 0; i < 2; ++i)
    {
        tabs[i].setButtonText (i == 0 ? "Arp patterns" : "Clips"); tabs[i].setConnectedEdges (i == 0 ? juce::Button::ConnectedOnRight : juce::Button::ConnectedOnLeft); tabs[i].setTooltip (i == 0 ? "Edit the arpeggiator patterns" : "Edit the clips"); tabs[i].onClick = [this, i] { edit (i == 1); }; addAndMakeVisible (tabs[i]);
        rows[i] = std::make_unique<SlotRow> (p, i == 1); addChildComponent (*rows[i]);
    }
    std::vector<std::string> divs; for (const auto& d : divisions) divs.push_back (d.name); steps = &add (new ArpView (p)); notes = &add (new RollView (p)); steps->onEdit = notes->onEdit = [this] { remember(); };
    const auto a = [this] (auto* c) { arpParts.push_back (&add (c)); return c; }; const auto k = [this] (auto* c) { clipParts.push_back (&add (c)); return c; };

    shape = a (new Pick ("Shape", arpShapeNames, "Order in which the held notes play", [this] (int i) { onArp ([i] (Arp& x) { x.shape = (ArpShape) i; }); })); rate = a (new Pick ("Step", divs, "Length of one step", [this] (int i) { onArp ([i] (Arp& x) { x.rate = i; }); }));
    octaves = a (new Field ("Octaves", 1, 4, 1, 1, whole, "How many octaves the shape climbs", [this] (double v) { onArp ([v] (Arp& x) { x.octaves = (int) v; }); })); repeat = a (new Field ("Repeat", 1, 8, 1, 1, whole, "Times each note plays before the next one", [this] (double v) { onArp ([v] (Arp& x) { x.repeat = (int) v; }); }));
    length = a (new Field ("Steps", 1, stepCount, 1, 16, whole, "Steps in the pattern", [this] (double v) { onArp ([v] (Arp& x) { x.length = (int) v; }); })); offset = a (new Field ("Start", 0, stepCount - 1, 1, 0, [] (double v) { return "+" + whole (v); }, "Starts the pattern this many steps later", [this] (double v) { onArp ([v] (Arp& x) { x.offset = (int) v; }); }));
    gate = a (new Field ("Length", 0.05, 2, 0.01, 0.6, percent, "Length of every note, as a share of its step", [this] (double v) { onArp ([v] (Arp& x) { x.gate = (float) v; }); })); swing = a (new Field ("Swing", 0, 1, 0.01, 0, percent, "Delays every second step", [this] (double v) { onArp ([v] (Arp& x) { x.swing = (float) v; }); }));
    chance = a (new Field ("Chance", 0, 1, 0.01, 1, percent, "How often a step plays. The same bar always makes the same choices", [this] (double v) { onArp ([v] (Arp& x) { x.chance = (float) v; }); })); velocity = a (new Field ("Key vel", 0, 1, 0.01, 1, percent, "How much the velocity of your keys counts", [this] (double v) { onArp ([v] (Arp& x) { x.velocity = (float) v; }); }));
    sync = a (new Check ("Lock to song", "On: steps fall on the grid of the song. Off: the pattern starts with your first key", [this] (bool b) { onArp ([b] (Arp& x) { x.grid = b; }); })); latch = a (new Check ("Hold", "Keeps playing after you let go, until the next chord", [this] (bool b) { onArp ([b] (Arp& x) { x.latch = b; }); }));

    beats = k (new Field ("Length", 1, 64, 1, 4, [] (double v) { return whole (v) + (v < 1.5 ? " beat" : " beats"); }, "Length of the clip. An imported file can be longer", [this] (double v) { onClip ([v] (Phrase& x) { x.length = (float) v; }); })); beats->setSkewFactorFromMidPoint (12);
    grid_ = k (new Pick ("Grid", { "Grid 1/4", "Grid 1/8", "Grid 1/8 T", "Grid 1/16", "Grid 1/16 T", "Grid 1/32", "No grid" }, "Where notes land. Hold Cmd while dragging to leave the grid", [this] (int i) { const float all[] { 1, 0.5f, 1.0f / 3, 0.25f, 1.0f / 6, 0.125f, 0 }; notes->grid = all[i]; })); grid_->show (3);
    launch = k (new Pick ("Launch", { "Launch now", "Next beat", "Next bar" }, "When a key starts the clip while the song plays", [this] (int i) { onClip ([i] (Phrase& x) { x.launch = i; }); }));
    loop = k (new Check ("Loop", "Starts again at the end", [this] (bool b) { onClip ([b] (Phrase& x) { x.loop = b; }); })); song = k (new Check ("Follow song", "On: the clip plays with the song, no key needed, and the keyboard stays free. Off: a key launches it, C3 at its own pitch", [this] (bool b) { onClip ([b] (Phrase& x) { x.song = b; }); })); hold = k (new Check ("Hold", "Keeps playing after you let go of the key", [this] (bool b) { onClip ([b] (Phrase& x) { x.latch = b; }); }));
    rec = k (new GlyphButton (Glyph::record, "Record", "Adds what you play to the clip. With the song stopped, it starts at your first note")); rec->onClick = [this] { remember(); plugin.record (! plugin.player.recording.load()); };
    auto* open = k (new GlyphButton (Glyph::open, "MIDI", "Opens a MIDI file in this clip. You can also drop one here")); open->onClick = [this] { chooser = std::make_unique<juce::FileChooser> ("Open a MIDI file", juce::File(), "*.mid;*.midi"); chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) openMidi (c.getResult()); }); };
    lane = k (new Pick ("Lane", { "Velocity" }, "What the lower lane shows: velocities, or the movement of a macro", [this] (int i) { notes->lane = i; }));
    back = &add (new GlyphButton (Glyph::undo, "", "Undo the last change")); back->onClick = [this] { plugin.undo(); };
    edit (p.playMode() == PlayMode::clip);
}

void PatternCard::edit (bool c)
{
    clips = c; for (int i = 0; i < 2; ++i) { tabs[i].setToggleState ((i == 1) == c, juce::dontSendNotification); rows[i]->setVisible ((i == 1) == c); }
    for (auto* x : arpParts) x->setVisible (! c); for (auto* x : clipParts) x->setVisible (c); steps->setVisible (! c); notes->setVisible (c); if (! c) plugin.record (false); key = -1; refill();
}
void PatternCard::remember()
{
    if (message.isNotEmpty()) { message.clear(); repaint(); }
}
void PatternCard::openMidi (const juce::File& f)
{ edit (true); auto c = plugin.phrase (slot()); const auto problem = import::midi (f, c); if (problem.isEmpty() || problem.startsWith ("Only")) { remember(); plugin.setPhrase (slot(), c); notes->centre(); } message = problem; repaint(); }

void PatternCard::refill()
{
    if (slot() != lastSlot) { lastSlot = slot(); message.clear(); repaint(); }
    lane->show (notes->lane); steps->select (plugin.slotNow (false)); notes->select (plugin.slotNow (true));
    if (! clips) { const auto a = plugin.arp (slot()); shape->show ((int) a.shape); rate->show (a.rate); octaves->show (a.octaves); repeat->show (a.repeat); length->show (a.length); offset->show (a.offset); gate->show (a.gate); swing->show (a.swing); chance->show (a.chance); velocity->show (a.velocity); sync->show (a.grid); latch->show (a.latch); return; }
    const auto c = plugin.phrase (slot()); beats->show (c.length); launch->show (c.launch); loop->show (c.loop); song->show (c.song); hold->show (c.latch); launch->setEnabled (! c.song); hold->setEnabled (! c.song);
    const auto now = lane->getSelectedId(); lane->clear (juce::dontSendNotification); lane->addItem ("Velocity", 1); for (int m = 0; m < macroCount; ++m) lane->addItem (plugin.macroName (m) + (c.lanes[(size_t) m].empty() ? "" : " *"), m + 2); lane->setSelectedId (juce::jmax (1, now), juce::dontSendNotification);
}
void PatternCard::tick (bool changed)
{
    for (auto& r : rows) if (r->isVisible()) r->tick(); const auto on = plugin.player.recording.load(); if (on != rec->getToggleState()) rec->setToggleState (on, juce::dontSendNotification); back->setEnabled (plugin.history.canUndo());
    if (const auto k = shared::style::keyOf (plugin.drawings.load(), slot(), clips); k != key) { key = k; refill(); }
    if (const auto m = (int) plugin.playMode(); m != lastMode) { lastMode = m; if (m > 0 && (m == 2) != clips) edit (m == 2); } // l'éditeur montre ce qui joue
    Card::tick (changed);
}
void PatternCard::paint (juce::Graphics& g)
{
    Card::paint (g); g.setFont (font (11.5f)); g.setColour (message.isNotEmpty() && clips ? spark : palette.soft);
    g.drawText (clips ? (message.isNotEmpty() ? message : juce::String ("Click adds a note, dragging its end stretches it, right-click deletes, Shift-drag selects several")) : juce::String ("Drag across a lane to draw. Key plays one held note instead of the shape: right-click to choose it"), getLocalBounds().reduced (12, 6).removeFromBottom (16), juce::Justification::centredLeft);
}
void PatternCard::resized()
{
    auto a = getLocalBounds().reduced (10, 8); a.removeFromBottom (18); auto r = a.removeFromTop (24); tabs[0].setBounds (r.removeFromLeft (100)); tabs[1].setBounds (r.removeFromLeft (70)); r.removeFromLeft (12); back->setBounds (r.removeFromRight (28)); r.removeFromRight (10); for (auto& x : rows) x->setBounds (r);
    a.removeFromTop (7); auto one = a.removeFromTop (22); const auto put = [] (juce::Rectangle<int>& row, juce::Component* c, int w) { c->setBounds (row.removeFromLeft (w)); row.removeFromLeft (5); };
    auto two = a.removeFromTop (27).withTrimmedTop (5); const auto w = (one.getWidth() - 25) / 6;
    { auto x = one, y = two; for (auto* c : std::initializer_list<juce::Component*> { shape, rate, octaves, repeat, length, offset }) put (x, c, w); for (auto* c : std::initializer_list<juce::Component*> { gate, swing, chance, velocity, sync, latch }) put (y, c, w); }
    { auto x = one, y = two; const auto v = (one.getWidth() - 20) / 5; for (auto* c : std::initializer_list<juce::Component*> { beats, grid_, lane, launch, rec }) put (x, c, v); for (auto* c : std::initializer_list<juce::Component*> { loop, song, hold }) put (y, c, v); y.removeFromLeft (v + 5); put (y, clipParts[7], v); }
    a.removeFromTop (7); steps->setBounds (a); notes->setBounds (a);
}

//==============================================================================
Browser::Browser (Processor& p) : plugin (p), bank (p.state, factoryPresets(), { deviceSettings[0], deviceSettings[1], deviceSettings[2] })
{
    previous.setTitle ("Previous preset"); next.setTitle ("Next preset"); name.setTitle ("Presets"); save.setTooltip ("Keep this sound as a preset of your own");
    previous.onClick = [this] { step (-1); }; next.onClick = [this] { step (1); }; name.onClick = [this] { if (onBrowse) onBrowse(); }; name.setTooltip ("Browse, search and rate the presets"); back.onClick = [this] { plugin.undo(); }; again.onClick = [this] { plugin.undo (true); }; save.onClick = [this] { if (onSave) onSave(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &previous, &name, &next, &save, &back, &again }) addAndMakeVisible (c);
    for (auto* q : p.getParameters()) q->addListener (this);
    catalog.scan(); refresh();
}
Browser::~Browser() { for (auto* q : plugin.getParameters()) q->removeListener (this); }
void Browser::resized() { auto a = getLocalBounds(); save.setBounds (a.removeFromRight (52)); a.removeFromRight (4); again.setBounds (a.removeFromRight (26)); a.removeFromRight (2); back.setBounds (a.removeFromRight (26)); a.removeFromRight (6); previous.setBounds (a.removeFromLeft (a.getHeight())); next.setBounds (a.removeFromRight (a.getHeight())); name.setBounds (a.reduced (4, 0)); }

/** Quatre fois par seconde au plus, et seulement si quelque chose a bougé. */
void Browser::tick() { if (--wait > 0) return; wait = 6; const auto d = plugin.drawings.load(); if (moved.exchange (false) || d != drawings) { drawings = d; refresh(); }
    const auto label = [] (GlyphButton& b, bool on, const juce::String& what, const juce::String& step) { b.setEnabled (on); const auto t = on && step.isNotEmpty() ? what + ": " + step : what; if (b.getTooltip() != t) b.setTooltip (t); };
    label (back, plugin.history.canUndo(), "Undo", plugin.history.undoName()); label (again, plugin.history.canRedo(), "Redo", plugin.history.redoName());
}
void Browser::refresh()
{
    const juce::File own (plugin.state.state.getProperty ("userPreset").toString()); juce::String text; auto same = false;
    if (own.existsAsFile()) { text = own.getFileNameWithoutExtension(); same = catalog.library.matches (plugin, own); }
    else if (const auto i = bank.current(); i >= 0) { text = shared::PresetBank::nameOf (bank.list()[(size_t) i]); same = bank.matches (i); }
    else text = plugin.state.state.getProperty ("preset").toString();
    name.setButtonText (text.isEmpty() ? juce::String ("Presets") : same ? text : text + juce::String::fromUTF8 (" \xe2\x80\xa2"));
}
juce::String Browser::current() const
{
    const juce::File own (plugin.state.state.getProperty ("userPreset").toString()); if (own.existsAsFile()) return Catalog::idOf (own);
    const auto i = bank.current(); return i >= 0 ? "factory:" + shared::PresetBank::nameOf (bank.list()[(size_t) i]) : juce::String();
}
void Browser::choose (int i) { plugin.record (false); plugin.history.whole ("Preset", [&] { plugin.state.state.removeProperty ("userPreset", nullptr); bank.apply (i); }); refresh(); }
void Browser::load (const juce::File& f) { plugin.record (false); if (! Library::load (plugin, f)) { catalog.scan(); name.setButtonText ("Could not read " + f.getFileName()); return; } refresh(); }
void Browser::load (const Catalog::Entry& e) { if (e.factory >= 0) choose (e.factory); else load (e.file); }
/** Les flèches suivent le navigateur : ses filtres et son ordre. */
void Browser::step (int way)
{
    catalog.scan(); auto list = catalog.visible(); if (list.empty()) { catalog.filter = {}; list = catalog.visible(); } const auto now = current(); const auto count = (int) list.size(); auto at = -1; for (int i = 0; i < count; ++i) if (catalog.all[(size_t) list[(size_t) i]].id == now) at = i;
    const auto e = catalog.all[(size_t) list[(size_t) (at < 0 ? (way > 0 ? 0 : count - 1) : (at + way + count) % count)]]; load (e);
}
void Browser::openFile()
{ chooser = std::make_unique<juce::FileChooser> ("Open a preset", Library::folder(), "*" + Library::extension()); chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) load (c.getResult()); }); }
void Browser::trash (const juce::File& f)
{ f.moveToTrash(); if (plugin.state.state.getProperty ("userPreset").toString() == f.getFullPathName()) plugin.history.quiet ([&] { plugin.state.state.removeProperty ("userPreset", nullptr); }); catalog.scan(); refresh(); }

SavePanel::SavePanel (Processor& p, Browser& b) : plugin (p), browser (b)
{
    name.setTitle ("Name"); name.setFont (font (15.0f)); name.setIndents (8, 6); name.onReturnKey = [this] { write(); }; name.onEscapeKey = [this] { setVisible (false); }; name.onTextChange = [this] { warn(); }; name.setInputRestrictions (60);
    category.setTitle ("Category"); category.setEditableText (true); category.onChange = [this] { warn(); }; message.setFont (font (12.0f)); message.setColour (juce::Label::textColourId, spark);
    cancel.onClick = [this] { setVisible (false); }; save.onClick = [this] { write(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &name, &category, &cancel, &save, &message }) addAndMakeVisible (c);
}
void SavePanel::open()
{
    const juce::File own (plugin.state.state.getProperty ("userPreset").toString()); const auto current = plugin.state.state.getProperty ("preset").toString(); category.clear (juce::dontSendNotification);
    juce::StringArray all { "User", "Bass", "Lead", "Pluck", "Keys", "Pad", "Rhythm", "Arp", "Sequence", "FX" }; for (const auto& i : browser.catalog.library.items) all.addIfNotAlreadyThere (i.category); category.addItemList (all, 1);
    category.setText (own.existsAsFile() ? own.getParentDirectory().getFileName() : juce::String ("User"), juce::dontSendNotification); name.setText (own.existsAsFile() || current.isEmpty() ? current : current + " 2", false); warn();
    setVisible (true); toFront (false); name.grabKeyboardFocus(); name.selectAll();
}
void SavePanel::warn() { const auto empty = name.getText().trim().isEmpty(); save.setEnabled (! empty); message.setText (! empty && Library::fileFor (category.getText(), name.getText()).existsAsFile() ? "A preset has this name: saving replaces it" : "", juce::dontSendNotification); }
void SavePanel::write()
{
    if (name.getText().trim().isEmpty()) return;
    if (! Library::save (plugin, Library::fileFor (category.getText(), name.getText()))) { message.setText ("Could not write the file", juce::dontSendNotification); return; }
    browser.catalog.scan(); browser.refresh(); setVisible (false);
}
void SavePanel::paint (juce::Graphics& g)
{
    g.fillAll (palette.night.withAlpha (0.6f)); const auto b = box(); shared::style::drawCard (g, b.toFloat(), palette);
    g.setColour (palette.text); g.setFont (font (15.0f, true)); g.drawText ("Save preset", b.reduced (18, 14).removeFromTop (20), juce::Justification::centredLeft);
    g.setColour (palette.soft); g.setFont (font (12.0f)); g.drawText ("Name", b.getX() + 18, name.getY(), 70, name.getHeight(), juce::Justification::centredLeft); g.drawText ("Category", b.getX() + 18, category.getY(), 70, category.getHeight(), juce::Justification::centredLeft);
}
void SavePanel::resized()
{
    auto a = box().reduced (18, 14); a.removeFromTop (30); name.setBounds (a.removeFromTop (30).withTrimmedLeft (72)); a.removeFromTop (8); category.setBounds (a.removeFromTop (28).withTrimmedLeft (72)); a.removeFromTop (6); message.setBounds (a.removeFromTop (22));
    auto r = a.removeFromBottom (30); save.setBounds (r.removeFromRight (100)); r.removeFromRight (8); cancel.setBounds (r.removeFromRight (100));
}

//==============================================================================
/** L'emblème : un aimant en U et des grains de limaille en éventail au-dessus de ses pôles. */
static juce::Path emblem()
{
    juce::Path p; p.startNewSubPath (0.2f, 0.42f); p.lineTo (0.2f, 0.66f); p.cubicTo (0.2f, 1.06f, 0.8f, 1.06f, 0.8f, 0.66f); p.lineTo (0.8f, 0.42f);
    for (int i = -2; i <= 2; ++i) { const auto a = 0.42f * (float) i; const juce::Point<float> way { std::sin (a), -std::cos (a) }, from = juce::Point<float> (0.5f, 0.82f) + way * 0.7f; p.startNewSubPath (from); p.lineTo (from + way * 0.16f); }
    return p;
}

Editor::Editor (Processor& p) : AudioProcessorEditor (p), plugin (p), presets (p), volume (p, globalAt + global::volume, "Volume", Control::Kind::bar), meters (p.peakLeft, p.peakRight), keys (p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard), saving (p, presets), browsing (presets.catalog)
{
    auto& stage = zoom.stage; setLookAndFeel (&look); setWantsKeyboardFocus (false);
    stage.addAndMakeVisible (presets); stage.addAndMakeVisible (volume); stage.addAndMakeVisible (meters); stage.addAndMakeVisible (voices);
    voices.setFont (font (11.5f)); voices.setJustificationType (juce::Justification::centredRight);
    for (int i = 0; i < tabCount; ++i)
    { auto& t = tabs[(size_t) i]; t.setButtonText (pageNames[i]); t.getProperties().set ("tab", true); t.setConnectedEdges ((i != tabOrder[0] ? juce::Button::ConnectedOnLeft : 0) | (i != tabOrder[tabCount - 1] ? juce::Button::ConnectedOnRight : 0)); t.onClick = [this, i] { show (i); }; stage.addAndMakeVisible (t); }
    common.push_back (std::make_unique<EnvelopeCard> (p)); common.push_back (std::make_unique<LfoCard> (p)); common.push_back (std::make_unique<MacroCard> (p)); common.push_back (std::make_unique<PlayCard> (p)); common.push_back (std::make_unique<VoicingCard> (p));
    for (auto& c : common) stage.addAndMakeVisible (*c);
    using K = juce::MidiKeyboardComponent;
    for (auto [id, c] : std::initializer_list<std::pair<int, juce::Colour>> { { K::whiteNoteColourId, juce::Colour (0xffc9d1d9) }, { K::blackNoteColourId, juce::Colour (0xff1b2026) }, { K::keySeparatorLineColourId, palette.edge }, { K::mouseOverKeyOverlayColourId, palette.accent.withAlpha (0.4f) },
                                                                                 { K::keyDownOverlayColourId, palette.accent }, { K::textLabelColourId, palette.panel }, { K::shadowColourId, juce::Colours::transparentBlack }, { K::upDownButtonBackgroundColourId, palette.panel }, { K::upDownButtonArrowColourId, palette.soft } }) keys.setColour (id, c);
    keys.setAvailableRange (24, 108); keys.setScrollButtonsVisible (false); keys.setOctaveForMiddleC (3); stage.addAndMakeVisible (keys);
    // Par défaut ce clavier joue aussi les lettres de l'ordinateur : avec la saisie musicale de l'hôte, chaque touche sonnait deux fois, la seconde une octave plus haut.
    keys.clearKeyMappings(); keys.setWantsKeyboardFocus (false); keys.setMouseClickGrabsKeyboardFocus (false);
    presets.onSave = [this] { browsing.close(); saving.open(); }; stage.addChildComponent (browsing); stage.addChildComponent (saving); presets.onBrowse = [this] { if (browsing.isVisible()) browsing.close(); else openBrowser(); };
    browsing.onLoad = [this] (const Catalog::Entry& e) { presets.load (e); }; browsing.onSave = [this] { saving.open(); }; browsing.onOpenFile = [this] { presets.openFile(); }; browsing.onTrash = [this] (const juce::File& f) { presets.trash (f); browsing.follow (presets.current()); browsing.refresh(); };
    for (int i = 0; i < 3; ++i) { auto& t = racks[i]; t.setButtonText (i == 0 ? "Main" : i == 1 ? "Bus A" : "Bus B"); t.setTooltip (i == 0 ? "The effects every sound goes through" : "The effects of this bus. The Mix page sets what is sent there"); t.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0)); t.onClick = [this, i] { showRack (i); }; stage.addChildComponent (t); }
    stage.addAndMakeVisible (zoom.button); stage.draw = [this] (juce::Graphics& g) { draw (g); }; show (0); zoom.open(); startTimerHz (rate);
}
Editor::~Editor() { setLookAndFeel (nullptr); }

/** Une page n'est construite qu'à sa première ouverture. */
void Editor::show (int wanted)
{
    if (wanted == page) return;
    auto& cards = pages[(size_t) wanted]; const auto put = [&] (Card* c) { cards.emplace_back (c); zoom.stage.addChildComponent (*c); };
    if (cards.empty())
        switch (wanted)
        {
            case 0: for (int o = 0; o < oscCount; ++o) put (new OscCard (plugin, o)); put (new SubCard (plugin)); put (new NoiseCard (plugin)); for (int f = 0; f < filterCount; ++f) put (new FilterCard (plugin, f)); break;
            case 1:
                for (int o = 0; o < oscCount; ++o) { static constexpr const char* n[] { "Osc A", "Osc B", "Osc C" }; put (new StripCard (plugin, n[o], oscParam (o, osc::on), oscParam (o, osc::route), { { oscParam (o, osc::level), "Level" }, { oscParam (o, osc::pan), "Pan" }, { oscParam (o, osc::width), "Width" } })); }
                put (new StripCard (plugin, "Sub", subAt + sub::on, subAt + sub::route, { { subAt + sub::level, "Level" }, { subAt + sub::pan, "Pan" } }));
                put (new StripCard (plugin, "Noise", noiseAt + noise::on, noiseAt + noise::route, { { noiseAt + noise::level, "Level" }, { noiseAt + noise::width, "Width" }, { noiseAt + noise::colour, "Color" } }));
                for (int f = 0; f < filterCount; ++f) put (new StripCard (plugin, f == 0 ? "Filter 1" : "Filter 2", filterParam (f, filter::on), filterParam (f, filter::type), { { filterParam (f, filter::level), "Level" }, { sendParam (f, send::main), "To Main" }, { sendParam (f, send::busA), "To Bus A" }, { sendParam (f, send::busB), "To Bus B" } }));
                put (new StripCard (plugin, "Direct", -1, -1, { { sendParam (2, send::main), "To Main" }, { sendParam (2, send::busA), "To Bus A" }, { sendParam (2, send::busB), "To Bus B" } }));
                for (int b = 0; b < busCount; ++b) put (new BusCard (plugin, b));
                break;
            case 2: for (int u = 0; u < fxCount; ++u) put (new FxCard (plugin, u)); for (int b = 0; b < busCount; ++b) put (new BusCard (plugin, b)); put (new FxShelf (plugin)); static_cast<FxShelf&> (*cards.back()).onAdd = [this] { tick(); }; break;
            case 3: put (new MatrixCard (plugin, 0, slotCount / 2)); put (new MatrixCard (plugin, slotCount / 2, slotCount)); break;
            case 4: put (new KeyCard (plugin)); put (new PatternCard (plugin)); break;
            case tablePage: put (new TableCard (plugin)); static_cast<TableCard&> (*cards[0]).onClose = [this] { show (0); }; break;
            default: put (new VoiceCard (plugin)); put (new PitchCard (plugin)); break;
        }
    page = wanted; for (int i = 0; i < pageCount; ++i) { for (auto& c : pages[(size_t) i]) c->setVisible (i == page); if (i < tabCount) tabs[(size_t) i].setToggleState (i == page || (i == 0 && page == tablePage), juce::dontSendNotification); }
    for (auto& r : racks) r.setVisible (page == 2);
    if (page == 2) showRack (rack); else { matrix = -1; arrange(); }
}

bool Editor::keyPressed (const juce::KeyPress& k)
{
    const auto cmd = juce::ModifierKeys::commandModifier; if (k == juce::KeyPress ('z', cmd, 0)) { plugin.undo(); return true; } if (k == juce::KeyPress ('z', cmd | juce::ModifierKeys::shiftModifier, 0)) { plugin.undo (true); return true; } return false;
}

void Editor::editTable (int o) { show (tablePage); tables()->open (o); arrange(); }

/** Page FX : le rack principal, ou les deux bus l'un au-dessus de l'autre. La liste d'effets remplit le rack choisi. */
void Editor::showRack (int r)
{
    rack = r; auto& c = pages[2]; for (int u = 0; u < fxCount; ++u) c[(size_t) u]->setVisible ((u >= rackStart[1]) == (r > 0)); static_cast<FxShelf&> (*c.back()).show (r);
    for (int i = 0; i < 3; ++i) racks[i].setToggleState (i == r, juce::dontSendNotification); matrix = -1; arrange();
}

void Editor::tick()
{
    juce::uint64 mix = 17; for (int s = 0; s < slotCount; ++s) for (const auto k : { slot::source, slot::target, slot::via }) mix = mix * 1000003 + (juce::uint64) (juce::int64) plugin.plain (slotParam (s, k)); const auto now = (juce::int64) mix;
    const auto changed = now != matrix; matrix = now;
    if (page >= 0) for (auto& c : pages[(size_t) page]) if (c->isVisible()) c->tick (changed);
    for (auto& c : common) c->tick (changed);
    meters.tick(); presets.tick(); if (browsing.isVisible() && (++followed % 6) == 0) browsing.follow (presets.current());
    if (const auto n = plugin.display().voices.load(); n != shownVoices) { shownVoices = n; voices.setText (juce::String (n) + (n == 1 ? " voice" : " voices"), juce::dontSendNotification); }
}

void Editor::paint (juce::Graphics& g) { g.fillAll (palette.night); }
void Editor::draw (juce::Graphics& g)
{
    background.paint (g, zoom.stage.getLocalBounds(), 0, [this] (juce::Graphics& b)
    {
        shared::style::drawBackground (b, zoom.stage.getLocalBounds().toFloat(), palette);
        shared::style::drawHeader (b, { 14, 12, (float) wide - 28, shared::style::headerHeight }, palette, JucePlugin_Name, SYNTH_ROLE, emblem(), JucePlugin_VersionString);
    });
}

void Editor::resized() { zoom.resized(); }

void Editor::arrange()
{
    if (page < 0) return;
    auto a = juce::Rectangle<int> (wide, tall).reduced (14, 12); auto head = a.removeFromTop (shared::style::headerHeight).reduced (12, 0); a.removeFromTop (8);
    auto side = head.removeFromRight (250).reduced (0, 6); auto bar = head.withTrimmedLeft (236).withTrimmedRight (10).withSizeKeepingCentre (head.getWidth() - 246, 28);
    for (const auto i : tabOrder) tabs[(size_t) i].setBounds (bar.removeFromLeft (62)); bar.removeFromLeft (10); zoom.button.setBounds (bar.removeFromRight (58)); bar.removeFromRight (6); presets.setBounds (bar); saving.setBounds (zoom.stage.getLocalBounds()); browsing.setBounds (a.withTrimmedBottom (100));
    auto line = side.removeFromBottom (18); volume.setBounds (line.removeFromRight (150)); voices.setBounds (line); voices.setJustificationType (juce::Justification::centredLeft); side.removeFromBottom (3); meters.setBounds (side);
    auto bottom = a.removeFromBottom (92); a.removeFromBottom (8); common[3]->setBounds (bottom.removeFromLeft (150)); bottom.removeFromLeft (8); common[4]->setBounds (bottom.removeFromRight (210)); bottom.removeFromRight (8);
    keys.setBounds (bottom); keys.setKeyWidth ((float) bottom.getWidth() / 50.0f);
    auto middle = a.removeFromBottom (222); a.removeFromBottom (8); common[0]->setBounds (middle.removeFromLeft (400)); middle.removeFromLeft (8); common[2]->setBounds (middle.removeFromRight (300)); middle.removeFromRight (8); common[1]->setBounds (middle);

    auto& c = pages[(size_t) page]; const auto even = [&] (int count) { const auto w = (a.getWidth() - 8 * (count - 1)) / count; for (auto& card : c) { card->setBounds (a.removeFromLeft (w)); a.removeFromLeft (8); } };
    if (page == 0)
    {
        // De gauche à droite : sub et bruit, oscillateurs A, B et C, filtres.
        auto column = a.removeFromLeft (136); a.removeFromLeft (8); const auto half = (a.getHeight() - 8) / 2;
        c[3]->setBounds (column.removeFromTop (half)); column.removeFromTop (8); c[4]->setBounds (column);
        for (size_t o = 0; o < 3; ++o) { c[o]->setBounds (a.removeFromLeft (264)); a.removeFromLeft (8); }
        c[5]->setBounds (a.removeFromTop (half)); a.removeFromTop (8); c[6]->setBounds (a);
    }
    else if (page == 2)
    {
        // À gauche le choix du rack, tous les effets et les retours de bus ; à droite deux rangées de quatre places, dans l'ordre du signal.
        auto rail = a.removeFromLeft (216); a.removeFromLeft (8); const auto w = (a.getWidth() - 24) / 4, h = (a.getHeight() - 8) / 2;
        auto top = rail.removeFromTop (28); for (auto& r : racks) r.setBounds (top.removeFromLeft (72)); rail.removeFromTop (6); auto low = rail.removeFromBottom (126); rail.removeFromBottom (8); c[fxCount]->setBounds (low.removeFromLeft (104)); low.removeFromLeft (8); c[fxCount + 1]->setBounds (low); c[fxCount + 2]->setBounds (rail);
        for (int u = 0; u < fxCount; ++u) { const auto i = u % 8; c[(size_t) u]->setBounds (a.getX() + (i % 4) * (w + 8), a.getY() + (i / 4) * (h + 8), w, h); }
    }
    else if (page == 4) { c[0]->setBounds (a.removeFromLeft (264)); a.removeFromLeft (8); c[1]->setBounds (a); }
    else even ((int) c.size());
}
}
