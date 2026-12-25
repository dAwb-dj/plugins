#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <functional>
#include <utility>
#include <vector>

/** Style commun aux plugins, né avec Luette : cartes arrondies, boutons bombés, traits lumineux, vumètres.
    Chaque plugin fournit son Theme, avec sa propre couleur dominante. */
namespace shared::style
{
struct Theme
{
    juce::Colour night, panelTop, panel, edge, seam,   // fond, cartes, bords
                 text, soft, accent,                   // textes et couleur dominante
                 knobRim, knobTop, knobBottom;         // relief des boutons
};

/** Police de tous les plugins, livrée avec macOS. */
inline constexpr auto typeface = "Avenir Next";

inline juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (typeface, bold ? "Demi Bold" : "Medium", size));
}

/** Trait lumineux en trois passes, bien moins coûteux qu'un flou. */
inline void glow (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width)
{
    for (const auto& [extra, alpha] : { std::pair { 7.0f, 0.10f }, { 3.5f, 0.22f }, { 0.0f, 1.0f } })
    {
        g.setColour (c.withMultipliedAlpha (alpha));
        g.strokePath (p, juce::PathStrokeType (width + extra, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
}

/** Image d'une partie qui ne bouge pas, dessinée une seule fois puis recopiée à chaque rafraîchissement.
    Elle est refaite quand la taille, l'échelle de l'écran ou la clé changent (la clé résume ce qui est dessiné). */
class Layer
{
public:
    template <typename Draw>
    void paint (juce::Graphics& g, juce::Rectangle<int> area, juce::int64 key, Draw&& draw)
    {
        const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
        if (! image.isValid() || area.getWidth() != width || area.getHeight() != height || ! juce::approximatelyEqual (scale, drawnScale) || key != drawnKey)
        {
            width = area.getWidth(); height = area.getHeight(); drawnScale = scale; drawnKey = key;
            image = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) width * scale)), juce::jmax (1, juce::roundToInt ((float) height * scale)), true);
            juce::Graphics inner (image);
            inner.addTransform (juce::AffineTransform::scale ((float) image.getWidth() / (float) width, (float) image.getHeight() / (float) height));
            draw (inner);
        }
        juce::Graphics::ScopedSaveState keep (g);
        g.setOpacity (1.0f); // une image se dessine avec l'opacité de la couleur en cours : on la veut entière
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImageTransformed (image, juce::AffineTransform::scale ((float) width / (float) image.getWidth(), (float) height / (float) image.getHeight())
                                           .translated ((float) area.getX(), (float) area.getY()));
    }
    void forget() { image = {}; }

private:
    juce::Image image;
    int width = 0, height = 0;
    float drawnScale = 0;
    juce::int64 drawnKey = 0;
};

/** Résumé de quelques valeurs, pour savoir si un dessin a changé. */
template <typename... Values>
inline juce::int64 keyOf (Values... values)
{
    juce::int64 h = 1469598103934665603LL;
    ((h = (h ^ (juce::int64) std::hash<std::decay_t<Values>>{} (values)) * 1099511628211LL), ...);
    return h;
}

/** Fond de la fenêtre, avec un halo de la couleur dominante en haut. */
inline void drawBackground (juce::Graphics& g, juce::Rectangle<float> area, const Theme& t)
{
    g.fillAll (t.night);
    g.setGradientFill (juce::ColourGradient (t.accent.withAlpha (0.16f), area.getCentreX(), -60.0f,
                                             t.accent.withAlpha (0.0f), area.getCentreX(), area.getHeight() * 0.75f, true));
    g.fillRect (area);
}

/** Carte arrondie qui porte un groupe de réglages. */
inline void drawCard (juce::Graphics& g, juce::Rectangle<float> area, const Theme& t)
{
    g.setGradientFill (juce::ColourGradient::vertical (t.panelTop, area.getY(), t.panel, area.getBottom()));
    g.fillRoundedRectangle (area, 8.0f);
    g.setGradientFill (juce::ColourGradient::vertical (t.edge, area.getY(), t.seam.withAlpha (0.5f), area.getBottom()));
    g.drawRoundedRectangle (area.reduced (0.5f), 8.0f, 1.0f);
}

constexpr int headerHeight = 54;

/** Bandeau de titre : emblème du plugin, nom, et ce qu'il fait en couleur. Le menu de presets se pose dessus.
    L'emblème est un tracé dans un carré de 0 à 1, propre à chaque plugin. */
inline void drawHeader (juce::Graphics& g, juce::Rectangle<float> area, const Theme& t,
                        const juce::String& name, const juce::String& role, juce::Path emblem,
                        const juce::String& version = {})
{
    drawCard (g, area, t);

    // Filet lumineux sous le nom, qui s'éteint vers la droite : le titre fait partie du cadre.
    const auto edge = area.withTop (area.getBottom() - 2.0f).reduced (8.0f, 0);
    g.setGradientFill (juce::ColourGradient::horizontal (t.accent, edge.getX(), t.accent.withAlpha (0.0f), edge.getX() + 300.0f));
    g.fillRect (edge);

    auto inner = area.reduced (10.0f, 8.0f);
    const auto tile = inner.removeFromLeft (inner.getHeight());
    g.setGradientFill (juce::ColourGradient::vertical (t.knobTop, tile.getY(), t.knobBottom, tile.getBottom()));
    g.fillRoundedRectangle (tile, 7.0f);
    g.setColour (t.accent.withAlpha (0.55f));
    g.drawRoundedRectangle (tile.reduced (0.5f), 7.0f, 1.0f);
    const auto mark = tile.reduced (9.0f);
    emblem.applyTransform (juce::AffineTransform::scale (mark.getWidth(), mark.getHeight()).translated (mark.getX(), mark.getY()));
    glow (g, emblem, t.accent, 2.2f);

    inner.removeFromLeft (12.0f);
    g.setColour (t.text);
    g.setFont (juce::Font (juce::FontOptions (typeface, "Bold", 24.0f)).withExtraKerningFactor (0.14f));
    const auto title = inner.removeFromTop (23.0f);
    g.drawText (name.toUpperCase(), title, juce::Justification::centredLeft, false);
    if (version.isNotEmpty())
    {
        // Version discrète, posée juste après le nom.
        const auto nameWidth = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), name.toUpperCase());
        g.setColour (t.soft.withAlpha (0.7f));
        g.setFont (font (11.0f));
        g.drawText ("v" + version, title.withTrimmedLeft (nameWidth + 8.0f).withTrimmedTop (5.0f), juce::Justification::centredLeft, false);
    }
    g.setColour (t.accent);
    g.setFont (font (12.5f, true).withExtraKerningFactor (0.04f));
    g.drawText (role, inner, juce::Justification::centredLeft, false);
}

/** Écran en creux, pour les affichages. */
inline void drawScreen (juce::Graphics& g, juce::Rectangle<float> area, const Theme& t)
{
    g.setGradientFill (juce::ColourGradient::vertical (t.night, area.getY(), t.panel.darker (0.3f), area.getBottom()));
    g.fillRoundedRectangle (area, 5.0f);
    g.setColour (t.seam.withAlpha (0.6f));
    g.drawRoundedRectangle (area.reduced (0.5f), 5.0f, 1.0f);
}

/** Remplit un menu déroulant par familles : au clic on ne voit que les familles, leurs choix s'ouvrent au survol.
    Une famille d'un seul choix reste à plat. Chaque choix garde pour identifiant sa position + 1. */
inline void fillByFamily (juce::ComboBox& box, const std::vector<std::pair<juce::String, juce::String>>& items)
{
    auto& root = *box.getRootMenu();
    root.clear();
    for (size_t i = 0; i < items.size();)
    {
        auto end = i;
        while (end < items.size() && items[end].first == items[i].first) ++end;
        if (end - i == 1) root.addItem ((int) i + 1, items[i].second);
        else
        {
            juce::PopupMenu family;
            for (auto k = i; k < end; ++k) family.addItem ((int) k + 1, items[k].second);
            root.addSubMenu (items[i].first, family);
        }
        i = end;
    }
}

class Look : public juce::LookAndFeel_V4
{
public:
    explicit Look (const Theme& themeToUse) : theme (themeToUse)
    {
        using namespace juce;
        LookAndFeel::getDefaultLookAndFeel().setDefaultSansSerifTypefaceName (typeface);
        const auto& t = theme;
        const auto none = Colours::transparentBlack;
        for (auto [id, c] : std::initializer_list<std::pair<int, Colour>> {
                 { Slider::textBoxTextColourId, t.text }, { Slider::textBoxOutlineColourId, none }, { Slider::textBoxHighlightColourId, t.seam },
                 { Label::textColourId, t.soft }, { Label::textWhenEditingColourId, t.text },
                 { TextEditor::textColourId, t.text }, { TextEditor::backgroundColourId, t.panel }, { TextEditor::highlightColourId, t.seam },
                 { TextEditor::highlightedTextColourId, t.text }, { CaretComponent::caretColourId, t.accent },
                 { ComboBox::backgroundColourId, t.panel }, { ComboBox::outlineColourId, t.seam }, { ComboBox::textColourId, t.text }, { ComboBox::arrowColourId, t.soft },
                 { PopupMenu::backgroundColourId, t.panel }, { PopupMenu::textColourId, t.text }, { PopupMenu::headerTextColourId, t.accent },
                 { PopupMenu::highlightedBackgroundColourId, t.seam }, { PopupMenu::highlightedTextColourId, t.text },
                 { TextButton::buttonColourId, t.panel }, { TextButton::buttonOnColourId, t.accent },
                 { TextButton::textColourOffId, t.text }, { TextButton::textColourOnId, t.night },
                 { TooltipWindow::backgroundColourId, t.text }, { TooltipWindow::textColourId, t.night }, { TooltipWindow::outlineColourId, none } })
            setColour (id, c);
    }

    /** Toujours sous la case, sans défiler jusqu'au choix en cours, avec des lignes hautes : le clic tombe où on vise. */
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label&) override
    {
        // Dessiné dans la fenêtre du plugin et non dans une fenêtre à part : dans Logic, une fenêtre à part
        // mangeait le premier clic pour prendre le focus, et le choix tombait à côté ou pas du tout.
        // Sur « stage » quand il y en a une (Zoom.h), pour suivre la taille choisie.
        juce::Component* home = box.getTopLevelComponent();
        for (auto* c = box.getParentComponent(); c != nullptr; c = c->getParentComponent()) if (c->getComponentID() == "stage") { home = c; break; }
        return juce::PopupMenu::Options().withTargetComponent (&box).withParentComponent (home)
            .withMinimumWidth (box.getWidth()).withMaximumNumColumns (1)
            .withStandardItemHeight (26).withPreferredPopupDirection (juce::PopupMenu::Options::PopupDirection::downwards);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float position, float start, float end, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (5.0f);
        const auto radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f;
        const auto centre = area.getCentre();
        const auto angle = start + position * (end - start);
        // L'arc part du réglage neutre : celui donné par la propriété « neutral », sinon zéro, sinon le minimum.
        const auto neutral = (double) s.getProperties().getWithDefault ("neutral", s.getMinimum() < 0 && s.getMaximum() > 0 ? 0.0 : s.getMinimum());
        const auto origin = start + (float) s.valueToProportionOfLength (neutral) * (end - start);
        const auto disc = [centre] (float r) { return juce::Rectangle<float> (r * 2, r * 2).withCentre (centre); };
        const auto big = radius > 34.0f;
        const auto ring = radius - 2.5f, width = big ? 5.0f : 3.0f;

        juce::Path track, fill, mark;
        track.addCentredArc (centre.x, centre.y, ring, ring, 0, start, end, true);
        g.setColour (theme.seam);
        g.strokePath (track, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (std::abs (angle - origin) > 0.02f)
        {
            fill.addCentredArc (centre.x, centre.y, ring, ring, 0, juce::jmin (origin, angle), juce::jmax (origin, angle), true);
            if (s.isEnabled()) glow (g, fill, theme.accent, width);
            else { g.setColour (theme.accent.withAlpha (0.35f)); g.strokePath (fill, juce::PathStrokeType (width)); }
        }

        const auto body = radius * 0.76f;
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillEllipse (disc (body + 1.5f).translated (0, 2.0f));
        g.setGradientFill (juce::ColourGradient::vertical (theme.knobRim, centre.y - body, theme.night, centre.y + body));
        g.fillEllipse (disc (body));
        g.setGradientFill (juce::ColourGradient::vertical (theme.knobTop, centre.y - body, theme.knobBottom, centre.y + body));
        g.fillEllipse (disc (body - 1.5f));
        mark.startNewSubPath (centre.getPointOnCircumference (body * 0.45f, angle));
        mark.lineTo (centre.getPointOnCircumference (body * 0.86f, angle));
        g.setColour (theme.text.withAlpha (s.isEnabled() ? 1.0f : 0.4f));
        g.strokePath (mark, juce::PathStrokeType (big ? 3.6f : 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        const auto area = b.getLocalBounds().toFloat();
        const auto on = b.getToggleState();
        const auto track = area.withSizeKeepingCentre (28, 16).withRightX (area.getRight() - 1);
        g.setColour (on ? theme.accent : over ? theme.soft : theme.seam);
        g.fillRoundedRectangle (track, 8);
        g.setColour (theme.text);
        g.fillEllipse (juce::Rectangle<float> (12, 12).withCentre ({ on ? track.getRight() - 8 : track.getX() + 8, track.getCentreY() }));
        g.setColour (on ? theme.text : theme.soft);
        g.setFont (font (14.0f));
        g.drawText (b.getButtonText(), area.withRight (track.getX() - 8), juce::Justification::centredRight);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down) override
    {
        const auto area = b.getLocalBounds().toFloat().reduced (0.5f);
        const auto left = ! b.isConnectedOnLeft(), right = ! b.isConnectedOnRight();
        juce::Path shape;
        shape.addRoundedRectangle (area.getX(), area.getY(), area.getWidth(), area.getHeight(), 5, 5, left, right, left, right);
        g.setColour (c.brighter (down ? 0.2f : over ? 0.08f : 0.0f).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.fillPath (shape);
        g.setColour (theme.seam);
        g.strokePath (shape, juce::PathStrokeType (1));
    }

private:
    const Theme theme;
};

/** Crête mesurée par le thread audio et relevée par l'interface. */
struct Peak
{
    void push (float v) { if (v > held.load (std::memory_order_relaxed)) held.store (v, std::memory_order_relaxed); }
    float take() { return held.exchange (0.0f, std::memory_order_relaxed); }
    std::atomic<float> held { 0.0f };
};

/** Vumètres à segments, entrée et sortie, avec un repère de crête. */
class Meters final : public juce::Component, private juce::Timer
{
public:
    Meters (Peak& in, Peak& out, const Theme& t, const char* first = "In", const char* second = "Out") : theme (t), rows { Row { in, first }, Row { out, second } } { startTimerHz (30); }

    void paint (juce::Graphics& g) override
    {
        const auto height = (float) getHeight() / 2.0f;
        for (size_t i = 0; i < rows.size(); ++i)
        {
            auto line = getLocalBounds().toFloat().withHeight (height).translated (0, (float) i * height);
            g.setColour (theme.soft);
            g.setFont (font (12.0f));
            g.drawText (rows[i].name, line.removeFromLeft (52), juce::Justification::centredLeft);
            g.setColour (theme.text);
            g.drawText (rows[i].peak <= floorDb ? juce::String ("-inf") : juce::String (rows[i].peak, 1) + " dB",
                        line.removeFromRight (64), juce::Justification::centredRight);

            constexpr int segments = 60;
            const auto step = line.getWidth() / (float) segments;
            const auto bar = line.reduced (0, juce::jmax (0.0f, (height - 13.0f) * 0.5f));
            for (int s = 0; s < segments; ++s)
            {
                const auto db = floorDb * (1.0f - (float) (s + 1) / (float) segments);
                g.setColour (rows[i].level >= db ? theme.accent.withMultipliedAlpha (0.55f + 0.45f * (float) s / (float) segments) : theme.seam.withAlpha (0.45f));
                g.fillRoundedRectangle (bar.getX() + (float) s * step, bar.getY(), step - 2.0f, bar.getHeight(), 1.0f);
            }
            if (rows[i].peak > floorDb)
            {
                g.setColour (theme.text);
                g.fillRect (bar.getX() + bar.getWidth() * juce::jlimit (0.0f, 1.0f, 1.0f - rows[i].peak / floorDb) - 2.0f, bar.getY() - 1.0f, 2.0f, bar.getHeight() + 2.0f);
            }
        }
    }

    void tick()
    {
        for (auto& r : rows)
        {
            const auto db = juce::Decibels::gainToDecibels (r.source.take(), floorDb);
            r.level = juce::jmax (db, r.level - 1.2f);
            if (db >= r.peak) { r.peak = db; r.hold = 45; }
            else if (--r.hold < 0) r.peak = juce::jmax (floorDb, r.peak - 0.8f);
        }
        // Rien ne bouge à l'écran (silence, lecture arrêtée) : pas de nouveau dessin.
        juce::int64 now = 0;
        for (auto& r : rows) now = now * 4099 + (juce::int64) std::ceil (r.level / floorDb * 60.0f) * 1031 + juce::roundToInt (r.peak * 10.0f);
        if (now != shown) { shown = now; repaint(); }
    }

private:
    static constexpr float floorDb = -48.0f;
    struct Row { Peak& source; juce::String name; float level = floorDb, peak = floorDb; int hold = 0; };
    void timerCallback() override { tick(); }
    juce::int64 shown = -1;
    const Theme theme;
    std::array<Row, 2> rows;
};
}
