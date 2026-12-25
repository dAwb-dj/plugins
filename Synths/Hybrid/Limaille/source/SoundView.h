#pragma once
#include "Views.h"

namespace limaille
{
/** Ce que lit un moteur à enregistrement : la forme du son avec ses repères à tirer, la carte des zones d'un instrument,
    ou la courbe du filtre spectral. */
class SoundView final : public View
{
public:
    SoundView (Processor&, int osc, Kind);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void showSieve (bool);
    bool sieveShown() const { return sieve; }
private:
    juce::int64 state() const override;
    juce::Rectangle<float> screen() const { return getLocalBounds().toFloat().reduced (6, 5); }
    float get (int k) const { return plugin.plain (srcParam (index, k)); }
    void hint();
    void drawSound (Canvas&, const Material&); void drawZones (Canvas&, const Material&); void drawSieve (Canvas&, const Material*);
    int markerNear (float x) const; int pointNear (juce::Point<float>, const Shape&) const;

    const int index; const Kind kind; bool sieve = false; int held = -1; std::vector<float> heights;
    Canvas canvas;
};

class Picker;
/** Toutes les ondes d'un coup d'oeil, avec leur dessin, et une recherche en haut. Un clic choisit et referme ; les flèches font essayer sans refermer. */
class WavePanel final : public juce::Component, public juce::KeyListener
{
public:
    WavePanel (Processor&, Picker&, int osc); ~WavePanel() override { search.removeKeyListener (this); }
    /** « under » : le bouton d'où le panneau descend, dans la fenêtre. */
    void open (juce::Component& home, juce::Rectangle<int> under); void close();
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseMove (const juce::MouseEvent&) override; void mouseExit (const juce::MouseEvent&) override { aim (-1); }
    /** Les tables montrées, dans l'ordre de l'écran, et la place de chacune. */
    const std::vector<int>& tables() const { return found; } juce::Rectangle<int> placeOf (int row) const { return spots[(size_t) row]; }
    static bool matches (int table, const char* group, const juce::String& typed);
    using juce::Component::keyPressed; bool keyPressed (const juce::KeyPress&, juce::Component*) override;
    juce::TextEditor search;
private:
    void refresh(); void aim (int row); int now() const; int best() const;
    static constexpr int columns = 5, wide = 166, high = 25;
    Processor& plugin; Picker& picker; const int index; juce::Rectangle<int> box; std::vector<int> found; std::vector<juce::Rectangle<int>> spots; std::vector<std::pair<juce::String, juce::Rectangle<int>>> headings; int over = -1; bool walked = false;
    juce::TextButton file { "Open a wavetable..." }, finder { "Show in Finder" }, sample { "Use as a sample" };
};

/** Le nom de l'onde ou du son, qui ouvre de quoi en choisir un autre. */
class Picker final : public juce::Button
{
public:
    Picker (Processor&, int osc);
    void tick();
    void paintButton (juce::Graphics&, bool over, bool down) override;
    void clicked() override { showMenu(); }
    /** Rang d'une table ou d'un son d'usine. */
    void choose (int factory);
    /** Onde ou son suivant, dans l'ordre du menu. */
    void step (int way);
    juce::PopupMenu menu(); void browse (bool asTable); juce::File ownFile() const;
    WavePanel* panel() const { return waves.get(); }
private:
    void showMenu();
    Processor& plugin; const int index; juce::String shown; bool lost = false; juce::int64 key = -1; std::unique_ptr<juce::FileChooser> chooser; std::unique_ptr<WavePanel> waves;
};

/** Une déformation et ce qu'elle écoute, dans un seul menu : « FM (Sub) », « Bend + ». */
class WarpMenu final : public juce::Button
{
public:
    WarpMenu (Processor&, int osc, int which, bool wavetable, bool spectral);
    void paintButton (juce::Graphics&, bool over, bool down) override; void clicked() override;
    /** « from » : rang dans warpSources, ignoré par les déformations qui n'écoutent rien. */
    void choose (Warp, int from); juce::PopupMenu menu(); juce::String text() const;
private:
    bool usable (Warp) const;
    Processor& plugin; const int index, which; const bool wavetable, spectral; juce::OwnedArray<juce::ParameterAttachment> links;
};
}
