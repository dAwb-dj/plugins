#include "Editor.h"

namespace vernis
{
void Look::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const auto area = b.getLocalBounds().toFloat();
    auto text = area;
    if (b.isEnabled())
    {
        const auto track = area.withSizeKeepingCentre (28, 16).withRightX (area.getRight() - 1);
        g.setColour (b.getToggleState() ? colour::emerald : over ? colour::moss : colour::seam);
        g.fillRoundedRectangle (track, 8);
        g.setColour (colour::paper);
        g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre ({ b.getToggleState() ? track.getRight() - 8 : track.getX() + 8, track.getCentreY() }));
        text = text.withRight (track.getX() - 6);
    }
    g.setColour (b.getToggleState() || ! b.isEnabled() ? colour::paper : colour::moss);
    g.setFont (font (b.getProperties().contains ("small") ? 13.0f : 15.0f, ! b.getProperties().contains ("small")));
    g.drawText (b.getButtonText(), text, juce::Justification::centredLeft);
}

//==============================================================================
Knob::Knob (Processor& p, const char* name, const char* title, const char* help) : attachment (p.state, name, slider)
{
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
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

void Stage::paint (juce::Graphics& g) { shared::style::drawCard (g, getLocalBounds().toFloat(), theme); }

//==============================================================================
Editor::Editor (Processor& p)
    : AudioProcessorEditor (p), plugin (p), presetBar (p.state, presets, keptByPresets),
      eqStage (p, "1  Égaliseur", id::eqOn), glueStage (p, "2  Colle", id::glueOn), tubeStage (p, "3  EQ à lampe", id::tubeOn),
      imageStage (p, "4  Image stéréo", id::imageOn), volumeStage (p, "5  Volume", nullptr),
      eq (p), stereo (p), tubeView (p), loudness (p),
      input (p, id::input, "Entrée", "Niveau du mix à l'entrée de la chaîne. « Réglage auto » et « Volume seul » s'en occupent."),
      cut (p, id::cut, "Coupe-bas", "Retire l'infra-grave inaudible qui prend de la place. 25 à 30 Hz suffit."),
      threshold (p, id::threshold, "Seuil", "Plus bas, plus ça compresse. Vise 1 à 3 dB de réduction."),
      ratio (p, id::ratio, "Ratio", "1.5:1 à 2:1 pour coller sans écraser."),
      attack (p, id::attack, "Attaque", "Lente, elle laisse passer le punch des kicks."),
      release (p, id::release, "Retour", "Règle-le pour que la compression respire avec le tempo."),
      mono (p, id::mono, "Basses mono", "Tout ce qui est plus grave que cette fréquence passe au centre."),
      widthMid (p, id::widthMid, "Médiums", "Largeur des graves et médiums. 100 % : inchangée."),
      widthHigh (p, id::widthHigh, "Aigus", "Largeur au-dessus de 2,5 kHz. 100 % : inchangée."),
      open (p, id::open, "Ouverture", "Crée de la largeur à partir de ce qui est au centre, sans abîmer l'écoute en mono."),
      dose (p, id::dose, "Dosage", "Quantité de couleur. Le volume perçu reste à peu près le même, pour juger le son et pas la puissance."),
      weight (p, id::weight, "Poids", "Monte le grave très progressivement. La fréquence se règle en glissant le point de gauche sur la courbe."),
      dip (p, id::dip, "Creux", "Creuse juste au-dessus du grave monté : du poids sans la boue."),
      forward (p, id::forward, "Avant", "Avance les voix et les synthés. La fréquence se règle sur la courbe."),
      tubeAir (p, id::tubeAir, "Air", "Bosse très large tout en haut : brillance douce. La fréquence se règle sur la courbe."),
      drive (p, id::drive, "Lampe", "Saturation de la lampe : ajoute des harmoniques chaudes et arrondit les crêtes."),
      clip (p, id::clip, "Écrêteur", "Part des crêtes rabotée avant le limiteur. Plus haut, plus fort sans pomper, jusqu'à entendre de la distorsion."),
      push (p, id::push, "Poussée", "Monte le son dans l'écrêteur et le limiteur. C'est le réglage du volume."),
      ceiling (p, id::ceiling, "Plafond", "Crête vraie maximale. -1 dB évite la distorsion à l'encodage en MP3 ou AAC."),
      limitRelease (p, id::limitRelease, "Retour", "Court : plus fort et plus nerveux. Long : plus propre et plus doux.")
{
    setLookAndFeel (&look);
    for (auto* k : { &widthMid, &widthHigh }) k->slider.getProperties().set ("neutral", 1.0); // 100 % : largeur inchangée
    for (juce::Component* c : std::initializer_list<juce::Component*> { &presetBar, &eqStage, &glueStage, &tubeStage, &imageStage, &volumeStage, &eq, &glueView, &volumeView,
             &stereo, &tubeView, &loudness, &automatic, &undo, &calibrate, &resetMeasure, &load, &aim, &equal,
             &input, &cut, &threshold, &ratio, &attack, &release, &mono, &widthMid, &widthHigh, &open, &dose, &weight, &dip, &forward, &tubeAir, &drive, &clip, &push, &ceiling, &limitRelease })
        addAndMakeVisible (c);
    const std::pair<const char*, const char*> bands[] { { "Graves", "Poids du kick et de la basse. Un dB suffit souvent." }, { "Boue", "À baisser quand le mix sonne étouffé ou confus." },
                                                        { "Présence", "Attaque et lisibilité. Trop haut, ça fatigue l'oreille." }, { "Air", "Brillance et ouverture, tout en haut." } };
    for (size_t b = 0; b < 4; ++b) addAndMakeVisible (*(eqKnobs[b] = std::make_unique<Knob> (p, id::eqDb[b], bands[b].first, bands[b].second)));

    automatic.setColour (juce::TextButton::buttonColourId, colour::emerald);
    automatic.setColour (juce::TextButton::textColourOffId, colour::lacquer);
    automatic.setTooltip (fr ("Clique, puis lance le morceau. Vernis écoute le timbre, la dynamique, la stéréo et le volume, puis règle toute la chaîne. Avec une référence chargée, il s'en rapproche."));
    automatic.onClick = [this] { if (plugin.autopilot.running()) plugin.autopilot.stop(); else plugin.startAuto(); tick(); };
    undo.setTooltip (fr ("Remet tous les réglages comme avant le réglage auto."));
    undo.onClick = [this] { plugin.autopilot.undo(); tick(); };
    calibrate.onClick = [this] { if (plugin.assistant.running()) plugin.assistant.cancel(); else { plugin.autopilot.stop(); plugin.autopilot.dismiss(); plugin.setListen (Listen::master); plugin.equalLoudness = false; plugin.assistant.start(); } };
    calibrate.setTooltip (fr ("Écoute le morceau et règle seulement l'entrée et la poussée, pour atteindre la cible sans toucher au reste."));
    resetMeasure.onClick = [this] { plugin.resetMeasures(); plugin.assistant.dismiss(); plugin.autopilot.dismiss(); };
    load.onClick = [this] { chooseReference(); };
    load.setTooltip (fr ("WAV, AIFF, MP3 ou M4A. Tu peux aussi glisser le fichier sur la fenêtre."));
    aim.onClick = [this]
    {
        auto* t = plugin.state.getParameter (id::target);
        t->beginChangeGesture();
        t->setValueNotifyingHost (t->convertTo0to1 (juce::jlimit (-20.0f, -5.0f, plugin.reference.lufs())));
        t->endChangeGesture();
    };

    const char* names[] { "Master", "Original", "Référence" };
    for (size_t i = 0; i < 3; ++i)
    {
        auto& b = listens[i];
        b.setButtonText (fr (names[i]));
        b.setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
        b.onClick = [this, i] { plugin.setListen ((Listen) i); tick(); };
        addAndMakeVisible (b);
    }
    equal.getProperties().set ("small", true);
    equal.onClick = [this] { plugin.equalLoudness = equal.getToggleState(); };
    equal.setTooltip (fr ("Ramène les trois écoutes au même volume perçu, pour juger le son et pas la puissance. Ignoré à l'export."));

    setSize (1160, 740);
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
    chooser = std::make_unique<juce::FileChooser> (fr ("Choisir un morceau de référence"), plugin.reference.file(), "*.wav;*.aif;*.aiff;*.mp3;*.m4a;*.aac;*.flac;*.caf");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) plugin.loadReference (c.getResult()); });
}

juce::String Editor::advice() const
{
    if (plugin.autopilot.message().isNotEmpty() && ! plugin.assistant.running()) return plugin.autopilot.message();
    if (plugin.assistant.message().isNotEmpty()) return plugin.assistant.message();
    const auto value = plugin.after.integrated(), target = plugin.state.getRawParameterValue (id::target)->load();
    if (plugin.after.seconds() < 3) return fr ("Lance le passage le plus fort du morceau, ou clique sur Réglage auto.");
    if (plugin.limiterAverage.load() > 4.0f) return fr ("Le limiteur travaille beaucoup : vise moins fort ou monte l'écrêteur.");
    const auto gap = target - value;
    if (gap > 0.5f) return "Il manque " + juce::String (gap, 1) + " dB pour atteindre la cible.";
    if (gap < -2.7f) return juce::String (-gap, 1) + fr (" dB au-dessus de la cible.");
    if (gap < -0.5f) return fr ("Dans la cible : un passage fort seul dépasse d'environ 2 dB la moyenne du morceau.");
    return "Pile sur la cible.";
}

juce::String Editor::listenText() const
{
    const auto l = plugin.getListen();
    if (l == Listen::reference && plugin.reference.lufs() <= silence) return fr ("Aucune référence chargée");
    if (! plugin.equalLoudness) return {};
    const auto db = plugin.matchDb (l);
    return db > -0.05f ? fr ("Niveau inchangé") : fr ("Écoute baissée de ") + juce::String (-db, 1) + " dB";
}

void Editor::tick()
{
    plugin.assistant.forgetIfChanged();
    eq.tick();
    stereo.tick();
    glueView.push (plugin.glueDb.exchange (0));
    const auto clipped = plugin.clipDb.exchange (0);
    volumeView.push (clipped, plugin.limitDb.exchange (0));
    tubeView.repaint();
    loudness.repaint();

    const auto running = plugin.assistant.running();
    calibrate.setButtonText (running ? fr ("Arrêter") : "Volume seul");
    automatic.setButtonText (! plugin.autopilot.running() ? fr ("Réglage auto") : plugin.autopilot.following() ? fr ("Arrêter l'écoute") : fr ("Arrêter"));
    undo.setVisible (plugin.autopilot.canUndo() && (! plugin.autopilot.running() || plugin.autopilot.following()));
    const auto info = plugin.reference.info();
    aim.setEnabled (info.lufs > silence);
    for (size_t i = 0; i < 3; ++i) listens[i].setToggleState ((size_t) plugin.getListen() == i, juce::dontSendNotification);
    equal.setToggleState (plugin.equalLoudness, juce::dontSendNotification);
    repaint (bar);
}

void Editor::paint (juce::Graphics& g)
{
    shared::style::drawBackground (g, getLocalBounds().toFloat(), theme);
    // Emblème : trois couches de vernis.
    juce::Path coats;
    for (const auto y : { 0.28f, 0.52f, 0.76f })
    {
        coats.startNewSubPath (0.0f, y);
        coats.quadraticTo (0.5f, y + 0.36f, 1.0f, y);
    }
    coats.startNewSubPath (0.0f, 0.28f);
    coats.quadraticTo (0.5f, -0.10f, 1.0f, 0.28f);
    shared::style::drawHeader (g, header.toFloat(), theme, "Vernis", fr ("Chaîne de mastering"), coats);
    shared::style::drawCard (g, loudnessPanel.toFloat(), theme);
    shared::style::drawCard (g, bar.toFloat(), theme);
    g.setColour (colour::seam.withAlpha (0.6f));
    g.fillRect (load.getX() - 16, bar.getY() + 14, 1, bar.getHeight() - 28);
}

void Editor::paintOverChildren (juce::Graphics& g)
{
    g.setColour (colour::paper);
    g.setFont (font (13.0f));
    g.drawFittedText (advice(), adviceArea, juce::Justification::centredLeft, 3, 1.0f);
    const auto learning = plugin.autopilot.running() && ! plugin.autopilot.following();
    if (plugin.assistant.running() || learning)
    {
        const auto track = adviceArea.toFloat().withTop ((float) adviceArea.getBottom() + 3).withHeight (3);
        g.setColour (colour::seam); g.fillRect (track);
        g.setColour (colour::emerald); g.fillRect (track.withWidth (track.getWidth() * (learning ? plugin.autopilot.progress() : plugin.assistant.progress())));
    }

    const auto info = plugin.reference.info();
    g.setColour (info.problem.isNotEmpty() ? colour::honey : info.name.isNotEmpty() ? colour::paper : colour::moss);
    const auto detail = info.problem.isNotEmpty() ? info.problem : info.loading ? fr ("analyse…") : juce::String (info.lufs, 1) + " LUFS";
    g.drawText (info.name.isEmpty() ? fr ("Un morceau que tu aimes") : detail + fr ("  ·  ") + info.name, referenceArea, juce::Justification::centredLeft, true);
    g.setColour (colour::moss);
    g.setFont (font (12.0f));
    g.drawText (listenText(), statusArea, juce::Justification::centredRight, true);
}

void Editor::resized()
{
    auto area = getLocalBounds().reduced (20, 0);
    area.removeFromTop (12);
    header = area.removeFromTop (shared::style::headerHeight);
    presetBar.setBounds (header.withSizeKeepingCentre (400, 28));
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
    row.removeFromLeft (12);
    place (tubeStage, row.removeFromLeft (360), tubeView, { &dose, &weight, &dip, &forward, &tubeAir, &drive });
    row.removeFromLeft (12);
    place (imageStage, row.removeFromLeft (244), stereo, { &mono, &widthMid, &widthHigh, &open });
    row.removeFromLeft (12);
    place (volumeStage, row, volumeView, { &clip, &push, &ceiling, &limitRelease });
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
    inner.removeFromLeft (32);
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
