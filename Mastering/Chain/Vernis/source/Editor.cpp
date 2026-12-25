#include "Editor.h"

namespace vernis
{
void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const auto& colour = paletteOf (b);
    const auto area = b.getLocalBounds().toFloat();
    auto text = area;
    if (b.isEnabled())
    {
        const auto track = area.withSizeKeepingCentre (28, 16).withRightX (area.getRight() - 1);
        g.setColour (b.getToggleState() ? colour.emerald : over ? colour.moss : colour.seam);
        g.fillRoundedRectangle (track, 8);
        g.setColour (colour.paper);
        g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre ({ b.getToggleState() ? track.getRight() - 8 : track.getX() + 8, track.getCentreY() }));
        text = text.withRight (track.getX() - 6);
    }
    g.setColour (b.getToggleState() || ! b.isEnabled() ? colour.paper : colour.moss);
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

Stage::Stage (Processor& p, const char* name, const char* enabler)
{
    title.setButtonText (fr (name));
    if (enabler != nullptr) attachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.state, enabler, title);
    else title.setEnabled (false);
    addAndMakeVisible (title);
}

void Stage::paint (juce::Graphics& g)
{
    const auto& colour = paletteOf (*this);
    card.paint (g, getLocalBounds(), (juce::int64) (juce::pointer_sized_int) &colour, [&] (juce::Graphics& c) { shared::style::drawCard (c, getLocalBounds().toFloat(), colour.theme); });
}

//==============================================================================
Editor::Editor (Processor& p)
    : AudioProcessorEditor (p), plugin (p), presetBar (p.state, presets, keptByPresets),
      eqStage (p, "1  EQ", id::eqOn), glueStage (p, "2  Glue", id::glueOn), tubeStage (p, "3  Tube EQ", id::tubeOn),
      imageStage (p, "4  Stereo", id::imageOn), volumeStage (p, "5  Loudness", nullptr),
      eq (p), stereo (p), tubeView (p), loudness (p),
      input (p, id::input, "Input", "Mix level going into the chain. Auto Mode and Loudness Only set it for you."),
      cut (p, id::cut, "Low Cut", "Removes inaudible sub rumble that eats headroom. 25 to 30 Hz is enough."),
      threshold (p, id::threshold, "Threshold", "Lower means more compression. Aim for 1 to 3 dB of reduction."),
      ratio (p, id::ratio, "Ratio", "1.5:1 to 2:1 glues without squashing."),
      attack (p, id::attack, "Attack", "Slower lets the punch of the kicks through."),
      release (p, id::release, "Release", "Set it so the compression breathes with the tempo."),
      mono (p, id::mono, "Mono Bass", "Everything below this frequency goes to the center."),
      widthMid (p, id::widthMid, "Mids", "Width of lows and mids. 100 %: unchanged."),
      widthHigh (p, id::widthHigh, "Highs", "Width above 2.5 kHz. 100 %: unchanged."),
      open (p, id::open, "Spread", "Creates width from what sits in the center, without hurting mono playback."),
      dose (p, id::dose, "Amount", "How much color. Perceived loudness stays about the same, so you judge the tone, not the level."),
      weight (p, id::weight, "Weight", "Very gradual low boost. Drag the left dot on the curve to set its frequency."),
      dip (p, id::dip, "Dip", "Cuts just above the boosted lows: weight without mud."),
      forward (p, id::forward, "Forward", "Brings vocals and synths forward. Set its frequency on the curve."),
      tubeAir (p, id::tubeAir, "Air", "Very wide boost at the top: smooth sheen. Set its frequency on the curve."),
      drive (p, id::drive, "Drive", "Tube saturation: adds warm harmonics and rounds off peaks."),
      tape (p, id::tape, "Tape", "Mastering tape, driven by Push: rounds off loud peaks, highs first, with a gentle low-end bump. Glues the mix before the clipper."),
      clip (p, id::clip, "Clipper", "Share of the peaks shaved off before the limiter. Higher gets louder without pumping, until you hear distortion."),
      push (p, id::push, "Push", "Drives the sound into the clipper and limiter. This is the loudness control."),
      ceiling (p, id::ceiling, "Ceiling", "Maximum true peak. -1 dB avoids distortion when encoding to MP3 or AAC."),
      limitRelease (p, id::limitRelease, "Release", "Short: louder and punchier. Long: cleaner and smoother."),
      glueStyle (p.state, id::glueStyle, palettes()[0].theme, fr ("VCA: precise and clean, like a console bus compressor. Vari-Mu: like a tube compressor, the ratio grows with level and it reacts more gently, with a touch of tube warmth as it works."))
{
    std::vector<std::pair<juce::String, juce::String>> modes;
    for (int m = 0; m < numModes; ++m) modes.emplace_back (id::modeFamilies[m], fr (id::modeNames[m]));
    shared::style::fillByFamily (modeBox, modes);
    modeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.state, id::mode, modeBox);
    modeBox.setTooltip ("What Auto aims for, and the colour of Vernis. Each mode is measured on hundreds of released tracks of that style.");
    zoom.stage.addAndMakeVisible (modeBox);
    applyMode();
    for (auto* k : { &widthMid, &widthHigh }) k->slider.getProperties().set ("neutral", 1.0); // 100 % : largeur inchangée
    for (juce::Component* c : std::initializer_list<juce::Component*> { &presetBar, &eqStage, &glueStage, &tubeStage, &imageStage, &volumeStage, &eq, &glueView, &volumeView,
             &stereo, &tubeView, &loudness, &automatic, &undo, &calibrate, &resetMeasure, &load, &aim, &equal,
             &input, &cut, &threshold, &ratio, &attack, &release, &mono, &widthMid, &widthHigh, &open, &dose, &weight, &dip, &forward, &tubeAir, &drive, &tape, &clip, &push, &ceiling, &limitRelease, &glueStyle, &zoom.button })
        zoom.stage.addAndMakeVisible (c);
    const std::pair<const char*, const char*> bands[] { { "Low", "Weight of the kick and bass. One dB is often enough." }, { "Mud", "Cut it when the mix sounds muffled or cluttered." },
                                                        { "Presence", "Attack and clarity. Too much gets tiring." }, { "Air", "Sheen and openness at the very top." } };
    for (size_t b = 0; b < 4; ++b) zoom.stage.addAndMakeVisible (*(eqKnobs[b] = std::make_unique<Knob> (p, id::eqDb[b], bands[b].first, bands[b].second)));

    automatic.setTooltip (fr ("Click, then play your track. Vernis listens to tone, dynamics, stereo and loudness, then sets the whole chain. With a reference loaded, it moves toward it."));
    automatic.onClick = [this] { if (plugin.autopilot.running()) plugin.autopilot.stop(); else plugin.startAuto(); tick(); };
    undo.setTooltip (fr ("Restores every setting from before Auto Mode."));
    undo.onClick = [this] { plugin.autopilot.undo(); tick(); };
    calibrate.onClick = [this] { if (plugin.assistant.running()) plugin.assistant.cancel(); else { plugin.autopilot.stop(); plugin.autopilot.dismiss(); plugin.setListen (Listen::master); plugin.equalLoudness = false; plugin.assistant.start(); } };
    calibrate.setTooltip (fr ("Listens to the track and only sets Input and Push to hit the target, leaving the rest alone."));
    resetMeasure.onClick = [this] { plugin.resetMeasures(); plugin.assistant.dismiss(); plugin.autopilot.dismiss(); };
    load.onClick = [this] { chooseReference(); };
    load.setTooltip (fr ("WAV, AIFF, MP3 or M4A. You can also drop the file on the window."));
    aim.onClick = [this]
    {
        auto* t = plugin.state.getParameter (id::target);
        t->beginChangeGesture();
        t->setValueNotifyingHost (t->convertTo0to1 (juce::jlimit (-20.0f, -5.0f, plugin.reference.lufs())));
        t->endChangeGesture();
    };

    const char* names[] { "Master", "Original", "Reference" };
    for (size_t i = 0; i < 3; ++i)
    {
        auto& b = listens[i];
        b.setButtonText (fr (names[i]));
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
        b.onClick = [this, i] { plugin.setListen ((Listen) i); tick(); };
        zoom.stage.addAndMakeVisible (b);
    }
    equal.getProperties().set ("small", true);
    equal.onClick = [this] { plugin.equalLoudness = equal.getToggleState(); };
    equal.setTooltip (fr ("Plays all three at the same perceived loudness, so you judge the sound, not the level. Ignored when bouncing."));

    setOpaque (true);
    zoom.stage.draw = [this] (juce::Graphics& g) { draw (g); };
    zoom.stage.over = [this] (juce::Graphics& g) { drawOver (g); };
    arrange();
    zoom.open();
    tick();
    startTimerHz (30);
}

Editor::~Editor()
{
    // Sans la fenêtre, plus moyen de voir le choix d'écoute : on revient au master.
    plugin.setListen (Listen::master);
    plugin.equalLoudness = false;
    setLookAndFeel (nullptr);
}

void Editor::chooseReference()
{
    chooser = std::make_unique<juce::FileChooser> (fr ("Choose a reference track"), plugin.reference.file(), "*.wav;*.aif;*.aiff;*.mp3;*.m4a;*.aac;*.flac;*.caf");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) plugin.loadReference (c.getResult()); });
}

juce::String Editor::advice() const
{
    if (plugin.autopilot.message().isNotEmpty() && ! plugin.assistant.running()) return plugin.autopilot.message();
    if (plugin.assistant.message().isNotEmpty()) return plugin.assistant.message();
    const auto value = plugin.after.integrated(), target = plugin.state.getRawParameterValue (id::target)->load();
    if (plugin.after.seconds() < 3) return fr ("Play the loudest section of the track, or click Auto Mode.");
    if (plugin.limiterAverage.load() > 4.0f) return fr ("The limiter is working hard: aim lower or raise the clipper.");
    const auto gap = target - value;
    if (gap > 0.5f) return juce::String (gap, 1) + " dB short of the target.";
    if (gap < -2.7f) return juce::String (-gap, 1) + fr (" dB above the target.");
    if (gap < -0.5f) return fr ("On target: a loud section alone runs about 2 dB above the whole-track average.");
    return "Right on target.";
}

juce::String Editor::listenText() const
{
    const auto l = plugin.getListen();
    if (l == Listen::reference && plugin.reference.lufs() <= silence) return fr ("No reference loaded");
    if (! plugin.equalLoudness) return {};
    const auto db = plugin.matchDb (l);
    return db > -0.05f ? fr ("Level unchanged") : fr ("Monitoring lowered by ") + juce::String (-db, 1) + " dB";
}

void Editor::applyMode()
{
    shownMode = plugin.mode();
    const auto& colour = palettes()[(size_t) shownMode];
    modeBox.setSelectedId (shownMode + 1, juce::dontSendNotification); // le menu suit tout de suite, sans attendre l'attache
    setLookAndFeel (nullptr);
    look = std::make_unique<Look> (colour.theme);
    setLookAndFeel (look.get());
    glueStyle.setTheme (colour.theme);
    automatic.setColour (juce::TextButton::buttonColourId, colour.emerald);
    automatic.setColour (juce::TextButton::textColourOffId, colour.lacquer);
    repaint();
}

void Editor::tick()
{
    if (plugin.mode() != shownMode) applyMode();
    plugin.assistant.forgetIfChanged();
    eq.tick();
    stereo.tick();
    glueView.push (plugin.glueDb.exchange (0));
    const auto clipped = plugin.clipDb.exchange (0);
    volumeView.push (clipped, plugin.limitDb.exchange (0));
    // Chaque vue n'est redessinée que si ce qu'elle montre a changé : lecture arrêtée, presque plus rien ne bouge.
    if (const auto now = tubeView.state(); now != shownTube) { shownTube = now; tubeView.repaint(); }
    if (const auto now = loudness.state(); now != shownLoudness) { shownLoudness = now; loudness.repaint(); }

    const auto running = plugin.assistant.running();
    calibrate.setButtonText (running ? fr ("Stop") : "Loudness Only");
    automatic.setButtonText (! plugin.autopilot.running() ? fr ("Auto Mode") : plugin.autopilot.following() ? fr ("Stop Listening") : fr ("Stop"));
    undo.setVisible (plugin.autopilot.canUndo() && (! plugin.autopilot.running() || plugin.autopilot.following()));
    const auto info = plugin.reference.info();
    aim.setEnabled (info.lufs > silence);
    for (size_t i = 0; i < 3; ++i) listens[i].setToggleState ((size_t) plugin.getListen() == i, juce::dontSendNotification);
    equal.setToggleState (plugin.equalLoudness, juce::dontSendNotification);
    const auto learning = plugin.autopilot.running() && ! plugin.autopilot.following();
    const auto progress = learning ? plugin.autopilot.progress() : plugin.assistant.running() ? plugin.assistant.progress() : -1.0f;
    if (const auto now = shared::style::keyOf (advice().hashCode64(), juce::roundToInt (progress * 400.0f)); now != shownAdvice)
    { shownAdvice = now; zoom.stage.repaint (adviceArea.withHeight (adviceArea.getHeight() + 8)); }
    if (const auto now = shared::style::keyOf (info.name.hashCode64(), info.problem.hashCode64(), info.loading, juce::roundToInt (info.lufs * 10.0f), listenText().hashCode64(), shownMode);
        now != shownReference)
    { shownReference = now; for (const auto& area : { referenceArea, statusArea, modeLabel }) zoom.stage.repaint (area); }
}

void Editor::paint (juce::Graphics& g) { g.fillAll (paletteOf (*this).theme.night); }

void Editor::draw (juce::Graphics& g)
{
    // Le décor ne change qu'avec le mode : dessiné une fois, puis recopié sous les vues qui se rafraîchissent.
    const auto& colour = paletteOf (*this);
    background.paint (g, zoom.stage.getLocalBounds(), shared::style::keyOf (&colour, bar.getY(), load.getX()), [&] (juce::Graphics& b)
    {
        shared::style::drawBackground (b, zoom.stage.getLocalBounds().toFloat(), colour.theme);
        // Emblème : trois couches de vernis.
        juce::Path coats;
        for (const auto y : { 0.28f, 0.52f, 0.76f })
        {
            coats.startNewSubPath (0.0f, y);
            coats.quadraticTo (0.5f, y + 0.36f, 1.0f, y);
        }
        coats.startNewSubPath (0.0f, 0.28f);
        coats.quadraticTo (0.5f, -0.10f, 1.0f, 0.28f);
        shared::style::drawHeader (b, header.toFloat(), colour.theme, "Vernis", fr ("Mastering chain"), coats, JucePlugin_VersionString);
        shared::style::drawCard (b, loudnessPanel.toFloat(), colour.theme);
        shared::style::drawCard (b, bar.toFloat(), colour.theme);
        b.setColour (colour.seam.withAlpha (0.6f));
        b.fillRect (load.getX() - 16, bar.getY() + 14, 1, bar.getHeight() - 28);
    });
}

void Editor::drawOver (juce::Graphics& g)
{
    const auto& colour = paletteOf (*this);
    g.setColour (colour.paper);
    g.setFont (font (13.0f));
    g.drawFittedText (advice(), adviceArea, juce::Justification::centredLeft, 3, 1.0f);
    const auto learning = plugin.autopilot.running() && ! plugin.autopilot.following();
    if (plugin.assistant.running() || learning)
    {
        const auto track = adviceArea.toFloat().withTop ((float) adviceArea.getBottom() + 3).withHeight (3);
        g.setColour (colour.seam); g.fillRect (track);
        g.setColour (colour.emerald); g.fillRect (track.withWidth (track.getWidth() * (learning ? plugin.autopilot.progress() : plugin.assistant.progress())));
    }

    const auto info = plugin.reference.info();
    g.setColour (info.problem.isNotEmpty() ? colour.honey : info.name.isNotEmpty() ? colour.paper : colour.moss);
    const auto detail = info.problem.isNotEmpty() ? info.problem : info.loading ? fr ("analyzing…") : juce::String (info.lufs, 1) + " LUFS";
    g.drawText (info.name.isEmpty() ? fr ("A track you love") : detail + fr ("  ·  ") + info.name, referenceArea, juce::Justification::centredLeft, true);
    g.setColour (colour.moss);
    g.setFont (font (12.0f));
    g.drawText (listenText(), statusArea, juce::Justification::centredRight, true);
    g.drawText ("Mode", modeLabel, juce::Justification::centredLeft, true);
}

void Editor::arrange()
{
    auto area = zoom.stage.getLocalBounds().reduced (20, 0);
    area.removeFromTop (12);
    header = area.removeFromTop (shared::style::headerHeight);
    presetBar.setBounds (header.withSizeKeepingCentre (400, 28));
    zoom.button.setBounds (header.withTrimmedRight (14).removeFromRight (58).withSizeKeepingCentre (58, 28));
    area.removeFromTop (12);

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

    // En haut, le timbre et le volume mesuré. Au milieu, la suite de la chaîne de gauche à droite.
    auto top = area.removeFromTop (290);
    loudnessPanel = top.removeFromRight (376);
    top.removeFromRight (12);
    place (eqStage, top, eq, { &cut, eqKnobs[0].get(), eqKnobs[1].get(), eqKnobs[2].get(), eqKnobs[3].get() });
    {
        const auto inner = loudnessPanel.reduced (18, 16);
        resetMeasure.setBounds (inner.withHeight (24).withLeft (inner.getRight() - 112));
        loudness.setBounds (inner);
        loudness.toBack();
    }
    area.removeFromTop (12);

    auto row = area.removeFromTop (236);
    place (glueStage, row.removeFromLeft (240), glueView, { &threshold, &ratio, &attack, &release });
    glueStyle.setBounds (glueStage.getRight() - 58 - 112, glueStage.getY() + 9, 112, 22);
    row.removeFromLeft (12);
    place (tubeStage, row.removeFromLeft (340), tubeView, { &dose, &weight, &dip, &forward, &tubeAir, &drive });
    row.removeFromLeft (12);
    place (imageStage, row.removeFromLeft (220), stereo, { &mono, &widthMid, &widthHigh, &open });
    row.removeFromLeft (12);
    place (volumeStage, row, volumeView, { &push, &tape, &clip, &ceiling, &limitRelease });
    area.removeFromTop (12);

    // En bas, ce qui se fait une fois par morceau : caler, puis comparer.
    bar = area.removeFromTop (98);
    auto inner = bar.reduced (12, 0);
    input.setBounds (inner.removeFromLeft (72).withSizeKeepingCentre (72, 82));
    inner.removeFromLeft (12);
    auto actions = inner.removeFromLeft (134).withSizeKeepingCentre (134, 74);
    automatic.setBounds (actions.removeFromTop (40));
    calibrate.setBounds (actions.removeFromBottom (27));
    inner.removeFromLeft (14);
    auto told = inner.removeFromLeft (236).withSizeKeepingCentre (236, 78);
    undo.setBounds (told.removeFromBottom (22).removeFromLeft (160));
    adviceArea = told.withTrimmedBottom (5);
    inner.removeFromLeft (20);
    {
        auto column = inner.removeFromLeft (120).withSizeKeepingCentre (120, 70);
        modeLabel = column.removeFromTop (30);
        modeBox.setBounds (column.removeFromBottom (30));
    }
    inner.removeFromLeft (20);
    auto upper = inner.withSizeKeepingCentre (inner.getWidth(), 70).removeFromTop (30);
    auto lower = upper.translated (0, 40);
    load.setBounds (upper.removeFromLeft (168));
    aim.setBounds (upper.removeFromRight (126));
    referenceArea = upper.reduced (12, 0);
    for (auto& b : listens) b.setBounds (lower.removeFromLeft (84));
    equal.setBounds (lower.removeFromRight (126));
    statusArea = lower.reduced (12, 0);
}
}
