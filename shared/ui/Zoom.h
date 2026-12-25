#pragma once
#include "Style.h"

namespace shared::style
{
/** Taille de fenêtre au choix, commune aux plugins. L'interface est dessinée une fois pour toutes à sa taille de référence sur « stage »,
    qui grandit ou rétrécit d'un bloc. Un bouton propose quelques tailles fixes, et la taille choisie se retient sur ce Mac.

    L'éditeur pose ses composants sur « stage » et non sur lui-même, dessine son fond dans « draw » et ce qui passe par-dessus dans « over »,
    appelle « open » à la fin de son constructeur et « resized » dans le sien. « usual » est la taille d'ouverture tant que rien n'est retenu. */
class Zoom
{
public:
    struct Stage final : juce::Component
    {
        std::function<void (juce::Graphics&)> draw, over;
        void paint (juce::Graphics& g) override { if (draw) draw (g); }
        void paintOverChildren (juce::Graphics& g) override { if (over) over (g); }
    };

    Zoom (juce::AudioProcessorEditor& e, int referenceWidth, int referenceHeight, juce::String pluginName, float usual = 1.25f) : wide (referenceWidth), tall (referenceHeight), editor (e), name (std::move (pluginName)), first (usual)
    {
        stage.setComponentID ("stage"); stage.setOpaque (true); stage.setBounds (0, 0, wide, tall); editor.addAndMakeVisible (stage);
        button.setTitle ("Window size"); button.setTooltip ("Window size"); button.onClick = [this] { showMenu(); };
    }

    static constexpr float sizes[] { 0.5f, 0.75f, 0.9f, 1.0f, 1.25f, 1.5f, 2.0f };

    /** Ouvre la fenêtre à la taille retenue sur ce Mac, ou à celle qui convient à l'écran. */
    void open()
    {
        const auto xml = juce::parseXML (file()); editor.setResizable (false, false);
        chosen = xml != nullptr ? (float) xml->getDoubleAttribute ("size") : 0.0f; set (sizeFor (screen(), chosen), false);
    }
    /** Une fenêtre qui se déplie : nouvelle hauteur de référence, à la taille choisie si l'écran le permet. */
    void reshape (int referenceHeight) { tall = referenceHeight; stage.setBounds (0, 0, wide, tall); set (sizeFor (screen(), chosen), false); }
    void resized()
    { stage.setTransform (juce::AffineTransform::scale (juce::jmin ((float) editor.getWidth() / (float) wide, (float) editor.getHeight() / (float) tall))); button.setButtonText (percent (now())); }

    float now() const { return (float) editor.getWidth() / (float) wide; }
    void set (float scale, bool remember) { editor.setSize (juce::roundToInt (scale * (float) wide), (int) std::ceil (scale * (float) tall - 0.001f)); if (remember) { chosen = scale; keep(); } }

    /** La plus grande des tailles proposées qui ne dépasse ni la demande ni l'écran, bandeau de l'hôte compris. Sans demande : la taille habituelle au plus.
        Une ancienne taille libre rejoint la taille proposée la plus proche. */
    static float nearest (float wanted) { auto best = sizes[0]; for (const auto z : sizes) if (std::abs (z - wanted) < std::abs (best - wanted)) best = z; return best; }
    float sizeFor (juce::Rectangle<int> area, float wanted) const
    {
        const auto room = juce::jmin ((float) (area.getWidth() - 20) / (float) wide, (float) (area.getHeight() - 90) / (float) tall), most = wanted > 0 ? nearest (wanted) : first;
        auto best = sizes[0]; for (const auto z : sizes) if (z <= most + 0.001f && z <= room) best = z; return best;
    }

    Stage stage; juce::TextButton button; const int wide; int tall;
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
        for (const auto z : sizes) { const auto roomy = z <= fits + 0.001f; m.addItem (percent (z) + (roomy ? "" : ", larger than this screen"), roomy, std::abs (z - now()) < 0.005f, [this, z] { set (z, true); }); }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (button).withParentComponent (&stage).withStandardItemHeight (26));
    }

    juce::AudioProcessorEditor& editor; const juce::String name; const float first; float chosen = 0;
};
}
