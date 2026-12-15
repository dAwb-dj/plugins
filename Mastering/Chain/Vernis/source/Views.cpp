#include "Views.h"

namespace vernis
{
//==============================================================================
EqView::EqView (Processor& p) : processor (p), work ((size_t) size * 2) { spectrum.fill (-100.0f); }

void EqView::tick()
{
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
        const auto hz = [&] (float t) { return 20.0f * std::pow (1000.0f, t / (float) (points - 1)); };
        const auto bin = [&] (float f) { return juce::jlimit (1, size / 2 - 1, (int) std::lround (f * size / rate)); };
        auto peak = 0.0f;
        for (int b = bin (hz ((float) i - 0.5f)); b <= bin (hz ((float) i + 0.5f)); ++b) peak = juce::jmax (peak, work[(size_t) b]);
        // Pente de 4,5 dB par octave : un mix équilibré paraît à peu près plat.
        const auto db = vernis::toDb (peak * 4.0f / (float) size) + 4.5f * std::log2 (hz ((float) i) / 1000.0f);
        auto& s = spectrum[(size_t) i];
        s = db > s ? db + 0.4f * (s - db) : db + 0.88f * (s - db);
    }
    repaint();
}

int EqView::nearest (juce::Point<float> p) const
{
    auto best = -1; auto distance = 26.0f;
    for (int b = 0; b < 4; ++b) if (const auto d = node (b).getDistanceFrom (p); d < distance) { best = b; distance = d; }
    return best;
}

void EqView::paint (juce::Graphics& g)
{
    const auto& colour = paletteOf (*this);
    static const juce::String names[] { "Low", "Mud", "Presence", "Air" };
    const auto area = getLocalBounds().toFloat();
    shared::style::drawScreen (g, area, colour.theme);
    const auto on = value (id::eqOn) > 0.5f;

    g.setFont (font (11.0f));
    for (const auto& [hz, text] : { std::pair { 50.0f, "50" }, { 100.0f, "100" }, { 200.0f, "200" }, { 500.0f, "500" }, { 1000.0f, "1k" }, { 2000.0f, "2k" }, { 5000.0f, "5k" }, { 10000.0f, "10k" } })
    {
        g.setColour (colour.panel);
        g.fillRect (toX (hz), 0.0f, 1.0f, area.getHeight());
        g.setColour (colour.moss.withAlpha (0.7f));
        g.drawText (text, juce::Rectangle<float> (toX (hz) + 4, area.getBottom() - 16, 40, 14), juce::Justification::centredLeft);
    }
    for (const auto db : { -6.0f, 0.0f, 6.0f })
    {
        g.setColour (juce::exactlyEqual (db, 0.0f) ? colour.seam : colour.panel);
        g.fillRect (0.0f, toY (db), area.getWidth(), 1.0f);
        g.setColour (colour.moss.withAlpha (0.7f));
        g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), juce::Rectangle<float> (area.getRight() - 28, toY (db) - 14, 24, 14), juce::Justification::centredRight);
    }

    juce::Path fill;
    fill.startNewSubPath (0, area.getBottom());
    for (size_t i = 0; i < spectrum.size(); ++i)
        fill.lineTo (area.getWidth() * (float) i / (float) (spectrum.size() - 1), juce::jmap (juce::jlimit (-84.0f, 0.0f, spectrum[i]), -84.0f, 0.0f, area.getBottom(), 8.0f));
    fill.lineTo (area.getBottomRight());
    fill.closeSubPath();
    g.setColour (colour.moss.withAlpha (0.22f));
    g.fillPath (fill);

    const auto rate = processor.getSampleRate() > 0 ? processor.getSampleRate() : 48000.0;
    std::array<Biquad::Coefs, 4> bands;
    for (int b = 0; b < 4; ++b) bands[(size_t) b] = eqCoefs (b, rate, value (id::eqHz[b]), value (id::eqDb[b]));
    const auto cut = value (id::cut);
    juce::Path curve;
    auto started = false;
    for (float x = 0; x <= area.getWidth(); x += 2)
    {
        const auto hz = (double) toHz (x);
        auto db = cut > cutOff + 0.01f ? Biquad::responseDb (Biquad::highPass (rate, cut), rate, hz) : 0.0;
        for (const auto& b : bands) db += Biquad::responseDb (b, rate, hz);
        const auto y = juce::jlimit (-4.0f, area.getBottom() + 4, toY ((float) db));
        if (started) curve.lineTo (x, y); else curve.startNewSubPath (x, y);
        started = true;
    }
    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (getLocalBounds());
        glow (g, curve, on ? colour.emerald : colour.moss, 2.0f);
    }

    const auto active = held >= 0 ? held : hovered;
    for (int b = 0; b < 4; ++b)
    {
        const auto p = node (b);
        const auto r = b == active ? 8.0f : 6.0f;
        g.setColour (colour.emerald.withAlpha (on ? 0.30f : 0.0f));
        g.fillEllipse (juce::Rectangle<float> (2 * r + 10, 2 * r + 10).withCentre (p));
        g.setColour (on ? colour.paper : colour.seam);
        g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (p));
        const auto hz = value (id::eqHz[b]);
        const auto text = b != active ? names[b] : names[b] + "  " + (hz < 1000 ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000, 1) + " kHz") + "  " + signedDb (value (id::eqDb[b]));
        g.setColour (b == active ? colour.paper : colour.moss);
        g.setFont (font (12.0f));
        const auto above = p.y > 34.0f;
        const auto x = juce::jlimit (-60.0f, area.getRight() - 120.0f, p.x - 90.0f);
        g.drawText (text, juce::Rectangle<float> (x, above ? p.y - 27 : p.y + 12, 180, 15), juce::Justification::centred);
    }
}

void EqView::mouseMove (const juce::MouseEvent& e)
{
    hovered = nearest (e.position);
    setMouseCursor (hovered >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}
void EqView::mouseExit (const juce::MouseEvent&) { hovered = -1; }
void EqView::mouseDown (const juce::MouseEvent& e)
{
    held = nearest (e.position);
    if (held < 0) return;
    processor.state.getParameter (id::eqHz[held])->beginChangeGesture();
    processor.state.getParameter (id::eqDb[held])->beginChangeGesture();
}
void EqView::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0 || e.getDistanceFromDragStart() < 2) return;
    const auto set = [this] (const char* name, float v) { auto* p = processor.state.getParameter (name); p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().getRange().clipValue (v))); };
    set (id::eqHz[held], toHz (e.position.x));
    const auto db = toDb (e.position.y);
    set (id::eqDb[held], std::abs (db) < 0.25f ? 0.0f : db);
}
void EqView::mouseUp (const juce::MouseEvent&)
{
    if (held < 0) return;
    processor.state.getParameter (id::eqHz[held])->endChangeGesture();
    processor.state.getParameter (id::eqDb[held])->endChangeGesture();
    held = -1;
}
void EqView::mouseDoubleClick (const juce::MouseEvent& e)
{
    // Le second clic a déjà ouvert un geste sur ce point ; mouseUp le refermera.
    const auto b = held >= 0 ? held : nearest (e.position);
    if (b < 0) return;
    for (auto* name : { id::eqHz[b], id::eqDb[b] }) { auto* p = processor.state.getParameter (name); p->setValueNotifyingHost (p->getDefaultValue()); }
}

//==============================================================================
void NeedleView::push (float db)
{
    // L'aiguille part vite et revient doucement, comme un vrai cadran.
    needle += (db > needle ? 0.5f : 0.14f) * (db - needle);
    peak = juce::jmax (db, peak * 0.96f);
    repaint();
}

void NeedleView::paint (juce::Graphics& g)
{
    const auto& colour = paletteOf (*this);
    const auto area = getLocalBounds().toFloat();
    shared::style::drawScreen (g, area, colour.theme);
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (getLocalBounds().reduced (1));

    // Le pivot est sous le cadre : seul l'arc utile se voit.
    const auto pivot = juce::Point<float> (area.getCentreX(), area.getBottom() + area.getHeight() * 0.34f);
    const auto radius = area.getHeight() * 0.98f;
    const auto spread = juce::jmin (0.95f, std::asin (juce::jmin (1.0f, (area.getWidth() * 0.5f - 26) / radius)));
    // Les premiers dB prennent le plus de place : c'est là que tout se joue.
    const auto angle = [&] (float db) { return spread - 2 * spread * std::pow (juce::jlimit (0.0f, depthDb, db) / depthDb, 0.7f); };

    g.setGradientFill (juce::ColourGradient (colour.emerald.withAlpha (0.20f), pivot, colour.emerald.withAlpha (0.0f), pivot.translated (0, -radius * 1.1f), true));
    g.fillRect (area);

    juce::Path arc;
    arc.addCentredArc (pivot.x, pivot.y, radius, radius, 0, -spread, spread, true);
    g.setColour (colour.moss);
    g.strokePath (arc, juce::PathStrokeType (1.2f));
    if (needle > 0.05f)
    {
        juce::Path worked;
        worked.addCentredArc (pivot.x, pivot.y, radius, radius, 0, angle (needle), spread, true);
        glow (g, worked, colour.emerald, 2.4f);
    }
    g.setFont (font (11.0f));
    for (int db = 0; db <= 20; ++db)
    {
        const auto numbered = db == 0 || db == 3 || db == 6 || db == 10 || db == 20;
        if (! numbered && (db > 10 && db % 5 != 0)) continue;
        const auto a = angle ((float) db);
        g.setColour (numbered ? colour.paper : colour.moss.withAlpha (0.6f));
        g.drawLine ({ pivot.getPointOnCircumference (radius, a), pivot.getPointOnCircumference (radius + (numbered ? 7.0f : 4.0f), a) }, numbered ? 1.5f : 1.0f);
        if (numbered) g.drawText (juce::String (db), juce::Rectangle<float> (26, 13).withCentre (pivot.getPointOnCircumference (radius + 15, a)), juce::Justification::centred);
    }
    juce::Path hand;
    hand.startNewSubPath (pivot.getPointOnCircumference (radius * 0.42f, angle (needle)));
    hand.lineTo (pivot.getPointOnCircumference (radius * 0.97f, angle (needle)));
    glow (g, hand, colour.paper, 1.8f);

    g.setColour (colour.honey);
    g.setFont (font (13.0f, true));
    g.drawText ((peak < 0.05f ? "0.0" : "-" + juce::String (peak, 1)) + " dB", area.reduced (10, 7), juce::Justification::topRight);
    g.setColour (colour.moss);
    g.setFont (font (11.0f));
    g.drawText ("Gain reduction", area.reduced (10, 7), juce::Justification::topLeft);
}

//==============================================================================
void ReductionView::push (float first, float second)
{
    history[(size_t) head] = { first, second };
    head = (head + 1) % (int) history.size();
    const float now[] { first, second };
    for (size_t i = 0; i < 2; ++i) shown[i] = juce::jmax (now[i], shown[i] * 0.94f);
    repaint();
}

void ReductionView::paint (juce::Graphics& g)
{
    const auto& colour = paletteOf (*this);
    const auto area = getLocalBounds().toFloat();
    shared::style::drawScreen (g, area, colour.theme);
    const auto stage = area.withTrimmedTop (22);
    const auto two = names[1].isNotEmpty();
    const auto y = [&] (float db) { return juce::jmap (juce::jlimit (0.0f, depthDb, db), 0.0f, depthDb, stage.getY(), stage.getBottom() - 3); };

    g.setFont (font (10.5f));
    for (const auto db : { 3, 6, 9 })
    {
        g.setColour (colour.panel);
        g.fillRect (area.getX(), y ((float) db), area.getWidth(), 1.0f);
    }

    const auto layer = [&] (bool total)
    {
        juce::Path p;
        p.startNewSubPath (stage.getTopLeft());
        for (size_t i = 0; i < history.size(); ++i)
        {
            const auto& h = history[((size_t) head + i) % history.size()];
            p.lineTo (stage.getX() + stage.getWidth() * (float) i / (float) (history.size() - 1), y (h[0] + (total ? h[1] : 0)));
        }
        p.lineTo (stage.getTopRight());
        p.closeSubPath();
        return p;
    };
    if (two) { g.setColour (colour.honey); g.fillPath (layer (true)); }
    g.setColour (two ? colour.emerald : colour.honey);
    g.fillPath (layer (false));

    g.setFont (font (12.0f));
    const auto caption = area.withHeight (22).reduced (8, 0);
    const auto write = [&] (int i, juce::Justification where)
    {
        g.setColour (i == 0 && two ? colour.emerald : colour.honey);
        g.drawText (names[(size_t) i] + "  " + (shown[(size_t) i] < 0.05f ? "0.0" : "-" + juce::String (shown[(size_t) i], 1)) + " dB", caption, where);
    };
    write (0, juce::Justification::centredLeft);
    if (two) write (1, juce::Justification::centredRight);
}

//==============================================================================
void StereoView::tick()
{
    double lr = 0, ll = 1e-9, rr = 1e-9;
    for (size_t i = 0; i < Processor::scopeSize; i += 2)
    {
        const double l = processor.scope[0][i].load (std::memory_order_relaxed), r = processor.scope[1][i].load (std::memory_order_relaxed);
        lr += l * r; ll += l * l; rr += r * r;
    }
    const auto now = ll + rr < 1e-5 ? 1.0f : (float) (lr / std::sqrt (ll * rr));
    correlation += 0.2f * (now - correlation);
    repaint();
}

void StereoView::paint (juce::Graphics& g)
{
    const auto& colour = paletteOf (*this);
    const auto area = getLocalBounds().toFloat();
    shared::style::drawScreen (g, area, colour.theme);
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (getLocalBounds());

    const auto cloud = area.withTrimmedBottom (26);
    const auto origin = cloud.getCentre().withY (cloud.getBottom());
    const auto reach = juce::jmin (cloud.getHeight() - 6, cloud.getWidth() * 0.5f);
    g.setColour (colour.seam);
    g.drawLine (origin.x, origin.y, origin.x, origin.y - reach, 1);
    g.drawLine ({ origin, origin.translated (-reach * 0.707f, -reach * 0.707f) }, 1);
    g.drawLine ({ origin, origin.translated (reach * 0.707f, -reach * 0.707f) }, 1);

    g.setColour (colour.emerald.withAlpha (0.65f));
    const auto end = processor.scopeAt.load (std::memory_order_acquire);
    for (int i = 0; i < 1400; ++i)
    {
        const auto at = (size_t) ((end - 1 - i * 2 + 2 * Processor::scopeSize) % Processor::scopeSize);
        const auto l = processor.scope[0][at].load (std::memory_order_relaxed), r = processor.scope[1][at].load (std::memory_order_relaxed);
        auto m = 0.5f * (l + r), s = 0.5f * (r - l);
        if (m < 0) { m = -m; s = -s; }
        g.fillRect (origin.x + 1.2f * reach * s - 0.75f, origin.y - 1.05f * reach * m - 0.75f, 1.5f, 1.5f);
    }

    // Corrélation : à droite, sûr en mono ; à gauche du centre, des sons disparaissent en mono.
    const auto bar = area.withTop (area.getBottom() - 26).reduced (8, 0).withTrimmedTop (4).withHeight (3);
    const auto bad = correlation < 0;
    g.setColour (colour.seam);
    g.fillRect (bar);
    const auto centre = bar.getCentreX(), tip = centre + correlation * bar.getWidth() * 0.5f;
    g.setColour (bad ? colour.honey : colour.emerald);
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (centre, tip), bar.getY(), juce::jmax (centre, tip), bar.getBottom()));
    g.setFont (font (11.0f));
    g.drawText (bad ? juce::String ("Collapses in mono") : "Mono safe", bar.translated (0, 4).withHeight (15), juce::Justification::centred);
}

//==============================================================================
juce::Point<float> TubeView::node (int i) const
{
    const auto f = value (hz[i]);
    return { juce::jmin (toX (f), (float) getWidth() - 9), toY ((float) TubeEq::responseDb (processor.readSettings().tube, f)) };
}

int TubeView::nearest (juce::Point<float> p) const
{
    auto best = -1; auto distance = 26.0f;
    for (int i = 0; i < 3; ++i) if (const auto d = node (i).getDistanceFrom (p); d < distance) { best = i; distance = d; }
    return best;
}

void TubeView::paint (juce::Graphics& g)
{
    const auto& colour = paletteOf (*this);
    static const juce::String names[] { "Weight", "Forward", "Air" };
    const auto area = getLocalBounds().toFloat();
    shared::style::drawScreen (g, area, colour.theme);
    juce::Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (getLocalBounds().reduced (1));
    const auto t = processor.readSettings().tube;

    // Le filament chauffe avec la saturation.
    const auto heat = t.on ? juce::jmin (1.0f, t.amount * t.drive * 1.6f) : 0.0f;
    g.setGradientFill (juce::ColourGradient (colour.honey.withAlpha (0.05f + 0.35f * heat), area.getCentreX(), area.getBottom(), colour.honey.withAlpha (0.0f), area.getCentreX(), area.getY(), false));
    if (heat > 0) g.fillRect (area);

    g.setFont (font (11.0f));
    for (const auto& [f, text] : { std::pair { 100.0f, "100" }, { 1000.0f, "1k" }, { 10000.0f, "10k" } })
    {
        g.setColour (colour.panel);
        g.fillRect (toX (f), 0.0f, 1.0f, area.getHeight());
        g.setColour (colour.moss.withAlpha (0.7f));
        g.drawText (text, juce::Rectangle<float> (toX (f) + 4, area.getBottom() - 15, 40, 14), juce::Justification::centredLeft);
    }
    g.setColour (colour.seam);
    g.fillRect (0.0f, toY (0), area.getWidth(), 1.0f);

    const auto bands = TubeEq::design (t, 192000);
    juce::Path curve;
    for (float x = 0; x <= area.getWidth(); x += 2)
    {
        auto v = 0.0;
        for (const auto& b : bands) v += Biquad::responseDb (b, 192000, (double) toHz (x));
        const auto y = juce::jlimit (2.0f, area.getBottom() - 2, toY ((float) v));
        if (x > 0) curve.lineTo (x, y); else curve.startNewSubPath (x, y);
    }
    glow (g, curve, t.on ? colour.honey : colour.moss, 2.0f);

    const auto active = held >= 0 ? held : hovered;
    for (int i = 0; i < 3; ++i)
    {
        const auto p = node (i);
        const auto r = i == active ? 7.0f : 5.0f;
        g.setColour (t.on ? colour.paper : colour.seam);
        g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre (p));
        const auto f = value (hz[i]);
        const auto text = i != active ? names[i] : names[i] + "  " + (f < 1000 ? juce::String (juce::roundToInt (f)) + " Hz" : juce::String (f / 1000, 1) + " kHz") + "  " + signedDb (value (db[i]));
        g.setColour (i == active ? colour.paper : colour.moss);
        g.setFont (font (12.0f));
        const auto wide = i == active ? 160.0f : 40.0f;
        g.drawText (text, juce::Rectangle<float> (juce::jlimit (4.0f, area.getWidth() - wide - 4, p.x - wide / 2), p.y > 30 ? p.y - 25 : p.y + 10, wide, 15), juce::Justification::centred);
    }
}

void TubeView::mouseMove (const juce::MouseEvent& e)
{
    hovered = nearest (e.position);
    setMouseCursor (hovered >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}
void TubeView::mouseDown (const juce::MouseEvent& e)
{
    held = nearest (e.position);
    if (held < 0) return;
    startDb = value (db[held]); startHz = value (hz[held]);
    for (auto* name : { hz[held], db[held] }) processor.state.getParameter (name)->beginChangeGesture();
}
void TubeView::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0 || e.getDistanceFromDragStart() < 2) return;
    const auto set = [this] (const char* name, float v) { auto* p = processor.state.getParameter (name); p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().getRange().clipValue (v))); };
    set (hz[held], toHz (toX (startHz) + (float) e.getDistanceFromDragStartX()));
    // La courbe montre la couleur dosée : le geste suit la souris quel que soit le dosage.
    const auto moved = -(float) e.getDistanceFromDragStartY() * 2 * rangeDb / (float) getHeight();
    set (db[held], startDb + moved / juce::jmax (0.2f, value (id::dose)));
}
void TubeView::mouseUp (const juce::MouseEvent&)
{
    if (held < 0) return;
    for (auto* name : { hz[held], db[held] }) processor.state.getParameter (name)->endChangeGesture();
    held = -1;
}

//==============================================================================
void LoudnessView::paint (juce::Graphics& g)
{
    const auto& colour = paletteOf (*this);
    const auto area = getLocalBounds().toFloat();
    const auto value = processor.after.integrated(), shortTerm = processor.after.shortTerm(), peak = processor.truePeakDb.load();
    const auto target = processor.state.getRawParameterValue (id::target)->load();
    const auto number = [] (float v) { return v <= silence + 1 ? fr ("–") : juce::String (v, 1); };

    g.setColour (colour.paper);
    g.setFont (font (54.0f, true));
    const auto big = number (value);
    g.drawText (big, area.withHeight (56), juce::Justification::centredLeft);
    const auto width = juce::GlyphArrangement::getStringWidth (font (54.0f, true), big);
    g.setColour (colour.moss);
    g.setFont (font (13.0f));
    g.drawText ("LUFS", juce::Rectangle<float> (width + 12, 14, 120, 16), juce::Justification::centredLeft);
    g.drawText (fr ("integrated"), juce::Rectangle<float> (width + 12, 31, 150, 16), juce::Justification::centredLeft);

    // Échelle : court terme en remplissage, intégré en trait, référence en losange, cible à glisser.
    const auto bar = scale();
    const auto steps = (int) (high - low) * 2; // un segment vaut un demi-dB
    for (int n = 0; n < steps; ++n)
    {
        const auto at = low + 0.5f * (float) n;
        const auto lit = shortTerm > at;
        const auto c = at >= target + 1.5f ? colour.honey : colour.emerald;
        g.setColour (lit ? c.withMultipliedBrightness (0.6f + 0.4f * (float) n / (float) steps) : colour.seam.withAlpha (0.55f));
        g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (toX (at), bar.getY(), toX (at + 0.5f) - 2, bar.getBottom()), 1.5f);
    }
    if (value > low) { g.setColour (colour.paper); g.fillRect (toX (value) - 1.5f, bar.getY() - 3, 3.0f, bar.getHeight() + 6); }
    g.setFont (font (11.0f));
    g.setColour (colour.moss);
    for (const auto v : { -20, -16, -12, -8 })
        g.drawText (juce::String (v), juce::Rectangle<float> (toX ((float) v) - 16, bar.getBottom() + 3, 32, 13), juce::Justification::centred);

    const auto flag = [&] (float lufs, const juce::String& text, juce::Colour c)
    {
        const auto x = toX (lufs);
        g.setColour (c);
        juce::Path arrow;
        arrow.addTriangle (x - 5, bar.getY() - 8, x + 5, bar.getY() - 8, x, bar.getY() - 1);
        g.fillPath (arrow);
        g.drawText (text, juce::Rectangle<float> (juce::jlimit (0.0f, area.getRight() - 90, x - 45), bar.getY() - 23, 90, 14), juce::Justification::centred);
    };
    const auto ref = processor.reference.lufs();
    g.setFont (font (12.0f));
    if (ref > silence)
    {
        const auto x = toX (ref), y = bar.getCentreY();
        juce::Path diamond;
        diamond.addQuadrilateral (x, y - 7, x + 5, y, x, y + 7, x - 5, y);
        g.setColour (colour.lacquer);
        g.strokePath (diamond, juce::PathStrokeType (3));
        g.setColour (colour.paper);
        g.fillPath (diamond);
    }
    flag (target, "Target " + juce::String (target, 1), colour.paper);

    const auto row = area.withTop (area.getBottom() - 40).withHeight (40);
    const auto cell = row.getWidth() / 4;
    const auto stat = [&] (int i, const juce::String& name, const juce::String& text, bool warn)
    {
        const auto box = row.withX (row.getX() + cell * (float) i).withWidth (cell);
        g.setColour (colour.moss); g.setFont (font (11.5f));
        g.drawText (name, box.withHeight (14), juce::Justification::centredLeft);
        g.setColour (warn ? colour.honey : colour.paper); g.setFont (font (17.0f, true));
        g.drawText (text, box.withTrimmedTop (15), juce::Justification::centredLeft);
    };
    const auto ceiling = processor.state.getRawParameterValue (id::ceiling)->load();
    stat (0, "Short-term", number (shortTerm), false);
    stat (1, fr ("True peak"), number (peak), peak > ceiling + 0.25f);
    stat (2, "PLR", value > silence + 1 && peak > silence + 1 ? juce::String (peak - value, 1) : fr ("–"), value > silence + 1 && peak - value < 5);
    stat (3, "On Spotify", value > silence + 1 ? signedDb (juce::jmin (0.0f, -14.0f - value)) : fr ("–"), false);
}

void LoudnessView::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (scale().expanded (0, 24).contains (e.position) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}
void LoudnessView::mouseDown (const juce::MouseEvent& e)
{
    dragging = scale().expanded (0, 24).contains (e.position);
    if (! dragging) return;
    processor.state.getParameter (id::target)->beginChangeGesture();
    drag (e.position.x);
}
void LoudnessView::mouseDrag (const juce::MouseEvent& e) { if (dragging) drag (e.position.x); }
void LoudnessView::mouseUp (const juce::MouseEvent&)
{
    if (dragging) processor.state.getParameter (id::target)->endChangeGesture();
    dragging = false;
}
void LoudnessView::drag (float x)
{
    auto* p = processor.state.getParameter (id::target);
    p->setValueNotifyingHost (p->convertTo0to1 (juce::jlimit (-20.0f, -5.0f, juce::jmap (x, scale().getX(), scale().getRight(), low, high))));
    repaint();
}
}
