#pragma once
#include "Processor.h"
#include <functional>

namespace limaille
{
using shared::style::font;
using shared::style::glow;

/** Graphite et bleu acier. « spark » est la couleur de tout ce qui module : l'étincelle de la meule. */
inline const shared::style::Theme palette { juce::Colour (0xff0b0d10), juce::Colour (0xff20262d), juce::Colour (0xff14181d), juce::Colour (0xff4d5865), juce::Colour (0xff343d47),
                                          juce::Colour (0xffeef2f6), juce::Colour (0xff9ba8b5), juce::Colour (0xff86b4dc),
                                          juce::Colour (0xff5c6976), juce::Colour (0xff363f49), juce::Colour (0xff191d23) };
inline const juce::Colour spark { 0xffff9d5c };

/** Où poser un menu : dans la fenêtre du plugin, à sa taille du moment. */
inline juce::Component* menuHome (juce::Component& c) { for (auto* p = &c; p != nullptr; p = p->getParentComponent()) if (p->getComponentID() == "stage") return p; return c.getTopLevelComponent(); }

struct Look final : shared::style::Look
{
    Look() : shared::style::Look (palette) {}
    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = shared::style::Look::createSliderTextBox (s);
        l->setFont (font (12.0f)); l->setMinimumHorizontalScale (0.75f); l->setBorderSize ({});
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        return l;
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (12.5f); }
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label& label) override { return shared::style::Look::getOptionsForComboBoxPopupMenu (box, label).withParentComponent (menuHome (box)); }
    juce::Font getTextButtonFont (juce::TextButton& b, int) override { return font (b.getProperties().contains ("tab") ? 14.0f : 12.0f, true); }
    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto area = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f);
        g.setColour (palette.night.withAlpha (0.65f)); g.fillRoundedRectangle (area, 5);
        g.setColour (box.isMouseOver (true) ? palette.edge : palette.seam); g.drawRoundedRectangle (area, 5, 1);
        juce::Path arrow; const auto x = (float) w - 11, y = (float) h * 0.5f; arrow.startNewSubPath (x - 3, y - 1.5f); arrow.lineTo (x, y + 1.5f); arrow.lineTo (x + 3, y - 1.5f);
        g.setColour (palette.soft); g.strokePath (arrow, juce::PathStrokeType (1.4f));
    }
    /** Une ligne qui porte une icône la montre en large, à la couleur d'accent quand elle est choisie. */
    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool separator, bool active, bool lit, bool ticked, bool sub, const juce::String& text, const juce::String& keys, const juce::Drawable* icon, const juce::Colour* colour) override
    {
        if (icon == nullptr) { shared::style::Look::drawPopupMenuItem (g, area, separator, active, lit, ticked, sub, text, keys, icon, colour); return; }
        auto r = area.reduced (1); if (lit) { g.setColour (palette.seam); g.fillRect (r); }
        r.removeFromLeft (6); icon->drawWithin (g, r.removeFromLeft (30).toFloat().reduced (0, 4), juce::RectanglePlacement::centred, 1); r.removeFromLeft (8);
        g.setColour (ticked ? palette.accent : palette.text); g.setFont (getPopupMenuFont()); g.drawFittedText (text, r, juce::Justification::centredLeft, 1);
    }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override { label.setBounds (4, 0, box.getWidth() - 20, box.getHeight()); label.setFont (font (12.5f)); label.setMinimumHorizontalScale (0.75f); }
    /** Barre fine : le nom à gauche, la valeur à droite, le niveau en fond. */
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float, float, float, juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (0.5f);
        g.setColour (palette.night.withAlpha (0.65f)); g.fillRoundedRectangle (area, 5);
        const auto at = (float) s.valueToProportionOfLength (s.getValue()), zero = s.getMinimum() < 0 ? (float) s.valueToProportionOfLength (0) : 0.0f;
        {
            juce::Graphics::ScopedSaveState keep (g); juce::Path round; round.addRoundedRectangle (area, 5); g.reduceClipRegion (round);
            g.setColour (palette.accent.withAlpha (0.32f)); g.fillRect (area.withX (area.getX() + area.getWidth() * juce::jmin (at, zero)).withWidth (area.getWidth() * std::abs (at - zero)));
        }
        g.setColour (palette.seam); g.drawRoundedRectangle (area, 5, 1);
        g.setFont (font (12.0f)); const auto text = area.reduced (5, 0); auto value = s.getTextFromValue (s.getValue());
        if (s.getProperties().contains ("bare")) value = value.upToFirstOccurrenceOf (" ", false, false).replace (".0", "");
        g.setColour (palette.soft); g.drawText (s.getName(), text, juce::Justification::centredLeft, false);
        g.setColour (palette.text); g.drawText (value, text, juce::Justification::centredRight, false);
    }
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        const auto area = b.getLocalBounds().toFloat(); const auto on = b.getToggleState();
        const auto track = area.withSizeKeepingCentre (24, 13).withX (area.getX());
        g.setColour (on ? palette.accent : over ? palette.soft : palette.seam); g.fillRoundedRectangle (track, 6.5f);
        g.setColour (palette.text); g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre ({ on ? track.getRight() - 6.5f : track.getX() + 6.5f, track.getCentreY() }));
        g.setColour (on ? palette.text : palette.soft); g.setFont (font (b.getProperties().contains ("title") ? 14.0f : 12.0f, b.getProperties().contains ("title")));
        g.drawText (b.getButtonText(), area.withLeft (track.getRight() + 6), juce::Justification::centredLeft, false);
    }
};

/** Bouton ou barre relié à un paramètre. Reçoit une source glissée ; l'anneau d'étincelles montre l'étendue des modulations. */
class Control final : public juce::Component, public juce::DragAndDropTarget
{
public:
    enum class Kind { knob, bar };
    Control (Processor& p, int index, juce::String title, Kind k = Kind::knob);
    ~Control() override { dial.setLookAndFeel (nullptr); }
    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void refresh (bool matrixChanged);
    void retext() { dial.updateText(); }
    /** Une autre façon d'écrire la valeur, et de la relire quand on la tape. */
    void speak (std::function<juce::String (double)> write, std::function<double (const juce::String&)> read) { dial.textFromValueFunction = std::move (write); dial.valueFromTextFunction = std::move (read); dial.updateText(); }
    /** Une source est en train d'être glissée : le réglage montre qu'il peut la recevoir. */
    void invite (bool on) { if (target() == 0 || on == invited) return; invited = on; repaint(); }
    /** Barre étroite : la valeur sans son unité. */
    void bare() { dial.getProperties().set ("bare", true); }

    bool isInterestedInDragSource (const SourceDetails& d) override { return target() > 0 && d.description.isInt(); }
    void itemDragEnter (const SourceDetails&) override { aimed = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { aimed = false; repaint(); }
    void itemDropped (const SourceDetails& d) override { aimed = false; plugin.connect ((int) d.description, target(), 0.25f); repaint(); }

private:
    struct Dial final : juce::Slider
    {
        explicit Dial (Control& c) : owner (c) {}
        void mouseDown (const juce::MouseEvent& e) override;
        void mouseDrag (const juce::MouseEvent& e) override;
        void mouseUp (const juce::MouseEvent& e) override;
        Control& owner; int deep = -1; float before = 0; bool menu = false;
    };
    /** Le point orange à côté d'un bouton modulé : le tirer règle la quantité de la dernière liaison, comme Alt sur le bouton. */
    struct Depth final : juce::Component, juce::SettableTooltipClient
    {
        explicit Depth (Control& c) : owner (c) { setTitle ("Modulation depth"); setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
        void paint (juce::Graphics&) override; void mouseEnter (const juce::MouseEvent&) override { owner.say (true); } void mouseExit (const juce::MouseEvent& e) override { if (! e.mods.isLeftButtonDown()) owner.say (false); }
        void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override;
        Control& owner; int slot = -1; float before = 0;
    };
    void say (bool); int target() const { return specs()[(size_t) param].target; }
    void showMenu();
    void ring (juce::Graphics&);

    juce::SharedResourcePointer<Look> look; // la case de valeur se construit avec le style, donc avant d'entrer dans la fenêtre
    Processor& plugin; const int param; const Kind kind; const juce::String title;
    Dial dial { *this }; Depth depth { *this }; bool invited = false, telling = false;
    std::unique_ptr<juce::SliderParameterAttachment> attachment;
    std::vector<int> slots; float low = 0, high = 0; bool aimed = false; juce::int64 shown = 0;
};

/** Menu déroulant relié à un paramètre à choix (ou à la cible d'une ligne de matrice). */
class Menu final : public juce::ComboBox
{
public:
    enum class Content { choices, sources, targets };
    Menu (Processor& p, int index, Content c = Content::choices);
    void fillTargets (Processor&);
    /** Choix suivant ou précédent, dans l'ordre du menu. */
    void step (int way) { if (const auto n = getNumItems(); n > 0) setSelectedItemIndex ((getSelectedItemIndex() + way + n) % n, juce::sendNotificationSync); }
private:
    juce::ParameterAttachment attachment;
};

struct Toggle final : juce::ToggleButton
{
    Toggle (Processor& p, int index, const juce::String& text, bool title = false) : juce::ToggleButton (text), attachment (p.parameter (index), *this)
    { if (title) getProperties().set ("title", true); setTitle (p.parameter (index).getName (64)); }
    juce::ButtonParameterAttachment attachment;
};

/** Une source envoyée ou non dans un filtre. Lit et écrit le chemin de la source : les deux filtres, un seul, ou aucun. */
class RouteBox final : public juce::Button
{
public:
    RouteBox (Processor&, int route, int filter, const juce::String& text);
    void paintButton (juce::Graphics&, bool, bool) override; void clicked() override;
private:
    Processor& plugin; const int param, number; bool lit = false; juce::ParameterAttachment link;
};

/** Dessin d'un cycle, ramené dans « area », avec ses fronts de début et de fin. */
juce::Path waveIcon (const std::vector<double>& cycle, juce::Rectangle<float> area);

/** Les formes du sub, une par bouton. */
class ShapeGrid final : public juce::Component
{
public:
    explicit ShapeGrid (Processor&); void resized() override;
private:
    struct Shape final : juce::Button { Shape (int); void paintButton (juce::Graphics&, bool, bool) override; const std::vector<double> cycle; };
    juce::OwnedArray<Shape> shapes; juce::ParameterAttachment link;
};

/** Étiquette d'une source de modulation : un clic la choisit, on la glisse sur un réglage pour l'y relier. */
class Chip final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Chip (int s, juce::String t) : source (s), text (std::move (t)) { setTooltip ("Drag onto any knob to make it move"); setTitle (text); setMouseCursor (juce::MouseCursor::DraggingHandCursor); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { if (onPick) onPick(); } void mouseEnter (const juce::MouseEvent&) override { repaint(); } void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDrag (const juce::MouseEvent& e) override
    { if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this); c != nullptr && e.getDistanceFromDragStart() > 4 && ! c->isDragAndDropActive()) c->startDragging (source, this); }
    void setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }
    void setSelected (bool s) { if (s != selected) { selected = s; repaint(); } }
    void setUses (int n) { if (n != uses) { uses = n; repaint(); } }
    std::function<void()> onPick;
    const int source;
private:
    juce::String text; bool selected = false; int uses = 0;
};
}
