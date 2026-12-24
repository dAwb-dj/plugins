#pragma once
#include "Style.h"

namespace shared::style
{
/** Taille de fenêtre réglable, commune aux plugins. L'interface est dessinée une fois pour toutes à sa taille de référence sur « stage »,
    qui grandit ou rétrécit d'un bloc. Un bouton propose 50 à 200 %, le coin de la fenêtre se tire, et la taille se retient sur ce Mac.

    L'éditeur pose ses composants sur « stage » et non sur lui-même, dessine son fond dans « draw », appelle « open » à la fin de son
    constructeur, « resized » dans le sien, et « tick » depuis son minuteur. */
class Zoom
{
public:
    struct Stage final : juce::Component { std::function<void (juce::Graphics&)> draw; void paint (juce::Graphics& g) override { if (draw) draw (g); } };

    Zoom (juce::AudioProcessorEditor& e, int referenceWidth, int referenceHeight, juce::String pluginName) : wide (referenceWidth), tall (referenceHeight), editor (e), name (std::move (pluginName))
    {
        stage.setComponentID ("stage"); stage.setBounds (0, 0, wide, tall); editor.addAndMakeVisible (stage);
        button.setTitle ("Window size"); button.setTooltip ("Window size. You can also drag the bottom right corner"); button.onClick = [this] { showMenu(); };
    }

    /** Ouvre la fenêtre à la taille retenue sur ce Mac, ou à celle qui convient à l'écran. */
    void open()
    {
        const auto xml = juce::parseXML (file()); editor.setResizable (true, true); editor.getConstrainer()->setFixedAspectRatio ((double) wide / tall); editor.setResizeLimits (wide / 2, tall / 2, wide * 2, tall * 2);
        set (sizeFor (screen(), xml != nullptr ? (float) xml->getDoubleAttribute ("size") : 0.0f), false); ready = true;
    }
    void resized()
    {
        stage.setTransform (juce::AffineTransform::scale (juce::jmin ((float) editor.getWidth() / (float) wide, (float) editor.getHeight() / (float) tall))); button.setButtonText (percent (now()));
        if (ready) moved = true; // tirée par le coin : écrite une fois la souris relâchée
    }
    void tick() { if (moved && ! juce::Component::isMouseButtonDownAnywhere()) { moved = false; keep(); } }

    float now() const { return (float) editor.getWidth() / (float) wide; }
    void set (float scale, bool remember)
    { const auto was = ready; ready = false; editor.setSize (juce::roundToInt (scale * (float) wide), juce::roundToInt (scale * (float) tall)); ready = was; if (remember) keep(); }

    /** La taille demandée si elle tient sous le bandeau de l'hôte, sinon la plus grande qui tient. Sans demande : à l'aise sur l'écran, 125 % au plus. */
    float sizeFor (juce::Rectangle<int> area, float wanted) const
    {
        const auto fits = juce::jlimit (0.5f, 2.0f, juce::jmin ((float) (area.getWidth() - 20) / (float) wide, (float) (area.getHeight() - 90) / (float) tall));
        // Sans demande, une taille ronde : à 100 %, les images gardées tombent pile sur les pixels et l'interface coûte le moins cher à dessiner.
        return wanted > 0 ? juce::jlimit (0.5f, fits, wanted) : fits >= 1.25f ? 1.25f : fits >= 1 ? 1.0f : fits;
    }

    Stage stage; juce::TextButton button; const int wide, tall;
    static inline juce::File folder; // les tests écrivent ailleurs

private:
    static juce::String percent (float s) { return juce::String (juce::roundToInt (s * 100)) + " %"; }
    juce::File file() const { return (folder != juce::File() ? folder : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Application Support/dAwb")).getChildFile (name + " window.xml"); }
    void keep() const { juce::XmlElement xml ("WINDOW"); xml.setAttribute ("size", now()); if (file().getParentDirectory().createDirectory()) xml.writeTo (file()); }
    /** L'écran où se trouve la souris, donc celui où la fenêtre vient de s'ouvrir. */
    juce::Rectangle<int> screen() const
    {
        const auto& all = juce::Desktop::getInstance().getDisplays(); const auto* d = all.getDisplayForPoint (juce::Desktop::getMousePosition().toFloat());
        if (d == nullptr) d = all.getPrimaryDisplay(); return d != nullptr ? d->userBounds.toNearestInt() : juce::Rectangle<int> (wide + 20, tall + 90);
    }
    void showMenu()
    {
        juce::PopupMenu m; const auto fits = sizeFor (screen(), 2.0f); m.addSectionHeader ("Window size");
        for (const auto z : { 0.5f, 0.75f, 1.0f, 1.25f, 1.5f, 2.0f })
        { const auto roomy = z <= fits + 0.001f; m.addItem (percent (z) + (roomy ? "" : ", larger than this screen"), roomy, std::abs (z - now()) < 0.005f, [this, z] { set (z, true); }); }
        m.addSeparator(); m.addItem ("Fill this screen", [this, fits] { set (fits, true); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (button).withParentComponent (&stage).withStandardItemHeight (26));
    }

    juce::AudioProcessorEditor& editor; const juce::String name; bool ready = false, moved = false;
};
}
