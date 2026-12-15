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
      compStage (p, "Compression", id::compOn), toneStage (p, "Tonalité", id::toneOn), cleanStage (p, "Nettoyage", id::cleanOn), colourStage (p, "Couleur", id::shineOn),
      levels (p), voice (p), tone (p), shine (p),
      input (p, id::input, "Entrée", "Niveau de la voix avant la chaîne. « Mode auto » et « Caler seulement » l'ajustent après ton plugin Gain."),
      output (p, id::output, "Sortie", "Volume final, pour placer la voix dans le mix. Aucun preset n'y touche."),
      cut (p, id::cut, "Coupe-bas", "Retire les grondements sous la voix. Réglé sur ta note grave par « Mode auto » ou « Caler seulement »."),
      gate (p, id::gate, "Gate", "Sous ce seuil, la voix est coupée entre les phrases. C'est le trait blanc au-dessus."),
      depth (p, id::depth, "Profondeur", "De combien la gate baisse le son. -60 dB : silence complet."),
      denoise (p, id::denoise, "Débruitage", "Retire le bruit de fond jusque sous la voix. Trop haut, le timbre devient métallique. Ajoute 21 ms de retard : à 0 pour enregistrer."),
      sib (p, id::sib, "De-ess", "Adoucit les S et les CH, seulement quand ils dépassent : c'est la zone jaune de la courbe. Trop haut, la voix zézaie. À 0, plus rien n'est retiré."),
      sibHz (p, id::sibHz, "Hauteur S", "Le centre de tes sifflantes : le de-esser creuse là, et laisse l'air au-dessus. Souvent 5 à 7 kHz pour une voix grave, 7 à 10 kHz pour une voix aiguë."),
      comp (p, id::comp, "Dosage", "Pose la voix et la garde devant. Deux compresseurs se partagent le travail ; le volume perdu est rendu."),
      attack (p, id::attack, "Attaque", "Courte : voix lisse. Longue : les consonnes claquent davantage."),
      warm (p, id::warm, "Chaleur", "Saturation douce, comme un préampli à lampe. Elle suit le niveau de la voix : chanter fort ne la fait pas déborder."),
      impact (p, id::impact, "Impact", "Remonte les détails et tasse les pointes sur trois bandes : la voix passe devant."),
      bright (p, id::bright, "Brillance", "Éclaire le haut-médium quand il est faible, sans durcir les passages forts."),
      air (p, id::air, "Air", "Ouvre l'extrême aigu. Les S déjà forts ne sont pas touchés."),
      twin (p, id::twin, "Doublage", "Ajoute une copie légèrement désaccordée de chaque côté.")
{
    setLookAndFeel (&look);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &presetBar, &compStage, &toneStage, &cleanStage, &colourStage,
             &levels, &voice, &compView, &tone, &shine, &mix, &fit, &original,
             &input, &output, &cut, &gate, &depth, &denoise, &sib, &sibHz, &comp, &attack, &warm, &impact, &bright, &air, &twin })
        addAndMakeVisible (c);
    const std::pair<const char*, const char*> bands[] { { "Corps", "Chaleur naturelle et poids de la voix." }, { "Boue", "À baisser quand la voix sonne étouffée ou dans une boîte." },
                                                        { "Présence", "Ce qui fait comprendre les mots." }, { "Aigus", "Éclat général, sans le côté dynamique d'Air." } };
    for (size_t b = 0; b < 4; ++b) addAndMakeVisible (*(eq[b] = std::make_unique<Knob> (p, id::eqDb[b], bands[b].first, bands[b].second)));

    mix.setColour (juce::TextButton::buttonColourId, colour::rose);
    mix.setColour (juce::TextButton::textColourOffId, colour::night);
    mix.setTooltip (fr ("Clique, puis lance la lecture dans Logic. Écoute environ 8 secondes de voix et règle tout sauf la Couleur : niveau, nettoyage, de-ess, EQ et compression. Laisse passer une pause pour le bruit de fond."));
    mix.onClick = [this] { listen (Assistant::Goal::mix); };
    fit.setTooltip (fr ("Même écoute, mais règle seulement le niveau, le coupe-bas, la hauteur des S, la gate et le débruitage. À utiliser quand ton preset te plaît déjà."));
    fit.onClick = [this] { listen (Assistant::Goal::fit); };
    original.setButtonText (fr ("Écouter l'original"));
    original.setTooltip (fr ("Compare avec la voix d'origine, au même volume perçu. Ignoré à l'export."));
    original.onClick = [this] { plugin.original = ! plugin.original; tick(); };

    setSize (1060, 666);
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
    setLookAndFeel (nullptr);
}

juce::String Editor::advice() const
{
    if (plugin.assistant.message().isNotEmpty()) return plugin.assistant.message();
    if (plugin.original) return fr ("Tu écoutes la voix d'origine, au même volume.");
    if (plugin.before.seconds() < 2) return fr ("Clique sur Mode auto, puis lance ta voix dans Logic.");
    const auto level = plugin.before.integrated() + plugin.state.getRawParameterValue (id::input)->load();
    if (level < referenceLufs - 4) return fr ("La voix entre trop bas : relance Mode auto, ou cale-la.");
    if (level > referenceLufs + 4) return fr ("La voix entre trop fort : relance Mode auto, ou cale-la.");
    if (plugin.state.getRawParameterValue (id::denoise)->load() > 0.005f && ! plugin.noiseKnown()) return fr ("Relance l'écoute pour que le débruitage apprenne ton bruit de fond.");
    if (averageReduction > 9) return fr ("La compression travaille beaucoup : baisse-la si la voix s'étouffe.");
    return fr ("Niveau idéal. Ajuste à ton goût, ou essaie un preset.");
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
    mix.setButtonText (mixing ? fr ("Arrêter") : "Mode auto");
    fit.setButtonText (running && ! mixing ? fr ("Arrêter") : "Caler seulement");
    mix.setEnabled (! running || mixing);
    fit.setEnabled (! running || ! mixing);
    original.setToggleState (plugin.original, juce::dontSendNotification);
    repaint (bar);
}

void Editor::paint (juce::Graphics& g)
{
    shared::style::drawBackground (g, getLocalBounds().toFloat(), theme);
    // L'emblème : un fond de gorge, et la luette qui pend au milieu.
    juce::Path throat;
    throat.startNewSubPath (0.0f, 0.95f);
    throat.cubicTo (0.0f, -0.18f, 1.0f, -0.18f, 1.0f, 0.95f);
    throat.startNewSubPath (0.5f, 0.12f);
    throat.cubicTo (0.36f, 0.42f, 0.32f, 0.72f, 0.5f, 0.72f);
    throat.cubicTo (0.68f, 0.72f, 0.64f, 0.42f, 0.5f, 0.12f);
    shared::style::drawHeader (g, header.toFloat(), theme, "Luette", fr ("Chaîne voix"), throat);
    shared::style::drawCard (g, bar.toFloat(), theme);
}

void Editor::paintOverChildren (juce::Graphics& g)
{
    g.setColour (colour::paper);
    g.setFont (font (13.0f));
    g.drawFittedText (advice(), adviceArea, juce::Justification::centredLeft, 4, 1.0f);
    if (! plugin.assistant.running()) return;
    const auto track = adviceArea.toFloat().withTop ((float) adviceArea.getBottom() + 3).withHeight (3);
    g.setColour (colour::seam); g.fillRect (track);
    g.setColour (colour::rose); g.fillRect (track.withWidth (track.getWidth() * plugin.assistant.progress()));
}

void Editor::resized()
{
    auto area = getLocalBounds().reduced (20, 0);
    area.removeFromTop (14);
    header = area.removeFromTop (shared::style::headerHeight);
    presetBar.setBounds (header.withSizeKeepingCentre (400, 28));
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
    }
    left.removeFromTop (12);
    place (toneStage, left, tone, { eq[0].get(), eq[1].get(), eq[2].get(), eq[3].get() });

    place (cleanStage, area.removeFromTop ((area.getHeight() - 12) / 2), voice, { &cut, &gate, &depth, &denoise, &sib, &sibHz });
    area.removeFromTop (12);
    place (colourStage, area, shine, { &warm, &impact, &bright, &air, &twin });
}
}
