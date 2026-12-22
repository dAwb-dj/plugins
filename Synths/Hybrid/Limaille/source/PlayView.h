#pragma once
#include "Views.h"

namespace limaille
{
/** Petits dessins de Limaille : des grains, des barres et des arêtes, tracés dans un carré de 0 à 1. */
enum class Glyph { record, open, save, undo, clear, copy, add, remove, left, right, pen, redo, spark };
juce::Path glyph (Glyph);

/** Bouton qui porte un dessin, avec ou sans texte. */
class GlyphButton final : public juce::Button
{
public:
    GlyphButton (Glyph g, const juce::String& text, const juce::String& help) : juce::Button (text), shape (g) { setTooltip (help); setTitle (text.isEmpty() ? help : text); }
    void paintButton (juce::Graphics&, bool over, bool down) override;
private:
    const Glyph shape;
};

/** Barre fine pour une valeur qui n'est pas un paramètre de l'hôte : elle appartient à un motif, un clip ou une table. */
class Field final : public juce::Slider
{
public:
    using Text = std::function<juce::String (double)>;
    Field (const char* name, double low, double high, double step, double home, Text t, const char* help, std::function<void (double)> use);
    void show (double v) { if (! isMouseButtonDown()) setValue (v, juce::dontSendNotification); }
};

/** Menu pour la même chose. */
class Pick final : public juce::ComboBox
{
public:
    Pick (const char* name, const std::vector<std::string>& items, const char* help, std::function<void (int)> use);
    void show (int i) { if (i + 1 != getSelectedId()) setSelectedId (i + 1, juce::dontSendNotification); }
};
class Check final : public juce::ToggleButton
{
public:
    Check (const char* name, const char* help, std::function<void (bool)> use) : juce::ToggleButton (name) { setTooltip (help); onClick = [this, act = std::move (use)] { act (getToggleState()); }; }
    void show (bool b) { setToggleState (b, juce::dontSendNotification); }
};

/** Les pas d'un motif : cinq bandes à dessiner à la souris. */
class ArpView final : public View
{
public:
    explicit ArpView (Processor& p) : View (p) { setTooltip ("Drag across a lane to draw it. Double-click puts a step back to normal"); }
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseDoubleClick (const juce::MouseEvent&) override;
    void select (int s) { slot = s; }
    std::function<void()> onEdit; // juste avant une modification
    enum Lane { play, key, shift, velocity, gate, chance, ratchet, laneCount };
    juce::Rectangle<float> cell (int lane, int step, int count) const;
private:
    juce::int64 state() const override { return shared::style::keyOf (plugin.drawings.load(), slot); }
    void follow() override; void touch (juce::Point<float>, bool first);
    shared::style::Layer drawing; int slot = 0, lane = -1; bool raising = true;
};

/** Le piano roll d'un clip et, dessous, la vélocité ou une piste d'automation de macro. */
class RollView final : public View
{
public:
    explicit RollView (Processor& p) : View (p)
    { setTooltip ("Click an empty spot to add a note, drag a note to move it, drag its end to stretch it. Shift-drag selects. Right-click deletes"); setWantsKeyboardFocus (true); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override; bool keyPressed (const juce::KeyPress&) override;
    void select (int s) { if (s == slot) return; slot = s; chosen.clear(); held = -1; centre(); repaint(); }
    void centre();
    std::function<void()> onEdit; float grid = 0.25f; int lane = 0; // 0 : vélocité, 1 à 8 : macros

    // Repères, publics pour les essais
    juce::Rectangle<float> roll() const { return getLocalBounds().toFloat().reduced (6).withTrimmedLeft (34).withTrimmedBottom (68); }
    juce::Rectangle<float> strip() const { return getLocalBounds().toFloat().reduced (6).withTrimmedLeft (34).removeFromBottom (60); }
    float xOf (double beat, const Phrase& c) const { return roll().getX() + (float) (beat / c.length) * roll().getWidth(); }
    float yOf (int note) const { return roll().getBottom() - (float) (note - low + 1) * roll().getHeight() / (float) rows; }
private:
    enum class Act { none, move, stretch, box, velocity, point };
    juce::int64 state() const override { return shared::style::keyOf (plugin.drawings.load(), slot, low, lane, grid, plugin.plain (playAt + play::root), plugin.plain (playAt + play::scale)); }
    void follow() override; float beatAt (float x, const Phrase& c) const { return (float) ((x - roll().getX()) / roll().getWidth()) * c.length; } int noteAt (float y) const { return low + (int) std::floor ((roll().getBottom() - y) * (float) rows / roll().getHeight()); }
    int find (juce::Point<float>, const Phrase&) const; float snap (float b) const { return grid > 0 ? std::round (b / grid) * grid : b; } void erase(); bool isChosen (int i) const { return std::find (chosen.begin(), chosen.end(), i) != chosen.end(); }
    static constexpr int rows = 30; shared::style::Layer drawing; int slot = -1, low = 48, held = -1; Act act = Act::none; std::vector<int> chosen, late; Phrase before; juce::Point<float> from; juce::Rectangle<float> box; bool touched = false; float wheel = 0;
};

/** Les douze emplacements d'une banque. */
class SlotRow final : public juce::Component, public juce::SettableTooltipClient
{
public:
    SlotRow (Processor& p, bool c) : plugin (p), clips (c) { setTooltip (c ? "Clips of this preset. Right-click to copy, paste or clear" : "Patterns of this preset. Right-click to copy, paste or clear"); setTitle (c ? "Clip" : "Arp pattern"); }
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void tick();
private:
    Processor& plugin; const bool clips; juce::int64 shown = -1;
};
}
