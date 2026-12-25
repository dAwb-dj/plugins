#include "Editor.h"

namespace luette
{
void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const auto area = b.getLocalBounds().toFloat();
    auto text = area;
    if (b.isEnabled())
    {
        const auto track = area.withSizeKeepingCentre (28, 16).withRightX (area.getRight() - 1);
        g.setColour (b.getToggleState() ? colour::rose : over ? colour::mauve : colour::seam);
        g.fillRoundedRectangle (track, 8);
        g.setColour (colour::paper);
        g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre ({ b.getToggleState() ? track.getRight() - 8 : track.getX() + 8, track.getCentreY() }));
        text = text.withRight (track.getX() - 6);
    }
    g.setColour (b.getToggleState() || ! b.isEnabled() ? colour::paper : colour::mauve);
    g.setFont (font (b.getProperties().contains ("small") ? 13.0f : 15.0f, ! b.getProperties().contains ("small")));
    g.drawText (b.getButtonText(), text, juce::Justification::centredLeft);
}

//==============================================================================
Knob::Knob (Processor& p, const char* name, const char* title, const char* help) : attachment (p.state, name, slider)
{
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    setBufferedToImage (true); // un bouton ne se redessine que quand il bouge, pas quand un écran voisin s'anime
    slider.setTooltip (fr (help));
    slider.setTitle (fr (title));
    auto* parameter = p.state.getParameter (name);
    slider.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
    label.setText (fr (title), juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (font (12.0f));
    label.setMinimumHorizontalScale (0.8f);
    label.setBorderSize ({});
    addAndMakeVisible (slider);
    addAndMakeVisible (label);
}

void Knob::resized()
{
    auto area = getLocalBounds();
    label.setBounds (area.removeFromTop (16));
    slider.setBounds (area);
}

void Gear::paintButton (juce::Graphics& g, bool over, bool)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    g.setColour (getToggleState() ? colour::rose : over ? colour::paper : colour::mauve);
    g.drawEllipse (c.x - 4.5f, c.y - 4.5f, 9.0f, 9.0f, 2.4f);
    for (int i = 0; i < 8; ++i)
    {
        const auto a = juce::MathConstants<float>::twoPi * (float) i / 8.0f, dx = std::sin (a), dy = -std::cos (a);
        g.drawLine (c.x + 5.5f * dx, c.y + 5.5f * dy, c.x + 8.5f * dx, c.y + 8.5f * dy, 2.6f);
    }
}

Panel::Panel (Processor& p, std::initializer_list<std::array<const char*, 3>> list)
{
    for (const auto& k : list) addAndMakeVisible (*knobs.emplace_back (std::make_unique<Knob> (p, k[0], k[1], k[2])));
    setVisible (false);
}

void Panel::paint (juce::Graphics& g) { shared::style::drawScreen (g, getLocalBounds().toFloat(), theme); }

void Panel::resized()
{
    auto area = getLocalBounds().reduced (8, 4);
    if (! extras.empty())
    {
        auto column = area.removeFromRight (130).withSizeKeepingCentre (130, 30 * (int) extras.size() + 8 * ((int) extras.size() - 1));
        for (auto* e : extras) { e->setBounds (column.removeFromTop (30)); column.removeFromTop (8); }
        area.removeFromRight (8);
    }
    const auto each = area.getWidth() / juce::jmax (1, (int) knobs.size());
    for (auto& k : knobs) k->setBounds (area.removeFromLeft (each).withSizeKeepingCentre (each, juce::jmin (area.getHeight(), 100)));
}

Stage::Stage (Processor& p, const char* name, const char* enabler)
{
    title.setButtonText (fr (name));
    if (enabler != nullptr) attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.state, enabler, title);
    else title.setEnabled (false);
    addAndMakeVisible (title);
}

void Stage::paint (juce::Graphics& g)
{
    card.paint (g, getLocalBounds(), 0, [this] (juce::Graphics& c) { shared::style::drawCard (c, getLocalBounds().toFloat(), theme); });
}

//==============================================================================
namespace
{
juce::String msText (double ms) { return ms < 100 ? juce::String (ms, 1) : juce::String (juce::roundToInt (ms)); }
juce::String secondsText (double ms) { return juce::String (ms / 1000, 2); }
}

void TempoPanel::tick()
{
    const auto bpm = plugin.bpm.load();
    known = bpm > 1;
    tempo.bpm = known ? bpm : 120.0;
    tempo.beats = plugin.beatsPerBar.load(); tempo.unit = plugin.beatUnit.load();
    const auto key = shared::style::keyOf (juce::roundToInt (tempo.bpm * 100), tempo.beats, tempo.unit, known, hovered, copied.hashCode64());
    if (key != shown) { shown = key; layout(); repaint(); }
}

void TempoPanel::layout()
{
    cells.clear();
    auto area = getLocalBounds().toFloat().reduced (18, 14);
    area.removeFromTop (30 + 26); // titre, puis en-têtes de colonnes
    for (const auto& space : tempo.spaces())
    {
        auto row = area.removeFromTop (38);
        row.removeFromLeft (200);
        const auto pre = row.removeFromLeft (110), decay = row.removeFromLeft (110);
        cells.push_back ({ pre, msText (space.preDelayMs), msText (space.preDelayMs) + " ms" });
        cells.push_back ({ decay, secondsText (space.decayMs), secondsText (space.decayMs) + " s" });
    }
    area.removeFromTop (10 + 22);
    auto strip = area.removeFromTop (40);
    const auto echoes = tempo.echoes();
    const auto each = strip.getWidth() / (float) echoes.size();
    for (const auto& e : echoes) cells.push_back ({ strip.removeFromLeft (each).reduced (3, 0), msText (e.ms), msText (e.ms) + " ms" });
}

void TempoPanel::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (bounds.translated (0, 4), 12);
    shared::style::drawCard (g, bounds, theme);
    g.setColour (colour::rose.withAlpha (0.6f));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 12, 1);

    auto area = bounds.reduced (18, 14);
    auto top = area.removeFromTop (30);
    g.setColour (colour::paper); g.setFont (font (15.0f, true));
    g.drawText (fr ("Reverb & delay times for your buses"), top, juce::Justification::centredLeft);
    g.setColour (known ? colour::rose : colour::honey); g.setFont (font (13.0f, true));
    g.drawText (known ? juce::String (tempo.bpm, 1) + " BPM  " + juce::String (tempo.beats) + "/" + juce::String (tempo.unit)
                      : fr ("120 BPM until you press play"), top, juce::Justification::centredRight);

    auto heads = area.removeFromTop (26);
    g.setColour (colour::mauve); g.setFont (font (11.5f, true));
    const auto column = [&] (float w, const char* text) { g.drawText (fr (text), heads.removeFromLeft (w), juce::Justification::centredLeft); };
    column (200, "REVERB"); column (110, "PRE-DELAY"); column (110, "DECAY"); column (heads.getWidth(), "TAIL ENDS ON");

    const auto drawCell = [&] (size_t i, juce::Justification where)
    {
        const auto& c = cells[i];
        if ((int) i == hovered) { g.setColour (colour::rose.withAlpha (0.18f)); g.fillRoundedRectangle (c.area.reduced (0, 4).withTrimmedRight (10), 6); }
        g.setColour (colour::paper); g.setFont (font (15.0f, true));
        g.drawText (c.shown, c.area.reduced (6, 0), where);
    };
    size_t i = 0;
    for (const auto& space : tempo.spaces())
    {
        auto row = area.removeFromTop (38);
        g.setColour (colour::seam); g.fillRect (row.withHeight (1));
        auto name = row.removeFromLeft (200);
        g.setColour (colour::rose); g.setFont (font (14.0f, true));
        g.drawText (space.name, name.removeFromTop (21).withTrimmedTop (3), juce::Justification::centredLeft);
        g.setColour (colour::mauve); g.setFont (font (11.0f));
        g.drawText (fr (space.use), name, juce::Justification::centredLeft);
        drawCell (i++, juce::Justification::centredLeft); drawCell (i++, juce::Justification::centredLeft);
        row.removeFromLeft (220);
        g.setColour (colour::mauve); g.setFont (font (13.0f));
        g.drawText (space.length, row, juce::Justification::centredLeft);
    }
    area.removeFromTop (10);
    g.setColour (colour::mauve); g.setFont (font (11.5f, true));
    g.drawText (fr ("DELAY"), area.removeFromTop (22), juce::Justification::centredLeft);
    auto strip = area.removeFromTop (40);
    for (const auto& e : tempo.echoes())
    {
        const auto& c = cells[i];
        if ((int) i == hovered) { g.setColour (colour::rose.withAlpha (0.18f)); g.fillRoundedRectangle (c.area, 6); }
        g.setColour (colour::mauve); g.setFont (font (11.0f));
        g.drawText (e.name, c.area.withHeight (16), juce::Justification::centred);
        g.setColour (colour::paper); g.setFont (font (14.0f, true));
        g.drawText (c.shown, c.area.withTrimmedTop (16), juce::Justification::centred);
        ++i;
    }
    juce::ignoreUnused (strip);
    g.setColour (copied.isEmpty() ? colour::mauve : colour::honey); g.setFont (font (12.0f));
    g.drawFittedText (copied.isEmpty() ? fr ("Click a value to copy it. Pre-delay plus decay lasts exactly the note, so the tail ends on the beat. Adjust by ear from there.")
                                       : copied + fr (" copied: paste it into your reverb or delay."),
                      area.toNearestInt(), juce::Justification::centredLeft, 2);
}

void TempoPanel::hover (int i) { if (i != hovered) { hovered = i; tick(); } }

void TempoPanel::mouseMove (const juce::MouseEvent& e)
{
    for (size_t i = 0; i < cells.size(); ++i) if (cells[i].area.contains (e.position)) { hover ((int) i); setMouseCursor (juce::MouseCursor::PointingHandCursor); return; }
    hover (-1); setMouseCursor (juce::MouseCursor::NormalCursor);
}

void TempoPanel::mouseDown (const juce::MouseEvent& e)
{
    for (const auto& c : cells)
        if (c.area.contains (e.position)) { juce::SystemClipboard::copyTextToClipboard (c.copy); copied = c.shown; tick(); return; }
}

bool TempoPanel::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress::escapeKey) return false;
    if (onClose) onClose();
    return true;
}

Editor::Editor (Processor& p)
    : AudioProcessorEditor (p), plugin (p), presetBar (p.state, presets, keptByPresets),
      compStage (p, "Compression", id::compOn), toneStage (p, "Tone", id::toneOn), cleanStage (p, "Cleanup", id::cleanOn), colourStage (p, "Color", id::shineOn),
      levels (p), voice (p), tone (p), shine (p),
      input (p, id::input, "Input", "Vocal level going into the chain. Auto Mode and Calibrate Only set it for you."),
      output (p, id::output, "Output", "Final level, to sit the vocal in the mix. Presets never change it."),
      cut (p, id::cut, "Low Cut", "Removes rumble below the voice. Auto Mode and Calibrate Only set it just under your lowest note."),
      gate (p, id::gate, "Gate", "Below this threshold, the track is muted between phrases. It is the white line above."),
      depth (p, id::depth, "Range", "How far the gate turns the sound down. -60 dB: full silence."),
      denoise (p, id::denoise, "Denoise", "Removes background noise, even under the voice. Too high sounds metallic. Adds 21 ms of latency: set to 0 while recording."),
      sib (p, id::sib, "De-ess", "Softens S and SH sounds, only when they stick out: the yellow zone on the curve. Too high causes a lisp. At 0, nothing is removed."),
      sibHz (p, id::sibHz, "S Freq", "Center of your sibilance: the de-esser cuts here and leaves the air above. Often 5 to 7 kHz for a low voice, 7 to 10 kHz for a high one."),
      comp (p, id::comp, "Amount", "Settles the vocal and keeps it upfront. Two compressors share the work; lost level is made up."),
      attack (p, id::attack, "Attack", "Short: smooth vocal. Long: consonants snap more."),
      warm (p, id::warm, "Warmth", "Gentle saturation, with the character chosen above the knobs. It follows the vocal level, so loud singing does not overdrive it."),
      impact (p, id::impact, "Impact", "Lifts details and tames peaks across three bands: the vocal comes forward."),
      bright (p, id::bright, "Brightness", "Lifts the upper mids when they are weak, without hardening loud passages."),
      air (p, id::air, "Air", "Opens up the very top. Sibilance that is already loud is left alone."),
      twin (p, id::twin, "Double", "Adds a slightly detuned copy on each side."),
      compStyle (p.state, id::compStyle, theme, fr ("Clean: transparent leveling. Vintage: a fast FET-style stage grabs the peaks, then a slow opto-style stage holds the body, like an 1176 into an LA-2A. Both add a touch of harmonics as they work.")),
      warmType (p.state, id::warmType, theme, fr ("Character of Warmth. Tube: round, even harmonics on the body. Tape: soft on loud highs, with a gentle low-end bump. Console: thickens the low mids, like an input transformer.")),
      cleanPanel (p, { { { id::gateLook, "Lookahead", "The gate hears this far ahead, so it is already open when a soft syllable starts. Adds the same delay, compensated by your DAW." } },
                       { { id::gateAttack, "Attack", "How fast the gate opens." } },
                       { { id::gateHold, "Hold", "How long it stays open after the vocal drops, so word endings are not cut." } },
                       { { id::gateRelease, "Release", "How slowly it fades down between phrases. Longer is more natural." } },
                       { { id::gateHyst, "Hysteresis", "The gate opens at the threshold and only closes this far below it, so it does not flutter on quiet tails." } } }),
      compPanel (p, { { { id::peakRelease, "Peak Release", "How fast the peak stage lets go. Short: lively. Long: steadier." } },
                      { { id::parallel, "Parallel", "Vintage only: share of compressed sound blended with the dry vocal. 100 %: no parallel blend." } },
                      { { id::ceiling, "Ceiling", "Maximum output level of the final safety limiter." } } }),
      tempoPanel (p)
{
    setLookAndFeel (&look);
    setOpaque (true);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &presetBar, &compStage, &toneStage, &cleanStage, &colourStage,
             &levels, &voice, &compView, &tone, &shine, &mix, &fit, &original,
             &input, &output, &cut, &gate, &depth, &denoise, &sib, &sibHz, &comp, &attack, &warm, &impact, &bright, &air, &twin, &compStyle, &warmType, &cleanPanel, &compPanel, &cleanGear, &compGear, &zoom.button })
        zoom.stage.addAndMakeVisible (c);
    cleanPanel.setVisible (false); compPanel.setVisible (false);
    cleanGear.setTooltip (fr ("Advanced gate settings, and listening to what the de-esser and denoise remove."));
    compGear.setTooltip (fr ("Advanced compression settings and output ceiling."));
    cleanGear.onClick = [this] { cleanPanel.setVisible (cleanGear.getToggleState()); if (! cleanGear.getToggleState()) { plugin.listenSib = plugin.listenNoise = false; tick(); } };
    compGear.onClick = [this] { compPanel.setVisible (compGear.getToggleState()); };
    for (auto* b : { &listenSib, &listenNoise })
    {
        b->setClickingTogglesState (true);
        b->setColour (juce::TextButton::buttonOnColourId, colour::honey);
        b->setColour (juce::TextButton::textColourOnId, colour::night);
        cleanPanel.addAndMakeVisible (b); cleanPanel.extras.push_back (b);
    }
    listenSib.setButtonText (fr ("Listen De-ess"));
    listenSib.setTooltip (fr ("Hear only what the de-esser removes, to set S Freq. Ignored when bouncing."));
    listenSib.onClick = [this] { plugin.listenSib = listenSib.getToggleState(); };
    listenNoise.setButtonText (fr ("Listen Denoise"));
    listenNoise.setTooltip (fr ("Hear only what Denoise removes. If you hear the vocal in it, lower Denoise. Ignored when bouncing."));
    listenNoise.onClick = [this] { plugin.listenNoise = listenNoise.getToggleState(); };
    const std::pair<const char*, const char*> bands[] { { "Body", "Natural warmth and weight of the voice." }, { "Mud", "Cut it when the vocal sounds muffled or boxy." },
                                                        { "Presence", "What makes the words understandable." }, { "Highs", "Overall sparkle, without the dynamic behavior of Air." } };
    for (size_t b = 0; b < 4; ++b) zoom.stage.addAndMakeVisible (*(eq[b] = std::make_unique<Knob> (p, id::eqDb[b], bands[b].first, bands[b].second)));

    mix.setColour (juce::TextButton::buttonColourId, colour::rose);
    mix.setColour (juce::TextButton::textColourOffId, colour::night);
    mix.setTooltip (fr ("Click, then press play in your DAW. Listens to about 8 seconds of vocal and sets everything except Color: level, cleanup, de-ess, EQ and compression. Let a pause go by so it can learn the background noise."));
    mix.onClick = [this] { listen (Assistant::Goal::mix); };
    fit.setTooltip (fr ("Same listening, but only sets level, low cut, S frequency, gate and denoise. Use it when you already like your preset."));
    fit.onClick = [this] { listen (Assistant::Goal::fit); };
    original.setButtonText (fr ("Hear Original"));
    original.setTooltip (fr ("Compare with the untouched vocal at the same perceived loudness. Ignored when bouncing."));
    original.onClick = [this] { plugin.original = ! plugin.original; tick(); };

    // Les temps de réverbe au tempo : par-dessus tout le reste, sous le bandeau.
    times.setButtonText (fr ("Reverb Times"));
    times.setClickingTogglesState (true);
    times.setColour (juce::TextButton::buttonOnColourId, colour::rose);
    times.setColour (juce::TextButton::textColourOnId, colour::night);
    times.setTooltip (fr ("Pre-delay, decay and delay times at your song's tempo, for the reverb and delay on your buses. Luette adds no reverb itself."));
    times.onClick = [this]
    {
        tempoPanel.setVisible (times.getToggleState());
        if (times.getToggleState()) { tempoPanel.toFront (false); tempoPanel.tick(); tempoPanel.grabKeyboardFocus(); }
    };
    tempoPanel.onClose = [this] { times.setToggleState (false, juce::sendNotification); };
    zoom.stage.addAndMakeVisible (times);
    zoom.stage.addChildComponent (tempoPanel);

    zoom.stage.draw = [this] (juce::Graphics& g) { draw (g); };
    zoom.stage.over = [this] (juce::Graphics& g) { drawOver (g); };
    arrange();
    zoom.open();
    tick();
    startTimerHz (30);
}

void Editor::listen (Assistant::Goal goal)
{
    if (plugin.assistant.running()) plugin.assistant.cancel(); else plugin.assistant.start (goal);
    tick();
}

Editor::~Editor()
{
    // Sans la fenêtre, plus moyen de voir le choix d'écoute : on revient à la voix traitée.
    plugin.original = false;
    plugin.listenSib = plugin.listenNoise = false;
    setLookAndFeel (nullptr);
}

juce::String Editor::advice() const
{
    if (plugin.assistant.message().isNotEmpty()) return plugin.assistant.message();
    if (plugin.original) return fr ("You are hearing the original vocal, level-matched.");
    if (plugin.before.seconds() < 2) return fr ("Click Auto Mode, then play your vocal.");
    const auto level = plugin.before.integrated() + plugin.state.getRawParameterValue (id::input)->load();
    if (level < referenceLufs - 4) return fr ("Vocal input is too low: run Auto Mode or Calibrate Only again.");
    if (level > referenceLufs + 4) return fr ("Vocal input is too hot: run Auto Mode or Calibrate Only again.");
    if (plugin.state.getRawParameterValue (id::denoise)->load() > 0.005f && ! plugin.noiseKnown()) return fr ("Listen again so Denoise can learn your background noise.");
    if (averageReduction > 9) return fr ("Compression is working hard: lower it if the vocal gets choked.");
    return fr ("Level is right. Adjust to taste or try a preset.");
}

void Editor::tick()
{
    plugin.assistant.forgetIfChanged();
    const auto sibNow = plugin.sibDb.exchange (0), peaksNow = plugin.peaksDb.exchange (0), bodyNow = plugin.bodyDb.exchange (0);
    voice.push (plugin.voicePeak.exchange (0), plugin.cleanPeak.exchange (0));
    compView.push (peaksNow + bodyNow);
    averageReduction += 0.02f * (peaksNow + bodyNow - averageReduction);
    tone.tick (sibNow);
    shine.tick();
    levels.tick();
    const auto running = plugin.assistant.running(), mixing = running && plugin.assistant.goal() == Assistant::Goal::mix;
    mix.setButtonText (mixing ? fr ("Stop") : "Auto Mode");
    fit.setButtonText (running && ! mixing ? fr ("Stop") : "Calibrate Only");
    mix.setEnabled (! running || mixing);
    fit.setEnabled (! running || ! mixing);
    original.setToggleState (plugin.original, juce::dontSendNotification);
    if (tempoPanel.isVisible()) tempoPanel.tick();
    listenSib.setToggleState (plugin.listenSib, juce::dontSendNotification);
    listenNoise.setToggleState (plugin.listenNoise, juce::dontSendNotification);
    // Le conseil et la barre de progression ne sont redessinés que s'ils changent.
    const auto key = shared::style::keyOf (advice().hashCode64(), running, juce::roundToInt (plugin.assistant.progress() * 400.0f));
    if (key != shownAdvice) { shownAdvice = key; zoom.stage.repaint (adviceArea.withHeight (adviceArea.getHeight() + 8)); }
}

void Editor::paint (juce::Graphics& g) { g.fillAll (theme.night); }

void Editor::draw (juce::Graphics& g)
{
    // Le décor ne bouge jamais : dessiné une fois, puis recopié sous les vues qui se rafraîchissent.
    background.paint (g, zoom.stage.getLocalBounds(), shared::style::keyOf (bar.getY(), bar.getWidth()), [this] (juce::Graphics& b)
    {
        shared::style::drawBackground (b, zoom.stage.getLocalBounds().toFloat(), theme);
        // L'emblème : un fond de gorge, et la luette qui pend au milieu.
        juce::Path throat;
        throat.startNewSubPath (0.0f, 0.95f);
        throat.cubicTo (0.0f, -0.18f, 1.0f, -0.18f, 1.0f, 0.95f);
        throat.startNewSubPath (0.5f, 0.12f);
        throat.cubicTo (0.36f, 0.42f, 0.32f, 0.72f, 0.5f, 0.72f);
        throat.cubicTo (0.68f, 0.72f, 0.64f, 0.42f, 0.5f, 0.12f);
        shared::style::drawHeader (b, header.toFloat(), theme, "Luette", fr ("Vocal chain"), throat, JucePlugin_VersionString);
        shared::style::drawCard (b, bar.toFloat(), theme);
    });
}

void Editor::drawOver (juce::Graphics& g)
{
    g.setColour (colour::paper);
    g.setFont (font (13.0f));
    g.drawFittedText (advice(), adviceArea, juce::Justification::centredLeft, 4, 1.0f);
    if (! plugin.assistant.running()) return;
    const auto track = adviceArea.toFloat().withTop ((float) adviceArea.getBottom() + 3).withHeight (3);
    g.setColour (colour::seam); g.fillRect (track);
    g.setColour (colour::rose); g.fillRect (track.withWidth (track.getWidth() * plugin.assistant.progress()));
}

void Editor::arrange()
{
    auto area = zoom.stage.getLocalBounds().reduced (20, 0);
    area.removeFromTop (14);
    header = area.removeFromTop (shared::style::headerHeight);
    presetBar.setBounds (header.withSizeKeepingCentre (400, 28));
    {
        auto right = header.withTrimmedRight (14).withSizeKeepingCentre (header.getWidth() - 14, 28);
        zoom.button.setBounds (right.removeFromRight (58));
        right.removeFromRight (8);
        times.setBounds (right.removeFromRight (128));
    }
    tempoPanel.setBounds (juce::Rectangle<int> (620, 340).withPosition (header.getRight() - 620, header.getBottom() + 6));
    area.removeFromTop (12);

    // En bas, ce qui entre et ce qui sort. Au-dessus, à gauche la dynamique et le timbre, à droite le nettoyage et la couleur.
    bar = area.removeFromBottom (102).withTrimmedBottom (14);
    area.removeFromBottom (12);
    {
        auto inner = bar.reduced (12, 0);
        input.setBounds (inner.removeFromLeft (72).withSizeKeepingCentre (72, 80));
        output.setBounds (inner.removeFromRight (72).withSizeKeepingCentre (72, 80));
        inner.removeFromLeft (14); inner.removeFromRight (14);
        auto buttons = inner.removeFromLeft (134).withSizeKeepingCentre (134, 66);
        mix.setBounds (buttons.removeFromTop (36));
        fit.setBounds (buttons.removeFromBottom (24));
        inner.removeFromLeft (14);
        original.setBounds (inner.removeFromRight (140).withSizeKeepingCentre (140, 34));
        inner.removeFromRight (16);
        levels.setBounds (inner.removeFromRight (270).withSizeKeepingCentre (270, 42));
        inner.removeFromRight (16);
        adviceArea = inner.withSizeKeepingCentre (inner.getWidth(), 64);
    }

    const auto spread = [] (juce::Rectangle<int> strip, std::initializer_list<Knob*> knobs)
    {
        const auto each = strip.getWidth() / (int) knobs.size();
        for (auto* k : knobs) k->setBounds (strip.removeFromLeft (each));
    };
    const auto place = [&] (Stage& stage, juce::Rectangle<int> box, juce::Component& view, std::initializer_list<Knob*> knobs)
    {
        stage.setBounds (box);
        auto inner = box.reduced (10, 10).withTrimmedTop (26);
        spread (inner.removeFromBottom (84), knobs);
        inner.removeFromBottom (8);
        view.setBounds (inner);
    };

    auto left = area.removeFromLeft (470);
    area.removeFromLeft (12);
    {
        const auto box = left.removeFromTop (176);
        compStage.setBounds (box);
        auto inner = box.reduced (10, 10).withTrimmedTop (26);
        comp.setBounds (inner.removeFromLeft (120));
        attack.setBounds (inner.removeFromLeft (70).withSizeKeepingCentre (70, 84));
        inner.removeFromLeft (8);
        compView.setBounds (inner);
        compPanel.setBounds (inner);
        compGear.setBounds (box.getRight() - 72, box.getY() + 9, 22, 22);
        compStyle.setBounds (box.getRight() - 84 - 150, box.getY() + 9, 150, 22);
    }
    left.removeFromTop (12);
    place (toneStage, left, tone, { eq[0].get(), eq[1].get(), eq[2].get(), eq[3].get() });

    place (cleanStage, area.removeFromTop ((area.getHeight() - 12) / 2), voice, { &cut, &gate, &depth, &denoise, &sib, &sibHz });
    cleanPanel.setBounds (voice.getBounds());
    cleanGear.setBounds (cleanStage.getRight() - 72, cleanStage.getY() + 9, 22, 22);
    area.removeFromTop (12);
    place (colourStage, area, shine, { &warm, &impact, &bright, &air, &twin });
    warmType.setBounds (colourStage.getRight() - 62 - 200, colourStage.getY() + 9, 200, 22);
}
}
