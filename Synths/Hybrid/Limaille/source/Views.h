#pragma once
#include "Widgets.h"

namespace limaille
{
/** Affichage animé : « tick » passe 30 fois par seconde au plus et ne redessine que si la clé change. */
class View : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit View (Processor& p) : plugin (p) { setOpaque (false); }
    void tick() { if (! isShowing() && ! forced) return; const auto k = state(); if (k != shown) { shown = k; repaint(); } }
    static inline bool forced = false; // pour les images hors écran
protected:
    void drawBack (juce::Graphics& g) { back.paint (g, getLocalBounds(), 0, [this] (juce::Graphics& b) { shared::style::drawScreen (b, getLocalBounds().toFloat(), palette); }); }
    virtual juce::int64 state() const = 0;
    Processor& plugin;
private:
    juce::int64 shown = -1; shared::style::Layer back;
};

/** L'onde lue par un oscillateur, dans un champ de grains de métal qui s'alignent sur elle. */
class WaveView final : public View
{
public:
    WaveView (Processor& p, int o) : View (p), index (o) { setTooltip ("Drag up or down to move through the table"); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { start = plugin.plain (oscParam (index, osc::pos)); plugin.parameter (oscParam (index, osc::pos)).beginChangeGesture(); }
    void mouseDrag (const juce::MouseEvent& e) override { plugin.parameter (oscParam (index, osc::pos)).setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() / 150.0f)); }
    void mouseUp (const juce::MouseEvent&) override { plugin.parameter (oscParam (index, osc::pos)).endChangeGesture(); }
private:
    juce::int64 state() const override;
    const int index; float start = 0;
};

/** Réponse d'un filtre, avec la coupure entendue en ce moment. */
class FilterView final : public View
{
public:
    FilterView (Processor& p, int f) : View (p), index (f) {}
    void paint (juce::Graphics&) override;
private:
    juce::int64 state() const override;
    float response (float hz) const;
    const int index;
};

class EnvelopeView final : public View
{
public:
    explicit EnvelopeView (Processor& p) : View (p) {}
    void select (int e) { index = e; repaint(); }
    void paint (juce::Graphics&) override;
private:
    juce::int64 state() const override;
    void drawCurve (juce::Graphics&) const;
    shared::style::Layer drawing;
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
    LfoType type() const { return (LfoType) (int) plugin.plain (lfoParam (index, lfo::type)); }
    juce::Rectangle<float> screen() const { return getLocalBounds().toFloat().reduced (8); }
    juce::Point<float> place (float x, float y) const { const auto s = screen(); return { s.getX() + x * s.getWidth(), s.getBottom() - y * s.getHeight() }; }
    juce::Point<float> read (juce::Point<float> p, bool snap) const;
    int pointNear (juce::Point<float>) const;
    void drawShape (juce::Graphics&, LfoType) const;
    shared::style::Layer drawing; // grille et tracé : seul le point qui court est redessiné
    int index = 0, held = -1, bent = -1; float bentFrom = 0;
};
}
