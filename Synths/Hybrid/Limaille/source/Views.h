#pragma once
#include "Canvas.h"
#include <optional>

namespace limaille
{
/** Affichage animé : « tick » passe 30 fois par seconde au plus et ne redessine que si la clé change, et seulement la zone qui a bougé.
    Une vue est opaque : ce qui se trouve dessous n'est pas repeint avec elle. */
class View : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit View (Processor& p) : plugin (p) { setOpaque (true); }
    void tick() { if (! isShowing() && ! forced) return; const auto k = state(); if (k != shown) { shown = k; repaint (getLocalBounds().reduced (still)); } else follow(); }
    static inline bool forced = false; // pour les images hors écran
    /** Bord où rien ne bouge, pour les vues animées. Fenêtre agrandie ou réduite, le bord d'une vue tombe entre deux pixels : le repeindre obligerait
        à repeindre aussi la carte et le fond qui sont dessous, deux à quatre fois plus de travail. À 3 points, la zone reste dans la vue même à 50 %. */
    static constexpr int rim = 3;
protected:
    void drawBack (juce::Graphics& g) const { g.fillAll (palette.panelTop.interpolatedWith (palette.panel, 0.4f)); shared::style::drawScreen (g, getLocalBounds().toFloat(), palette); }
    virtual juce::int64 state() const = 0;
    /** Ce qui bouge par-dessus un dessin fixe : à redessiner par petites zones. */
    virtual void follow() {}
    void moveMark (juce::Rectangle<float> to) { const auto now = to.getSmallestIntegerContainer(); if (now == mark) return; repaint (mark); repaint (now); mark = now; }
    int still = 0; // le bord épargné par « tick »
    Processor& plugin;
private:
    juce::int64 shown = -1; juce::Rectangle<int> mark;
};

/** La table d'un oscillateur en perspective : ses formes rangées de l'avant vers le fond, celle qu'on entend allumée à sa place.
    Les formes au repos font partie du fond, peint une seule fois ; seule la forme allumée se redessine quand WT Pos bouge. */
class WaveView final : public View
{
public:
    WaveView (Processor& p, int o) : View (p), index (o) { setTooltip ("The shapes of this wavetable, the first in front. The bright one is playing. Click to choose another wavetable, drag up or down to move WT Pos"); still = rim; setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { start = plugin.plain (oscParam (index, osc::pos)); moving = false; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto& p = plugin.parameter (oscParam (index, osc::pos)); if (! moving) { if (std::abs (e.getDistanceFromDragStartY()) < 4) return; moving = true; p.beginChangeGesture(); }
        p.setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() / 150.0f));
    }
    void mouseUp (const juce::MouseEvent& e) override { if (moving) { moving = false; plugin.parameter (oscParam (index, osc::pos)).endChangeGesture(); } else if (! e.mouseWasDraggedSinceMouseDown() && onClick) onClick(); }
    std::function<void()> onClick;
    /** Combien de formes différentes dans une table : 1 pour une onde seule, 0 si elle n'est pas encore prête. */
    static int shapesOf (const shared::Wavetable*); static int shapesOf (Processor&, int osc);
private:
    juce::int64 state() const override;
    Canvas canvas; std::vector<float> heights;
    const int index; float start = 0; bool moving = false;
};

/** Module de la réponse du modèle analogique d'un filtre, en dB. */
float filterResponse (FilterType, float cut, float res, float shape, float mix, float level, float hz);

/** Réponse d'un filtre, avec la coupure entendue en ce moment. */
class FilterView final : public View
{
public:
    FilterView (Processor& p, int f) : View (p), index (f) { still = rim; }
    void paint (juce::Graphics&) override;
private:
    juce::int64 state() const override;
    float response (float hz) const;
    Canvas canvas; std::vector<float> heights;
    const int index;
};

/** Une enveloppe, avec ses points à déplacer : départ, attaque, maintien, chute et soutien, relâchement, et un petit point au milieu de chaque pente pour la courber. */
class EnvelopeView final : public View
{
public:
    enum Handle { none = -1, start, peak, plateau, corner, finish, attackBend, decayBend, releaseBend, handles };
    explicit EnvelopeView (Processor& p) : View (p) { setTooltip ("Drag a point to shape the envelope, a small point to bend the slope. Alt-drag the top point for Hold. Double-click a point to reset it"); }
    ~EnvelopeView() override { drop(); }
    void select (int e) { drop(); index = e; near = none; repaint(); }
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent& e) override { hover (handleAt (e.position)); }
    void mouseExit (const juce::MouseEvent&) override { if (held == none) hover (none); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent& e) override { drop(); hover (handleAt (e.position)); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    /** Place d'un point, s'il est montré : une pente trop étroite ou plate n'a pas le sien. */
    std::optional<juce::Point<float>> placeOf (int handle) const;
    int handleAt (juce::Point<float>) const;
private:
    struct Shape { float x[7], total, sustain; juce::Rectangle<float> inner; float up (float v) const { return inner.getBottom() - v * inner.getHeight(); } };
    Shape shape() const;
    std::vector<int> paramsOf (int handle) const;
    void hover (int handle); void drop();
    int near = none, held = none; juce::Point<float> from; float wide = 0, tall = 0, scale = 1;
    juce::int64 state() const override;
    void follow() override;
    juce::Rectangle<float> level() const;
    void drawCurve (juce::Graphics&) const;
    shared::style::Layer drawing; // tracé et points : seul le niveau du moment est redessiné
    int index = 0;
};

/** Dessin d'un LFO : points à déplacer, double-clic pour ajouter ou retirer, tirer un segment pour le courber. */
class LfoView final : public View
{
public:
    explicit LfoView (Processor& p) : View (p)
    { setTooltip ("Double-click to add or remove a point, drag a line to bend it, hold Shift to leave the grid"); }
    void select (int l) { index = l; held = bent = -1; repaint(); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { held = bent = -1; }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    int grid = 8;
private:
    juce::int64 state() const override;
    void follow() override;
    std::optional<juce::Point<float>> runner() const;
    LfoType type() const { return (LfoType) (int) plugin.plain (lfoParam (index, lfo::type)); }
    juce::Rectangle<float> screen() const { return getLocalBounds().toFloat().reduced (8); }
    juce::Point<float> place (float x, float y) const { const auto s = screen(); return { s.getX() + x * s.getWidth(), s.getBottom() - y * s.getHeight() }; }
    juce::Point<float> read (juce::Point<float> p, bool snap) const;
    int pointNear (juce::Point<float>) const;
    void drawShape (juce::Graphics&, LfoType) const;
    shared::style::Layer drawing; // grille et tracé : seul le point qui court est redessiné
    int index = 0, held = -1, bent = -1; float bentFrom = 0;
};

/** Niveaux de sortie. Les deux états des segments sont peints d'avance ; seuls les segments qui changent sont recopiés. */
class LevelView final : public juce::Component
{
public:
    LevelView (shared::style::Peak& l, shared::style::Peak& r) : rows { Row { l }, Row { r } } { setOpaque (true); }
    void paint (juce::Graphics&) override;
    void tick();
private:
    static constexpr float floorDb = -48; static constexpr int segments = 60;
    struct Row { shared::style::Peak& source; float level = floorDb, peak = floorDb; int hold = 0, lit = 0, mark = 0; juce::String text { "-inf" }; };
    juce::Rectangle<int> bars() const { return getLocalBounds().withTrimmedLeft (14).withTrimmedRight (56); }
    int xOf (int segment) const { return bars().getX() + bars().getWidth() * segment / segments; }
    std::array<Row, 2> rows; shared::style::Layer dim, lit; int wait = 0;
};
}
