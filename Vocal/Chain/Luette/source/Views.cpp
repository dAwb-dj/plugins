#include "Views.h"

namespace luette
{
static void drawStage (juce::Graphics& g, juce::Rectangle<float> area) { shared::style::drawScreen (g, area, theme); }

//==============================================================================
ToneView::ToneView (Processor& p) : processor (p), work ((size_t) size * 2) { spectrum.fill (-100.0f); }

void ToneView::tick (float sibReduction)
{
    sib = juce::jmax (sibReduction, sib * 0.8f);
    const auto end = processor.scopeAt.load (std::memory_order_acquire);
    for (int i = 0; i < size; ++i)
    {
        const auto at = (size_t) ((end - size + i + Processor::scopeSize) % Processor::scopeSize);
        work[(size_t) i] = 0.5f * (processor.scope[0][at].load (std::memory_order_relaxed) + processor.scope[1][at].load (std::memory_order_relaxed));
    }
    std::fill (work.begin() + size, work.end(), 0.0f);
    window.multiplyWithWindowingTable (work.data(), (size_t) size);
    fft.performFrequencyOnlyForwardTransform (work.data(), true);

    const auto rate = juce::jmax (8000.0, processor.getSampleRate());
    const auto points = (int) spectrum.size();
    for (int i = 0; i < points; ++i)
    {
        const auto hz = [&] (float t) { return lowest * std::pow (octaves, t / (float) (points - 1)); };
        const auto bin = [&] (float f) { return juce::jlimit (1, size / 2 - 1, (int) std::lround (f * size / rate)); };
        auto peak = 0.0f;
        for (int b = bin (hz ((float) i - 0.5f)); b <= bin (hz ((float) i + 0.5f)); ++b) peak = juce::jmax (peak, work[(size_t) b]);
        const auto db = shared::toDb (peak * 4.0f / (float) size) + 4.5f * std::log2 (hz ((float) i) / 1000.0f);
        auto& s = spectrum[(size_t) i];
        s = db > s ? db + 0.4f * (s - db) : db + 0.9f * (s - db);
    }
    repaint();
}

float ToneView::curveDb (float hz) const
{
    auto db = value (id::cleanOn) > 0.5f ? cutResponseDb (rate(), value (id::cut), hz) : 0.0;
    if (value (id::toneOn) > 0.5f)
        for (int b = 0; b < 4; ++b) db += Biquad::responseDb (eqCoefs (b, rate(), value (id::eqHz[b]), value (id::eqDb[b])), rate(), hz);
    return (float) db;
}

int ToneView::nearest (juce::Point<float> p) const
{
    auto best = -1; auto distance = 26.0f;
    for (int b = 0; b < nodes; ++b) if (const auto d = node (b).getDistanceFrom (p); d < distance) { best = b; distance = d; }
    return best;
}

void ToneView::paint (juce::Graphics& g)
{
    static const juce::String names[] { "Corps", "Boue", fr ("Présence"), "Aigus", "De-ess" };
    const auto area = getLocalBounds().toFloat();
    drawStage (g, area);
    const auto on = value (id::toneOn) > 0.5f;

    g.setFont (font (11.0f));
    for (const auto& [hz, text] : { std::pair { 100.0f, "100" }, { 200.0f, "200" }, { 500.0f, "500" }, { 1000.0f, "1k" }, { 2000.0f, "2k" }, { 5000.0f, "5k" }, { 10000.0f, "10k" } })
    {
        g.setColour (colour::panel);
        g.fillRect (toX (hz), 0.0f, 1.0f, area.getHeight());
        g.setColour (colour::mauve.withAlpha (0.7f));
        g.drawText (text, juce::Rectangle<float> (toX (hz) + 4, area.getBottom() - 16, 40, 14), juce::Justification::centredLeft);
    }
    for (const auto db : { -10.0f, 0.0f, 10.0f })
    {
        g.setColour (juce::exactlyEqual (db, 0.0f) ? colour::seam : colour::panel);
        g.fillRect (0.0f, toY (db), area.getWidth(), 1.0f);
        g.setColour (colour::mauve.withAlpha (0.7f));
        g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), juce::Rectangle<float> (area.getRight() - 28, toY (db) - 14, 24, 14), juce::Justification::centredRight);
    }

    juce::Path fill;
    fill.startNewSubPath (0, area.getBottom());
    for (size_t i = 0; i < spectrum.size(); ++i)
        fill.lineTo (area.getWidth() * (float) i / (float) (spectrum.size() - 1), juce::jmap (juce::jlimit (-84.0f, -6.0f, spectrum[i]), -84.0f, -6.0f, area.getBottom(), 8.0f));
    fill.lineTo (area.getBottomRight());
    fill.closeSubPath();
    g.setColour (colour::mauve.withAlpha (0.22f));
    g.fillPath (fill);

    const auto cutting = value (id::cleanOn) > 0.5f;
    const auto share = value (id::sib), sibHz = value (id::sibHz);
    const auto now = DeEsser::response (rate(), sibHz, sib), most = DeEsser::response (rate(), sibHz, DeEsser::depth (share));
    juce::Path curve, removed, limit;
    std::vector<juce::Point<float>> under;
    auto digging = false;
    for (float x = 0; x <= area.getWidth(); x += 2)
    {
        const auto hz = toHz (x), db = curveDb (hz);
        const auto add = [&] (juce::Path& p, float v, bool first) { const juce::Point<float> at { x, juce::jlimit (-4.0f, area.getBottom() + 4, toY (v)) }; if (first) p.startNewSubPath (at); else p.lineTo (at); };
        add (curve, db, x <= 0); add (removed, db, x <= 0);
        under.push_back ({ x, juce::jlimit (-4.0f, area.getBottom() + 4, toY (db + (float) Biquad::responseDb (now, rate(), hz))) });
        if (const auto loss = (float) Biquad::responseDb (most, rate(), hz); loss < -0.15f) { add (limit, db + loss, ! digging); digging = true; }
    }
    for (auto p = under.rbegin(); p != under.rend(); ++p) removed.lineTo (*p);
    removed.closeSubPath();
    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (getLocalBounds());
        // Le trait fin : jusqu'où le de-esser peut creuser. La zone pleine : ce qu'il creuse en ce moment.
        if (cutting) { g.setColour (colour::honey.withAlpha (0.45f)); g.strokePath (limit, juce::PathStrokeType (1.2f)); }
        if (sib > 0.1f) { g.setColour (colour::honey.withAlpha (0.55f)); g.fillPath (removed); }
        glow (g, curve, on ? colour::rose : colour::mauve, 2.0f);
    }

    const auto active = held >= 0 ? held : hovered;
    for (int b = 0; b < nodes; ++b)
    {
        const auto isSib = b == sibNode, live = isSib ? cutting : on;
        const auto p = node (b);
        const auto r = b == active ? 8.0f : 6.0f;
        g.setColour ((isSib ? colour::honey : colour::rose).withAlpha (live ? 0.30f : 0.0f));
        g.fillEllipse (juce::Rectangle<float> (2 * r + 10, 2 * r + 10).withCentre (p));
        g.setColour (! live ? colour::seam : isSib ? colour::honey : colour::paper);
        g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (p));
        const auto hz = value (hzOf (b)), dose = value (doseOf (b));
        const auto amount = isSib ? juce::String (juce::roundToInt (100 * dose)) + " %" : (dose > 0.05f ? "+" : "") + juce::String (dose, 1) + " dB";
        const auto text = b != active ? names[b] : names[b] + "  " + (hz < 1000 ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000, 1) + " kHz") + "  " + amount;
        g.setColour (b == active ? colour::paper : isSib ? colour::honey : colour::mauve);
        g.setFont (font (12.0f));
        // Le nom se met du côté opposé à la courbe.
        const auto above = (! isSib && dose >= 0 && p.y > 34.0f) || p.y > area.getBottom() - 46;
        const auto x = juce::jlimit (-60.0f, area.getRight() - 120.0f, p.x - 90.0f);
        g.drawText (text, juce::Rectangle<float> (x, above ? p.y - 27 : p.y + 12, 180, 15), juce::Justification::centred);
    }
}

void ToneView::mouseMove (const juce::MouseEvent& e)
{
    hovered = nearest (e.position);
    setMouseCursor (hovered >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}
void ToneView::mouseDown (const juce::MouseEvent& e)
{
    held = nearest (e.position);
    if (held < 0) return;
    processor.state.getParameter (hzOf (held))->beginChangeGesture();
    processor.state.getParameter (doseOf (held))->beginChangeGesture();
}
void ToneView::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0 || e.getDistanceFromDragStart() < 2) return;
    const auto set = [this] (const char* name, float v) { auto* p = processor.state.getParameter (name); p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().getRange().clipValue (v))); };
    set (hzOf (held), toHz (e.position.x));
    const auto db = toDb (e.position.y);
    set (doseOf (held), held == sibNode ? (curveDb (value (id::sibHz)) - db) / DeEsser::depth (1) : std::abs (db) < 0.25f ? 0.0f : db);
}
void ToneView::mouseUp (const juce::MouseEvent&)
{
    if (held < 0) return;
    processor.state.getParameter (hzOf (held))->endChangeGesture();
    processor.state.getParameter (doseOf (held))->endChangeGesture();
    held = -1;
}
void ToneView::mouseDoubleClick (const juce::MouseEvent& e)
{
    // Le second clic a déjà ouvert un geste sur ce point ; mouseUp le refermera.
    const auto b = held >= 0 ? held : nearest (e.position);
    if (b < 0) return;
    auto* hz = processor.state.getParameter (hzOf (b));
    auto* db = processor.state.getParameter (doseOf (b));
    hz->setValueNotifyingHost (hz->getDefaultValue());
    db->setValueNotifyingHost (b == sibNode ? db->getDefaultValue() : db->convertTo0to1 (0.0f));
}

//==============================================================================
void VoiceView::push (float before, float after)
{
    history[head] = { shared::toDb (before), shared::toDb (after) };
    head = (head + 1) % history.size();
    repaint();
}

void VoiceView::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    drawStage (g, area);
    const auto inner = area.reduced (5, 6);
    const auto y = [&] (float db) { return juce::jmap (juce::jlimit (floorDb, 0.0f, db), floorDb, 0.0f, inner.getBottom(), inner.getY()); };
    const auto width = inner.getWidth() / (float) history.size();
    for (size_t i = 0; i < history.size(); ++i)
    {
        const auto& h = history[(head + i) % history.size()];
        const auto bar = [&] (float db, juce::Colour c)
        {
            const auto top = y (db);
            g.setColour (c);
            g.fillRect (inner.getX() + width * (float) i, top, width - 1, juce::jmax (1.0f, inner.getBottom() - top));
        };
        bar (h.before, colour::seam);
        bar (h.after, colour::rose);
    }
    const auto threshold = processor.state.getRawParameterValue (id::gate)->load();
    if (threshold > Gate::off + 0.6f && processor.state.getRawParameterValue (id::cleanOn)->load() > 0.5f)
    {
        g.setColour (colour::paper);
        g.fillRect (area.getX(), y (threshold), area.getWidth(), 1.0f);
    }
}

//==============================================================================
void ReductionView::push (float db)
{
    // L'aiguille part vite et revient doucement, comme un vrai cadran.
    needle += (db > needle ? 0.5f : 0.14f) * (db - needle);
    peak = juce::jmax (db, peak * 0.96f);
    repaint();
}

void ReductionView::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    drawStage (g, area);
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (getLocalBounds().reduced (1));

    // Le pivot est sous le cadre : seul l'arc utile se voit.
    const auto pivot = juce::Point<float> (area.getCentreX(), area.getBottom() + area.getHeight() * 0.34f);
    const auto radius = area.getHeight() * 0.98f;
    const auto spread = juce::jmin (0.95f, std::asin (juce::jmin (1.0f, (area.getWidth() * 0.5f - 26) / radius)));
    // Les premiers dB prennent le plus de place : c'est là que tout se joue.
    const auto angle = [&] (float db) { return spread - 2 * spread * std::pow (juce::jlimit (0.0f, depthDb, db) / depthDb, 0.7f); };

    g.setGradientFill (juce::ColourGradient (colour::rose.withAlpha (0.20f), pivot, colour::rose.withAlpha (0.0f), pivot.translated (0, -radius * 1.1f), true));
    g.fillRect (area);

    juce::Path arc;
    arc.addCentredArc (pivot.x, pivot.y, radius, radius, 0, -spread, spread, true);
    g.setColour (colour::mauve);
    g.strokePath (arc, juce::PathStrokeType (1.2f));
    if (needle > 0.05f)
    {
        juce::Path worked;
        worked.addCentredArc (pivot.x, pivot.y, radius, radius, 0, angle (needle), spread, true);
        glow (g, worked, colour::rose, 2.4f);
    }
    g.setFont (font (11.0f));
    for (int db = 0; db <= 20; ++db)
    {
        const auto numbered = db == 0 || db == 3 || db == 6 || db == 10 || db == 20;
        if (! numbered && (db > 10 && db % 5 != 0)) continue;
        const auto a = angle ((float) db);
        g.setColour (numbered ? colour::paper : colour::mauve.withAlpha (0.6f));
        g.drawLine ({ pivot.getPointOnCircumference (radius, a), pivot.getPointOnCircumference (radius + (numbered ? 7.0f : 4.0f), a) }, numbered ? 1.5f : 1.0f);
        if (numbered) g.drawText (juce::String (db), juce::Rectangle<float> (26, 13).withCentre (pivot.getPointOnCircumference (radius + 15, a)), juce::Justification::centred);
    }
    juce::Path hand;
    hand.startNewSubPath (pivot.getPointOnCircumference (radius * 0.42f, angle (needle)));
    hand.lineTo (pivot.getPointOnCircumference (radius * 0.97f, angle (needle)));
    glow (g, hand, colour::paper, 1.8f);

    g.setColour (colour::honey);
    g.setFont (font (13.0f, true));
    g.drawText ((peak < 0.05f ? "0.0" : "-" + juce::String (peak, 1)) + " dB", area.reduced (10, 7), juce::Justification::bottomRight);
    g.setColour (colour::mauve);
    g.setFont (font (11.0f));
    g.drawText (fr ("Réduction"), area.reduced (10, 7), juce::Justification::bottomLeft);
}

//==============================================================================
void ShineView::tick()
{
    for (size_t b = 0; b < 5; ++b) shown[b] += 0.4f * (processor.bandsDb[b].load (std::memory_order_relaxed) - shown[b]);
    repaint();
}

void ShineView::paint (juce::Graphics& g)
{
    static const juce::String names[] { "Grave", fr ("Médium"), "Aigu", "Brillance", "Air" };
    const auto area = getLocalBounds().toFloat();
    drawStage (g, area);
    const auto stage = area.withTrimmedBottom (20).reduced (10, 8);
    const auto zero = stage.getY() + stage.getHeight() * 0.62f;
    const auto y = [&] (float db) { return db > 0 ? juce::jmap (juce::jmin (db, rangeDb), 0.0f, rangeDb, zero, stage.getY()) : juce::jmap (juce::jmax (db, -rangeDb), -rangeDb, 0.0f, stage.getBottom(), zero); };
    const auto cell = stage.getWidth() / 5;
    g.setFont (font (11.5f));
    for (size_t b = 0; b < 5; ++b)
    {
        const auto box = stage.withX (stage.getX() + cell * (float) b).withWidth (cell);
        const auto tip = y (shown[b]);
        g.setColour (b < 3 ? colour::rose : colour::honey);
        g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (box.getX() + 8, juce::jmin (tip, zero), box.getRight() - 8, juce::jmax (tip, zero) + 1), 2);
        g.setColour (colour::mauve);
        g.drawText (names[b], box.withTop (area.getBottom() - 20).withHeight (16), juce::Justification::centred);
    }
    g.setColour (colour::seam);
    g.fillRect (stage.getX(), zero, stage.getWidth(), 1.0f);
}

//==============================================================================
void LevelView::tick()
{
    const auto value = [this] (const char* name) { return processor.state.getRawParameterValue (name)->load(); };
    const auto in = processor.before.momentary();
    const float now[] { in > silence ? in + value (id::input) : silence, processor.after.momentary() };
    for (size_t i = 0; i < 2; ++i) shown[i] = juce::jmax (now[i], shown[i] - 1.2f);
    repaint();
}

void LevelView::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const auto left = 46.0f, height = 14.0f;
    const auto toX = [&] (float v) { return juce::jmap (juce::jlimit (low, high, v), low, high, left, area.getRight()); };
    const auto zone = juce::Range<float> (referenceLufs - 4, referenceLufs + 4);
    g.setFont (font (12.0f));
    const juce::String names[] { fr ("Entrée"), "Sortie" };
    for (size_t i = 0; i < 2; ++i)
    {
        const juce::Rectangle<float> bar (left, 2 + (float) i * (height + 9), area.getWidth() - left, height);
        g.setColour (colour::mauve);
        g.drawText (names[i], bar.withX (0).withWidth (left), juce::Justification::centredLeft);
        // Segments, comme sur une console : chacun vaut un dB.
        const auto steps = (int) (high - low);
        const auto hot = shown[i] > zone.getEnd() + 2;
        for (int n = 0; n < steps; ++n)
        {
            const auto at = low + (float) n;
            const auto lit = shown[i] > at;
            const auto c = at >= zone.getEnd() + 2 ? colour::honey : colour::rose;
            g.setColour (lit ? c.withMultipliedBrightness (hot ? 1.0f : 0.75f + 0.25f * (float) n / (float) steps) : colour::seam.withAlpha (0.55f));
            g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (toX (at), bar.getY(), toX (at + 1) - 2, bar.getBottom()), 1.5f);
        }
        if (i > 0) continue;
        g.setColour (colour::paper);
        for (const auto v : { zone.getStart(), zone.getEnd() }) g.fillRect (toX (v) - 2, bar.getY() - 3, 2.0f, bar.getHeight() + 6);
    }
}
}
