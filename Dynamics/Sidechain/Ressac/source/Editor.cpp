#include "Editor.h"

namespace ressac
{
using shared::style::font;

static juce::RangedAudioParameter& parameter (Processor& p, const char* name) { return *p.state.getParameter (name); }

static juce::Path curvePath (int curve, juce::Rectangle<float> area, float length, float mix)
{
    juce::Path path;
    const auto steps = juce::jmax (2, (int) area.getWidth());
    for (int i = 0; i <= steps; ++i)
    {
        const auto x = (float) i / (float) steps;
        const auto gain = 1.0f - mix * (1.0f - curveGain (curve, x / length));
        const juce::Point<float> point { area.getX() + x * area.getWidth(), area.getBottom() - gain * area.getHeight() };
        if (i == 0) path.startNewSubPath (point); else path.lineTo (point);
    }
    return path;
}

//==============================================================================
WaveView::WaveView (Processor& p) : processor (p), length (parameter (p, id::length)), mix (parameter (p, id::mix))
{
    setMouseCursor (juce::MouseCursor::UpDownLeftRightResizeCursor);
    setTooltip ("Drag sideways to set the length, up or down to set the mix. Double-click to reset.");
    startTimerHz (30);
}

// Ce que montre la vue : rien de neuf (lecture arrêtée, réglages immobiles), rien à redessiner.
juce::int64 WaveView::state() const
{
    auto key = shared::style::keyOf (processor.playhead.load (std::memory_order_relaxed),
                                     processor.state.getRawParameterValue (id::curve)->load(),
                                     processor.state.getRawParameterValue (id::length)->load(),
                                     processor.state.getRawParameterValue (id::mix)->load());
    for (const auto& s : processor.scope) key = key * 1099511628211LL + (juce::int64) std::hash<float>{} (s.load (std::memory_order_relaxed));
    return key;
}

void WaveView::timerCallback()
{
    if (! isVisible()) return; // l'éditeur n'existe que fenêtre ouverte
    if (const auto now = state(); now != shown) { shown = now; repaint(); }
}

void WaveView::paint (juce::Graphics& g)
{
    screen.paint (g, getLocalBounds(), 0, [&] (juce::Graphics& s) { shared::style::drawScreen (s, getLocalBounds().toFloat(), theme); });
    const auto area = getLocalBounds().toFloat().reduced (12.0f);
    const auto curveIndex = (int) processor.state.getRawParameterValue (id::curve)->load();
    const auto l = processor.state.getRawParameterValue (id::length)->load();
    const auto m = processor.state.getRawParameterValue (id::mix)->load();

    // Le gain de la courbe ne change qu'avec les réglages : calculé une fois par case, pas une fois par case et par image.
    const auto w = area.getWidth() / (float) Processor::scopeSize;
    juce::Path before, after;
    before.preallocateSpace (Processor::scopeSize * 5 * 3); after.preallocateSpace (Processor::scopeSize * 5 * 3);
    if (curveIndex != gainsCurve || ! juce::approximatelyEqual (l, lengthFor) || ! juce::approximatelyEqual (m, mixFor))
    {
        gainsCurve = curveIndex; lengthFor = l; mixFor = m;
        for (int i = 0; i < Processor::scopeSize; ++i)
            gains[(size_t) i] = 1.0f - m * (1.0f - curveGain (curveIndex, (float) i / (float) Processor::scopeSize / l));
    }
    for (int i = 0; i < Processor::scopeSize; ++i)
    {
        const auto peak = juce::jmin (1.0f, processor.scope[(size_t) i].load (std::memory_order_relaxed));
        const auto add = [&] (juce::Path& path, float level)
        { const auto h = level * area.getHeight(); path.addRectangle (area.getX() + (float) i * w, area.getCentreY() - h * 0.5f, w, h); };
        add (before, peak);
        add (after, peak * gains[(size_t) i]);
    }
    g.setColour (theme.seam);
    g.fillPath (before);
    g.setColour (theme.accent.withAlpha (0.45f));
    g.fillPath (after);

    curve.paint (g, getLocalBounds(), shared::style::keyOf (curveIndex, l, m), [&] (juce::Graphics& c)
    {
        shared::style::glow (c, curvePath (curveIndex, area, l, m), theme.accent, 2.5f);
        c.setColour (theme.accent.withAlpha (0.30f));
        c.fillEllipse (juce::Rectangle<float> (20.0f, 20.0f).withCentre ({ area.getX() + l * area.getWidth(), area.getY() }));
        c.setColour (theme.text);
        c.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ area.getX() + l * area.getWidth(), area.getY() }));
    });

    if (const auto phase = processor.playhead.load (std::memory_order_relaxed); phase >= 0.0f)
    {
        g.setColour (theme.text);
        g.drawVerticalLine ((int) (area.getX() + phase * area.getWidth()), area.getY(), area.getBottom());
    }
}

void WaveView::mouseDown (const juce::MouseEvent&)
{
    startLength = length.convertFrom0to1 (length.getValue());
    startMix = mix.convertFrom0to1 (mix.getValue());
    length.beginChangeGesture();
    mix.beginChangeGesture();
}

void WaveView::mouseDrag (const juce::MouseEvent& e)
{
    length.setValueNotifyingHost (length.convertTo0to1 (startLength + (float) e.getDistanceFromDragStartX() / (float) getWidth()));
    mix.setValueNotifyingHost (mix.convertTo0to1 (startMix + (float) e.getDistanceFromDragStartY() / (float) getHeight()));
}

void WaveView::mouseUp (const juce::MouseEvent&)
{
    length.endChangeGesture();
    mix.endChangeGesture();
}

void WaveView::mouseDoubleClick (const juce::MouseEvent&)
{
    for (auto* p : { &length, &mix })
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getDefaultValue());
        p->endChangeGesture();
    }
}

//==============================================================================
CurveGrid::CurveGrid (Processor& p)
    : attachment (parameter (p, id::curve), [this] (float v) { selected = juce::roundToInt (v); repaint(); })
{
    attachment.sendInitialUpdate();
}

juce::Rectangle<float> CurveGrid::cell (int i) const
{
    const auto w = (float) getWidth() / 8.0f, h = (float) getHeight() / 2.0f;
    return juce::Rectangle<float> ((float) (i % 8) * w, (float) (i / 8) * h, w, h).reduced (2.5f);
}

int CurveGrid::cellAt (juce::Point<float> position) const
{
    for (int i = 0; i < (int) curves.size(); ++i)
        if (cell (i).contains (position)) return i;
    return -1;
}

void CurveGrid::paint (juce::Graphics& g)
{
    g.setFont (font (11.0f));
    for (int i = 0; i < (int) curves.size(); ++i)
    {
        auto area = cell (i);
        const auto on = i == selected;
        shared::style::drawScreen (g, area, theme);
        if (on)
        {
            g.setColour (theme.accent.withAlpha (0.18f));
            g.fillRoundedRectangle (area, 5.0f);
            g.setColour (theme.accent);
            g.drawRoundedRectangle (area.reduced (0.75f), 5.0f, 1.5f);
        }
        g.setColour (on ? theme.text : theme.soft);
        area = area.reduced (8.0f, 5.0f);
        g.drawText (juce::String::fromUTF8 (curves[(size_t) i].name), area.removeFromBottom (14.0f), juce::Justification::centred);
        const auto path = curvePath (i, area.reduced (2.0f), 1.0f, 1.0f);
        if (on) shared::style::glow (g, path, theme.accent, 2.0f);
        else g.strokePath (path, juce::PathStrokeType (2.0f));
    }
}

void CurveGrid::mouseDown (const juce::MouseEvent& e)
{
    if (const auto i = cellAt (e.position); i >= 0) attachment.setValueAsCompleteGesture ((float) i);
}

juce::String CurveGrid::getTooltip()
{
    const auto i = cellAt (getMouseXYRelative().toFloat());
    return i >= 0 ? juce::String::fromUTF8 (curves[(size_t) i].name) : juce::String();
}

//==============================================================================
Knob::Knob (Processor& p, const char* name, const juce::String& title) : attachment (p.state, name, slider)
{
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    slider.setTitle (title);
    label.setText (title, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (font (13.0f));
    addAndMakeVisible (slider);
    addAndMakeVisible (label);
}

void Knob::resized()
{
    auto area = getLocalBounds();
    label.setBounds (area.removeFromTop (18));
    slider.setBounds (area);
}

//==============================================================================
Editor::Editor (Processor& p)
    : AudioProcessorEditor (p), state (p.state), presetBar (p.state, factoryPresets (Processor::isMidiVariant)),
      wave (p), grid (p), mix (p, id::mix, "Mix"),
      length (p, id::length, "Length"), attack (p, id::attack, "Attack"), shift (p, id::shift, "Offset"), bandHz (p, id::bandHz, "Cutoff"),
      meters (p.inputPeak, p.outputPeak, theme),
      rateAttachment ([&]() -> juce::AudioProcessorValueTreeState::ComboBoxAttachment
      {
          rate.addItemList (parameter (p, id::rate).getAllValueStrings(), 1);
          return { p.state, id::rate, rate };
      }()),
      bandAttachment (p.state, id::bandOn, band),
      triggerAttachment (parameter (p, id::trigger), [this] (float v) { updateTrigger (v < 0.5f); })
{
    setLookAndFeel (&look);
    setOpaque (true);
    if (! Processor::isMidiVariant) threshold = std::make_unique<Knob> (p, id::threshold, "Threshold");

    for (juce::Component* c : std::initializer_list<juce::Component*> { &presetBar, &wave, &grid, &sync, &external, &rate, &details, &mix, &length, &attack, &meters, &zoom.button })
        zoom.stage.addAndMakeVisible (c);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &band, &shift, &bandHz })
        zoom.stage.addChildComponent (c);
    if (threshold) zoom.stage.addChildComponent (*threshold);
    zoom.stage.draw = [this] (juce::Graphics& g) { draw (g); };
    mix.label.setFont (font (16.0f, true));
    sendLookAndFeelChange();   // les zones de texte des boutons reprennent nos couleurs

    sync.setConnectedEdges (juce::Button::ConnectedOnRight);
    external.setConnectedEdges (juce::Button::ConnectedOnLeft);
    rate.setTitle ("Rate");
    sync.onClick = [this] { triggerAttachment.setValueAsCompleteGesture (0.0f); };
    external.onClick = [this] { triggerAttachment.setValueAsCompleteGesture (1.0f); };
    details.onClick = [this] { showDetails (! details.getToggleState()); };
    band.onStateChange = [this] { bandHz.slider.setEnabled (band.getToggleState()); };
    band.onStateChange();
    triggerAttachment.sendInitialUpdate();
    showDetails ((bool) state.state.getProperty ("details", false));
    zoom.open();
}

void Editor::updateTrigger (bool isSync)
{
    sync.setToggleState (isSync, juce::dontSendNotification);
    external.setToggleState (! isSync, juce::dontSendNotification);
    shift.slider.setEnabled (isSync);
    if (threshold) threshold->slider.setEnabled (! isSync);
}

void Editor::showDetails (bool show)
{
    details.setToggleState (show, juce::dontSendNotification);
    state.state.setProperty ("details", show, nullptr);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &band, &shift, &bandHz }) c->setVisible (show);
    if (threshold) threshold->setVisible (show);
    zoom.reshape (simpleHeight + (show ? detailsHeight : 0));
    arrange();
}

void Editor::paint (juce::Graphics& g) { g.fillAll (theme.night); }

void Editor::draw (juce::Graphics& g)
{
    // Le décor ne bouge jamais : dessiné une fois, puis recopié sous les vues qui se rafraîchissent.
    background.paint (g, zoom.stage.getLocalBounds(), shared::style::keyOf ((int) cards.size()), [this] (juce::Graphics& b)
    {
        shared::style::drawBackground (b, zoom.stage.getLocalBounds().toFloat(), theme);
        // Emblème : le creux, puis la remontée.
        juce::Path tide;
        tide.startNewSubPath (0.0f, 0.1f);
        tide.cubicTo (0.22f, 0.1f, 0.12f, 0.9f, 0.34f, 0.9f);
        tide.cubicTo (0.68f, 0.9f, 0.62f, 0.1f, 1.0f, 0.1f);
        shared::style::drawHeader (b, header.toFloat(), theme, "Ressac",
                                   Processor::isMidiVariant ? juce::String ("MIDI sidechain") : juce::String ("Rhythmic sidechain"), tide, JucePlugin_VersionString);
        for (auto& card : cards) shared::style::drawCard (b, card.toFloat(), theme);
    });
}

void Editor::arrange()
{
    cards.clear();
    auto area = zoom.stage.getLocalBounds().reduced (18, 12);
    const auto card = [&] (int height)
    {
        cards.push_back (area.removeFromTop (height));
        area.removeFromTop (12);
        return cards.back().reduced (12, 10);
    };

    header = area.removeFromTop (shared::style::headerHeight);
    auto top = header.reduced (12, 12);
    top.removeFromLeft (200);
    details.setBounds (top.removeFromRight (84));
    top.removeFromRight (6);
    zoom.button.setBounds (top.removeFromRight (58));
    top.removeFromRight (10);
    presetBar.setBounds (top);
    area.removeFromTop (12);

    auto centre = card (212);
    mix.setBounds (centre.removeFromLeft (168).withTrimmedRight (14));
    wave.setBounds (centre);

    grid.setBounds (card (136));

    auto main = card (104);
    length.setBounds (main.removeFromLeft (100));
    attack.setBounds (main.removeFromLeft (100));
    rate.setBounds (main.removeFromRight (100).withSizeKeepingCentre (100, 32));
    main.removeFromRight (14);
    external.setBounds (main.removeFromRight (80).withSizeKeepingCentre (80, 32));
    sync.setBounds (main.removeFromRight (80).withSizeKeepingCentre (80, 32));

    if (details.getToggleState())
    {
        auto more = card (104);
        shift.setBounds (more.removeFromLeft (100));
        if (threshold) threshold->setBounds (more.removeFromLeft (100));
        bandHz.setBounds (more.removeFromRight (100));
        band.setBounds (more.removeFromRight (190).withSizeKeepingCentre (180, 28));
    }

    meters.setBounds (card (64).reduced (4, 0));
}
}
