#pragma once
#include "PlayView.h"
#include "Sketch.h"

namespace limaille
{
/** Ce que les vues de l'éditeur partagent : la table dessinée, l'image choisie, et le moment où elle part vers le synthé. */
struct Desk
{
    Sketch table; int frame = 0, version = 0; std::function<void()> before; std::function<void (bool last)> after;
    Sketch::Frame& now() { return table.frames[(size_t) juce::jlimit (0, (int) table.frames.size() - 1, frame)]; }
};

/** Un cycle, à dessiner à la main. */
class CycleView final : public View
{
public:
    CycleView (Processor& p, Desk& d) : View (p), desk (d) { setTooltip ("Draw one cycle of the wave. Shift draws a straight line from where you pressed"); setMouseCursor (juce::MouseCursor::CrosshairCursor); }
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override { desk.after (true); }
private:
    juce::int64 state() const override { return shared::style::keyOf (desk.version, desk.frame); } juce::Rectangle<float> screen() const { return getLocalBounds().toFloat().reduced (8, 10); }
    Desk& desk; juce::Point<float> last; Sketch::Frame start;
};
/** Les 64 premiers harmoniques, chacun une barre à tirer. */
class HarmonicView final : public View
{
public:
    HarmonicView (Processor& p, Desk& d) : View (p), desk (d) { setTooltip ("Drag the bars to set the first 64 harmonics. Right-drag removes them"); }
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override { desk.after (true); }
private:
    juce::int64 state() const override { return shared::style::keyOf (desk.version, desk.frame); } juce::Rectangle<float> screen() const { return getLocalBounds().toFloat().reduced (8, 10).withTrimmedBottom (12); }
    Desk& desk; std::vector<float> levels; juce::int64 read = -1;
};
/** Toutes les images de la table, en vignettes. */
class FrameStrip final : public View
{
public:
    FrameStrip (Processor& p, Desk& d) : View (p), desk (d) { setTooltip ("Click a frame to draw it, drag it to move it"); }
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override { if (moved) desk.after (true); moved = false; }
private:
    juce::int64 state() const override { return shared::style::keyOf (desk.version, desk.frame); } int at (float x) const { return juce::jlimit (0, (int) desk.table.frames.size() - 1, (int) ((x - 6) / wide())); }
    float wide() const { return juce::jmin (90.0f, ((float) getWidth() - 12) / (float) desk.table.frames.size()); } Desk& desk; bool moved = false;
};
}
