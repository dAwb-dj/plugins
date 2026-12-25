#include "Editor.h"

namespace laminoir
{
using shared::style::font;

static juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }

static const std::array<juce::String, numBands>& bandNames()
{
    static const std::array<juce::String, numBands> names { "Low", "Mid", "High" };
    return names;
}

static juce::String hertz (float hz)
{
    return hz < 1000.0f ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000.0f, hz < 10000.0f ? 2 : 1) + " kHz";
}

static float parseHertz (const juce::String& typed)
{
    const auto s = typed.replaceCharacter (',', '.').toLowerCase();
    return s.getFloatValue() * (s.containsChar ('k') ? 1000.0f : 1.0f);
}

static void drawTitle (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> panel, juce::Colour c = theme.text)
{
    g.setColour (c);
    g.setFont (font (15.0f, true));
    g.drawText (text, panel.reduced (12, 10).removeFromTop (18), juce::Justification::centredLeft);
}

//==============================================================================
SpectrumView::SpectrumView (Processor& p)
    : processor (p), splits { Split { *p.state.getParameter (id::lowHz), {} }, Split { *p.state.getParameter (id::highHz), {} } }
{
    for (auto& s : splits)
    {
        s.tag.setFont (font (13.0f, true));
        s.tag.setJustificationType (juce::Justification::centred);
        s.tag.setBorderSize ({ 1, 2, 1, 2 });
        s.tag.setEditable (false, true);
        s.tag.setColour (juce::Label::textColourId, theme.text);
        s.tag.setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        s.tag.addMouseListener (this, false);
        s.tag.onTextChange = [this, &s]
        {
            if (const auto hz = parseHertz (s.tag.getText()); hz > 0.0f)
            {
                s.parameter.beginChangeGesture();
                s.parameter.setValueNotifyingHost (s.parameter.convertTo0to1 (hz));
                s.parameter.endChangeGesture();
            }
            s.hz = 0;
            placeTags();
        };
        addAndMakeVisible (s.tag);
    }
}

float SpectrumView::toX (float hz) const
{
    return (float) getWidth() * std::log (hz / SpectrumAnalyser::lowestHz) / std::log (SpectrumAnalyser::highestHz / SpectrumAnalyser::lowestHz);
}

float SpectrumView::toHz (float x) const
{
    return SpectrumAnalyser::lowestHz * std::pow (SpectrumAnalyser::highestHz / SpectrumAnalyser::lowestHz, x / (float) getWidth());
}

void SpectrumView::placeTags()
{
    for (auto& s : splits)
    {
        const auto hz = s.parameter.convertFrom0to1 (s.parameter.getValue());
        if (! s.tag.isBeingEdited() && ! juce::approximatelyEqual (hz, s.hz))
        {
            s.hz = hz;
            s.tag.setText (hertz (hz), juce::dontSendNotification);
        }
        s.tag.setBounds (juce::Rectangle<int> (62, 22).withCentre ({ juce::roundToInt (toX (hz)), 19 }));
    }
}

void SpectrumView::tick()
{
    const auto rate = processor.getSampleRate() > 0 ? processor.getSampleRate() : 44100.0;
    before.update (processor.inputTrail, rate);
    after.update (processor.outputTrail, rate);
    for (int b = 0; b < numBands; ++b)
    {
        const auto target = processor.meters[(size_t) b].gainDb.load (std::memory_order_relaxed)
                          + processor.state.getRawParameterValue (id::of (b, id::gain))->load();
        gains[(size_t) b] += 0.4f * (target - gains[(size_t) b]);
    }
    placeTags();

    // Lecture arrêtée, spectres retombés : l'image ne change plus, on ne la redessine pas.
    auto key = shared::style::keyOf (splits[0].hz, splits[1].hz, hovered, held);
    for (const auto g : gains) key = key * 1099511628211LL + juce::roundToInt (g * 20.0f);
    for (const auto* a : { &before, &after })
        for (int i = 0; i < SpectrumAnalyser::points; ++i) key = key * 1099511628211LL + juce::roundToInt (juce::jlimit (-84.0f, -14.0f, (*a)[i]) * 8.0f);
    if (key != shown) { shown = key; repaint(); }
}

juce::ColourGradient SpectrumView::bandGradient (float alpha) const
{
    const auto w = (float) getWidth();
    juce::ColourGradient gradient (bandColours[0].withAlpha (alpha), 0, 0, bandColours[2].withAlpha (alpha), w, 0, false);
    for (size_t i = 0; i < splits.size(); ++i)
    {
        // Fondu court autour de chaque séparation.
        const auto at = (double) toX (splits[i].hz) / w;
        gradient.addColour (juce::jlimit (0.001, 0.999, at - 0.018), bandColours[i].withAlpha (alpha));
        gradient.addColour (juce::jlimit (0.001, 0.999, at + 0.018), bandColours[i + 1].withAlpha (alpha));
    }
    return gradient;
}

float SpectrumView::gainAt (float hz) const
{
    // Fondu d'une bande à l'autre, comme le font les filtres.
    const auto low = 1.0f / (1.0f + std::pow (hz / splits[0].hz, 4.0f)), high = 1.0f / (1.0f + std::pow (splits[1].hz / hz, 4.0f));
    const auto db = low * gains[0] + high * gains[2] + juce::jmax (0.0f, 1.0f - low - high) * gains[1];
    return juce::jmap (juce::jlimit (-30.0f, 30.0f, db), -30.0f, 30.0f, plot().getBottom(), plot().getY());
}

void SpectrumView::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const auto stage = plot();
    // Écran, graduations et teinte des bandes : ne changent qu'avec les séparations, donc dessinés une fois.
    grid.paint (g, getLocalBounds(), shared::style::keyOf (splits[0].hz, splits[1].hz), [&] (juce::Graphics& s)
    {
        shared::style::drawScreen (s, area, theme);
        juce::Path frame;
        frame.addRoundedRectangle (area.reduced (1.0f), 5.0f);
        s.reduceClipRegion (frame);
        s.setGradientFill (bandGradient (0.07f));
        s.fillRect (area);

        s.setFont (font (11.0f));
        for (const auto& [hz, name] : { std::pair (50.0f, "50"), { 100.0f, "100" }, { 200.0f, "200" }, { 500.0f, "500" }, { 1000.0f, "1k" },
                                       { 2000.0f, "2k" }, { 5000.0f, "5k" }, { 10000.0f, "10k" } })
        {
            s.setColour (theme.seam.withAlpha (0.35f));
            s.fillRect (toX (hz), stage.getY(), 1.0f, area.getBottom() - stage.getY());
            s.setColour (theme.soft.withAlpha (0.8f));
            s.drawText (name, juce::Rectangle<float> (toX (hz) + 4.0f, area.getBottom() - 17.0f, 40.0f, 14.0f), juce::Justification::centredLeft);
        }
        for (const auto db : { -20, 0, 20 })
        {
            const auto y = juce::jmap ((float) db, -30.0f, 30.0f, stage.getBottom(), stage.getY());
            s.setColour (theme.seam.withAlpha (db == 0 ? 1.0f : 0.35f));
            s.fillRect (0.0f, y, area.getWidth(), 1.0f);
            s.setColour (theme.soft.withAlpha (0.8f));
            s.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (area.getRight() - 32.0f, y - 14.0f, 26.0f, 14.0f), juce::Justification::centredRight);
        }
    });
    juce::Path frame;
    frame.addRoundedRectangle (area.reduced (1.0f), 5.0f);
    g.reduceClipRegion (frame);

    const auto curve = [&] (const SpectrumAnalyser& a)
    {
        juce::Path path;
        for (int i = 0; i < SpectrumAnalyser::points; ++i)
        {
            const juce::Point<float> p { toX (SpectrumAnalyser::frequency (i)),
                                         juce::jmap (juce::jlimit (-84.0f, -14.0f, a[i]), -84.0f, -14.0f, area.getBottom(), stage.getY()) };
            if (i == 0) path.startNewSubPath (p); else path.lineTo (p);
        }
        return path;
    };
    auto filled = curve (after);
    filled.lineTo (area.getBottomRight());
    filled.lineTo (area.getBottomLeft());
    filled.closeSubPath();
    g.setGradientFill (bandGradient (0.26f));
    g.fillPath (filled);
    g.setColour (theme.soft.withAlpha (0.5f));
    g.strokePath (curve (before), juce::PathStrokeType (1.1f));

    const std::array<float, 4> edges { 0.0f, toX (splits[0].hz), toX (splits[1].hz), area.getWidth() };
    const auto active = held >= 0 ? held : hovered;
    for (int i = 0; i < 2; ++i)
    {
        g.setColour (theme.text.withAlpha (i == active ? 0.8f : 0.30f));
        g.fillRect (edges[(size_t) i + 1] - 0.5f, 30.0f, 1.0f, area.getHeight());
    }

    // Gain appliqué en ce moment, et une poignée sur chaque séparation.
    juce::Path gainPath;
    for (float x = 0; x <= area.getWidth(); x += 2.0f)
        if (x <= 0) gainPath.startNewSubPath (x, gainAt (toHz (x))); else gainPath.lineTo (x, gainAt (toHz (x)));
    for (const auto& [width, alpha] : { std::pair { 9.2f, 0.10f }, { 5.7f, 0.22f }, { 2.2f, 1.0f } }) // trait lumineux, en dégradé
    {
        g.setGradientFill (bandGradient (alpha));
        g.strokePath (gainPath, juce::PathStrokeType (width, juce::PathStrokeType::curved));
    }
    for (int i = 0; i < 2; ++i)
    {
        const auto& s = splits[(size_t) i];
        const auto r = i == active ? 8.0f : 6.0f;
        const auto node = juce::Rectangle<float> (2 * r, 2 * r).withCentre ({ edges[(size_t) i + 1], gainAt (s.hz) });
        g.setColour (theme.accent.withAlpha (0.30f));
        g.fillEllipse (node.expanded (5.0f));
        g.setColour (theme.text);
        g.fillEllipse (node);

        const auto tag = s.tag.getBounds().toFloat().reduced (0.5f);
        g.setColour (theme.panel);
        g.fillRoundedRectangle (tag, 5.0f);
        g.setColour (i == active ? theme.accent : theme.seam.brighter (0.3f));
        g.drawRoundedRectangle (tag, 5.0f, 1.0f);
    }

    g.setFont (font (13.0f, true));
    for (size_t b = 0; b < numBands; ++b)
    {
        const auto left = edges[b] + (b > 0 ? 36.0f : 0.0f), right = edges[b + 1] - (b < 2 ? 36.0f : 0.0f);
        g.setColour (bandColours[b]);
        if (right - left > 58.0f) g.drawText (bandNames()[b], juce::Rectangle<float> (left, 8.0f, right - left, 22.0f), juce::Justification::centred);
    }
}

int SpectrumView::splitAt (juce::Point<float> p) const
{
    auto best = -1;
    auto distance = 10.0f;
    for (int i = 0; i < 2; ++i)
    {
        const auto& s = splits[(size_t) i];
        if (s.tag.getBounds().toFloat().contains (p)) return i;
        if (const auto d = std::abs (p.x - toX (s.hz)); d < distance) { distance = d; best = i; }
    }
    return best;
}

void SpectrumView::mouseMove (const juce::MouseEvent& e)
{
    hovered = splitAt (e.getEventRelativeTo (this).position);
    setMouseCursor (hovered < 0 ? juce::MouseCursor::NormalCursor : juce::MouseCursor::LeftRightResizeCursor);
    repaint();
}

void SpectrumView::mouseExit (const juce::MouseEvent&) { hovered = -1; repaint(); }

void SpectrumView::mouseDown (const juce::MouseEvent& e)
{
    held = splitAt (e.getEventRelativeTo (this).position);
    if (held >= 0) splits[(size_t) held].parameter.beginChangeGesture();
}

void SpectrumView::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0 || ! e.mouseWasDraggedSinceMouseDown()) return;
    auto& p = splits[(size_t) held].parameter;
    p.setValueNotifyingHost (p.convertTo0to1 (toHz (e.getEventRelativeTo (this).position.x)));
    placeTags();
    repaint();
}

void SpectrumView::mouseUp (const juce::MouseEvent&)
{
    if (held >= 0) splits[(size_t) held].parameter.endChangeGesture();
    held = -1;
    repaint();
}

//==============================================================================
BandLevel::BandLevel (Processor& p, int b)
    : processor (p), band (b),
      floor (*p.state.getParameter (id::of (b, id::floor))), ceiling (*p.state.getParameter (id::of (b, id::ceiling)))
{
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

void BandLevel::tick()
{
    const auto& m = processor.meters[(size_t) band];
    const auto now = m.levelDb.load (std::memory_order_relaxed);
    level = juce::jmax (now, level - 1.5f);
    result = juce::jmax (now + m.gainDb.load (std::memory_order_relaxed), result - 1.5f);
    // Segments de 2 dB allumés, position du repère (au demi-point) et seuils : sans changement, pas de dessin.
    const auto key = shared::style::keyOf ((int) std::ceil (juce::jlimit (bottomDb - 2.0f, 2.0f, level) / 2.0f),
                                           juce::roundToInt (2.0f * toX (juce::jmax (result, bottomDb - 1.0f))), value (floor), value (ceiling));
    if (key != shown) { shown = key; repaint(); }
}

float BandLevel::toX (float db) const
{
    return juce::jmap (juce::jlimit (bottomDb, 0.0f, db), bottomDb, 0.0f, bar().getX(), bar().getRight());
}

void BandLevel::paint (juce::Graphics& g)
{
    const auto area = bar();
    const auto tint = bandColours[(size_t) band];
    const auto low = value (floor), high = juce::jmax (low, value (ceiling));
    const auto settings = shared::style::keyOf (low, high);

    // Écran et zones traitées (à gauche ce qui est remonté, à droite ce qui est écrasé) : ne bougent qu'avec les seuils.
    back.paint (g, getLocalBounds(), settings, [&] (juce::Graphics& s)
    {
        shared::style::drawScreen (s, getLocalBounds().toFloat(), theme);
        s.setColour (tint.withAlpha (0.10f));
        s.fillRect (area.withRight (toX (low)).expanded (0.0f, 3.0f));
        s.fillRect (area.withLeft (toX (high)).expanded (0.0f, 3.0f));
    });

    // Segments de 2 dB : la rangée allumée et la rangée éteinte sont dessinées une fois, puis découpées au niveau.
    const auto segments = [&] (bool on) { return [&, on] (juce::Graphics& s)
    {
        for (auto db = bottomDb; db < 0.0f; db += 2.0f)
        {
            s.setColour (on ? tint.withMultipliedBrightness (0.75f + 0.25f * (db - bottomDb) / -bottomDb) : theme.seam.withAlpha (0.55f));
            s.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (toX (db), area.getY(), toX (db + 2.0f) - 1.5f, area.getBottom()), 1.5f);
        }
    }; };
    // Premier segment éteint : celui dont le bas n'est pas sous le niveau.
    auto split = bottomDb;
    while (split < 0.0f && level > split) split += 2.0f;
    const auto edge = (int) std::floor (toX (split) - 0.75f); // au milieu du jour entre deux segments
    {
        juce::Graphics::ScopedSaveState keep (g);
        if (g.reduceClipRegion (getLocalBounds().withRight (edge))) lit.paint (g, getLocalBounds(), 0, segments (true));
    }
    {
        juce::Graphics::ScopedSaveState keep (g);
        if (g.reduceClipRegion (getLocalBounds().withLeft (edge))) unlit.paint (g, getLocalBounds(), 0, segments (false));
    }
    if (result > bottomDb)
    {
        juce::Path mark;
        mark.startNewSubPath (toX (result), area.getY() - 2.0f);
        mark.lineTo (toX (result), area.getBottom() + 2.0f);
        shared::style::glow (g, mark, theme.text, 2.0f);
    }

    // Poignées des seuils et légende, par-dessus : elles aussi ne bougent qu'avec les seuils.
    front.paint (g, getLocalBounds(), settings, [&] (juce::Graphics& s)
    {
        for (const auto db : { low, high })
        {
            const auto x = toX (db), y = area.getBottom() + 3.0f;
            juce::Path handle;
            handle.addTriangle (x, y - 2.0f, x - 5.0f, y + 6.0f, x + 5.0f, y + 6.0f);
            s.setColour (theme.text);
            s.fillRect (x - 0.5f, area.getY() - 4.0f, 1.0f, area.getHeight() + 6.0f);
            s.fillPath (handle);
        }
        s.setFont (font (11.5f));
        s.setColour (theme.soft);
        const auto caption = getLocalBounds().toFloat().removeFromBottom (20.0f).withTrimmedBottom (4.0f).reduced (12.0f, 0.0f);
        s.drawText ("Floor " + juce::String (low, 1) + " dB", caption, juce::Justification::centredLeft);
        s.drawText ("Ceiling " + juce::String (high, 1) + " dB", caption, juce::Justification::centredRight);
    });
}

void BandLevel::mouseDown (const juce::MouseEvent& e)
{
    const auto middle = (toX (value (floor)) + toX (juce::jmax (value (floor), value (ceiling)))) * 0.5f;
    held = e.position.x < middle ? &floor : &ceiling;
    held->beginChangeGesture();
}

void BandLevel::mouseDrag (const juce::MouseEvent& e)
{
    if (held == nullptr || ! e.mouseWasDraggedSinceMouseDown()) return;
    const auto db = juce::jlimit (bottomDb, 0.0f, juce::jmap (e.position.x, bar().getX(), bar().getRight(), bottomDb, 0.0f));
    held->setValueNotifyingHost (held->convertTo0to1 (held == &floor ? juce::jmin (db, value (ceiling)) : juce::jmax (db, value (floor))));
    repaint();
}

void BandLevel::mouseUp (const juce::MouseEvent&)
{
    if (held != nullptr) held->endChangeGesture();
    held = nullptr;
}

void BandLevel::mouseDoubleClick (const juce::MouseEvent&)
{
    for (auto* p : { &floor, &ceiling })
    {
        // Le second clic a déjà ouvert un geste sur le seuil tenu ; mouseUp le refermera.
        if (p != held) p->beginChangeGesture();
        p->setValueNotifyingHost (p->getDefaultValue());
        if (p != held) p->endChangeGesture();
    }
}

//==============================================================================
Knob::Knob (Processor& p, const juce::String& name, const char* title, const char* help) : attachment (p.state, name, slider)
{
    slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 18);
    slider.setTooltip (fr (help));
    slider.setTitle (fr (title));
    const auto* parameter = p.state.getParameter (name);
    slider.setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
    label.setText (fr (title), juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (font (12.0f));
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

//==============================================================================
BandStage::BandStage (Processor& p, int b)
    : processor (p), band (b), look (makeTheme (bandColours[(size_t) b])), level (p, b),
      up (p, id::of (b, id::up), "Upward", "Lifts what falls below the floor up toward it: details, tails, breaths."),
      down (p, id::of (b, id::down), "Downward", "Holds back what goes over the ceiling, then makes up the lost level."),
      gain (p, id::of (b, id::gain), "Gain", "Band level after compression.")
{
    setLookAndFeel (&look);
    solo.setTooltip ("Hear this band on its own. Not saved with the project.");
    solo.setClickingTogglesState (true);
    solo.setToggleState (p.solo[(size_t) b].load(), juce::dontSendNotification);
    solo.onClick = [this] { processor.solo[(size_t) band].store (solo.getToggleState()); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &solo, &level, &up, &down, &gain }) addAndMakeVisible (c);
}

void BandStage::paint (juce::Graphics& g)
{
    card.paint (g, getLocalBounds(), 0, [this] (juce::Graphics& c)
    {
        shared::style::drawCard (c, getLocalBounds().toFloat(), theme);
        drawTitle (c, bandNames()[(size_t) band], getLocalBounds(), bandColours[(size_t) band]);
    });
}

void BandStage::resized()
{
    auto area = getLocalBounds().reduced (10, 8);
    solo.setBounds (area.removeFromTop (22).removeFromRight (50));
    area.removeFromTop (8);
    auto knobs = area.removeFromBottom (84);
    area.removeFromBottom (8);
    level.setBounds (area);
    const auto w = knobs.getWidth() / 3;
    for (auto* knob : { &up, &down, &gain }) knob->setBounds (knobs.removeFromLeft (w));
}

//==============================================================================
void PeakMeters::tick()
{
    const auto input = processor.state.getRawParameterValue (id::input)->load();
    const std::array<float, 2> now { juce::Decibels::gainToDecibels (processor.inputPeak.exchange (0.0f)) + input,
                                     juce::Decibels::gainToDecibels (processor.outputPeak.exchange (0.0f)) };
    for (size_t i = 0; i < 2; ++i)
    {
        shown[i] = juce::jmax (now[i], shown[i] - 1.2f);
        // La valeur écrite reste deux secondes sur la dernière crête, le temps de la lire.
        if (now[i] >= held[i] || ++wait[i] > 60) { held[i] = shown[i]; wait[i] = 0; }
    }
    // Segments d'un dB et valeur affichée au dixième : sans changement, pas de dessin.
    auto key = 0LL;
    for (size_t i = 0; i < 2; ++i)
        key = key * 1000003LL + (juce::int64) std::ceil (juce::jlimit (low - 1.0f, high + 1.0f, shown[i])) * 4099 + juce::roundToInt (juce::jmax (-100.0f, held[i]) * 10.0f);
    if (key != drawn) { drawn = key; repaint(); }
}

void PeakMeters::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    constexpr float left = 52.0f, right = 66.0f, height = 14.0f;
    const auto toX = [&] (float db) { return juce::jmap (db, low, high, left, area.getRight() - right); };
    const juce::String names[] { "In", "Out" };
    for (size_t i = 0; i < 2; ++i)
    {
        const juce::Rectangle<float> row (0.0f, 2.0f + (float) i * (height + 9.0f), area.getWidth(), height);
        g.setFont (font (12.0f));
        g.setColour (theme.soft);
        g.drawText (names[i], row, juce::Justification::centredLeft);
        // Segments d'un dB, rouges au-delà de 0 dB : la piste peut saturer.
        for (auto db = low; db < high; db += 1.0f)
        {
            const auto tint = db >= 0.0f ? bandColours[0] : theme.accent.withMultipliedBrightness (0.75f + 0.25f * (db - low) / -low);
            g.setColour (shown[i] > db ? tint : theme.seam.withAlpha (0.55f));
            g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (toX (db), row.getY(), toX (db + 1.0f) - 2.0f, row.getBottom()), 1.5f);
        }
        g.setColour (held[i] > 0.0f ? bandColours[0] : theme.text);
        g.setFont (font (12.5f, true));
        g.drawText (held[i] < -90.0f ? juce::String ("-") : juce::String (held[i], 1) + " dB", row, juce::Justification::centredRight);
    }
    g.setColour (theme.text);
    g.fillRect (toX (0.0f) - 2.0f, 0.0f, 1.5f, 2.0f * height + 13.0f);
}

//==============================================================================
Editor::Editor (Processor& p)
    : AudioProcessorEditor (p), spectrum (p), presetBar (p.state, presets), meters (p),
      depth (p, id::depth, "Depth", "Amount of the whole effect. At 0, the original dynamics are untouched."),
      time (p, id::time, "Time", "Below 100 %: snappier. Above: smoother."),
      drive (p, id::drive, "Drive", "Soft saturation after the three bands: rounds off the peaks the compression brings up and makes the sound denser. The louder you feed it, the more it works."),
      input (p, id::input, "Input", "Level going into the compressor."),
      output (p, id::output, "Output", "Final level. Turn it down if the output meter gets close to 0 dB.")
{
    setLookAndFeel (&look);
    setOpaque (true);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &spectrum, &presetBar, &meters, &depth, &time, &drive, &input, &output, &zoom.button }) zoom.stage.addAndMakeVisible (c);
    for (int b = 0; b < numBands; ++b) zoom.stage.addAndMakeVisible (*(stages[(size_t) b] = std::make_unique<BandStage> (p, b)));
    zoom.stage.draw = [this] (juce::Graphics& g) { draw (g); };
    arrange();
    zoom.open();
    startTimerHz (30);
}

void Editor::tick()
{
    spectrum.tick();
    meters.tick();
    for (auto& s : stages) s->tick();
}

void Editor::paint (juce::Graphics& g) { g.fillAll (theme.night); }

void Editor::draw (juce::Graphics& g)
{
    // Le décor ne bouge jamais : dessiné une fois, puis recopié sous les vues qui se rafraîchissent.
    background.paint (g, zoom.stage.getLocalBounds(), shared::style::keyOf (press.getWidth(), split.getWidth()), [this] (juce::Graphics& b)
    {
        shared::style::drawBackground (b, zoom.stage.getLocalBounds().toFloat(), theme);
        // Emblème : trois bandes pressées entre deux rouleaux.
        juce::Path rolls;
        rolls.addLineSegment ({ 0.0f, 0.0f, 1.0f, 0.0f }, 0.01f);
        rolls.addLineSegment ({ 0.0f, 1.0f, 1.0f, 1.0f }, 0.01f);
        for (const auto& [x, reach] : { std::pair { 0.15f, 0.26f }, { 0.5f, 0.16f }, { 0.85f, 0.26f } })
            rolls.addLineSegment ({ x, 0.5f - reach, x, 0.5f + reach }, 0.01f);
        shared::style::drawHeader (b, header.toFloat(), theme, "Laminoir", "Multiband compressor", rolls, JucePlugin_VersionString);
        for (const auto& panel : { press, split, bar }) shared::style::drawCard (b, panel.toFloat(), theme);
        drawTitle (b, "Compression", press);
        drawTitle (b, "Frequency bands", split);
    });
}

void Editor::arrange()
{
    auto area = zoom.stage.getLocalBounds().reduced (20, 0);
    area.removeFromTop (12);
    header = area.removeFromTop (shared::style::headerHeight);
    presetBar.setBounds (header.withSizeKeepingCentre (400, 28));
    zoom.button.setBounds (header.withTrimmedRight (14).removeFromRight (58).withSizeKeepingCentre (58, 28));
    area.removeFromTop (12);

    constexpr int gap = 12;
    bar = area.removeFromBottom (102).withTrimmedBottom (14);
    area.removeFromBottom (gap);
    auto inner = bar.reduced (12, 0);
    input.setBounds (inner.removeFromLeft (72).withSizeKeepingCentre (72, 80));
    output.setBounds (inner.removeFromRight (72).withSizeKeepingCentre (72, 80));
    meters.setBounds (inner.withSizeKeepingCentre (inner.getWidth() - 48, 42));

    auto strip = area.removeFromBottom (204);
    area.removeFromBottom (gap);
    const auto w = (strip.getWidth() - gap * (numBands - 1)) / numBands;
    for (auto& s : stages)
    {
        s->setBounds (strip.removeFromLeft (w));
        strip.removeFromLeft (gap);
    }

    press = area.removeFromLeft (w - 60);
    area.removeFromLeft (gap);
    split = area;
    auto knobs = press.reduced (12, 10).withTrimmedTop (26);
    depth.setBounds (knobs.removeFromLeft (158).withSizeKeepingCentre (158, 176));
    time.setBounds (knobs.removeFromTop (knobs.getHeight() / 2).withSizeKeepingCentre (knobs.getWidth(), 92));
    drive.setBounds (knobs.withSizeKeepingCentre (knobs.getWidth(), 92));
    spectrum.setBounds (split.reduced (10, 10).withTrimmedTop (26));
}
}
