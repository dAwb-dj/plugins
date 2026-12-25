#pragma once
#include <ui/Zoom.h>

namespace shared::tests
{
/** Pour les images et les mesures : la taille retenue sur ce Mac n'est ni lue ni écrite. À appeler avant d'ouvrir un éditeur. */
inline void ownWindowFolder()
{
    style::Zoom::folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("dawb-window-tests");
    style::Zoom::folder.deleteRecursively();
}

/** Chaque taille proposée : la fenêtre suit, tout reste dans la scène, rien ne passe sous le bouton. Rend la fenêtre à 100 %. */
template <typename Check>
void windowSizes (juce::AudioProcessorEditor& editor, style::Zoom& zoom, Check&& check)
{
    auto fits = true, inside = true, clear = true;
    for (const auto size : style::Zoom::sizes)
    {
        zoom.set (size, false);
        fits = fits && editor.getWidth() == juce::roundToInt (size * (float) zoom.wide) && std::abs ((float) editor.getHeight() - size * (float) zoom.tall) <= 1.0f
                    && editor.getLocalArea (&zoom.stage, zoom.stage.getLocalBounds()).getWidth() <= editor.getWidth() + 1 && zoom.button.getButtonText() == juce::String (juce::roundToInt (size * 100)) + " %";
    }
    for (auto* c : zoom.stage.getChildren())
    {
        if (! c->isVisible()) continue;
        inside = inside && zoom.stage.getLocalBounds().contains (c->getBounds());
        clear = clear && (c == &zoom.button || dynamic_cast<juce::TooltipWindow*> (c) != nullptr || ! c->getBounds().intersects (zoom.button.getBounds()));
    }
    check (fits && ! editor.isResizable(), "Tailles de fenetre : les sept tailles, et aucune autre");
    check (inside && clear && ! zoom.button.getBounds().isEmpty(), "Tailles de fenetre : tout tient dans la fenetre, le bouton est degage");

    const juce::Rectangle<int> wideScreen (0, 0, 3 * zoom.wide, 3 * zoom.tall), tight (0, 0, zoom.wide + 20, zoom.tall + 89);
    check (juce::approximatelyEqual (zoom.sizeFor (wideScreen, 0), 1.0f) && juce::approximatelyEqual (zoom.sizeFor (wideScreen, 1.5f), 1.5f) && juce::approximatelyEqual (zoom.sizeFor (tight, 2.0f), 0.9f),
           "Tailles de fenetre : 100 % d'habitude, celle choisie ensuite, plus petite si l'ecran manque");
    zoom.set (0.75f, true); zoom.set (1.0f, false); zoom.open();
    check (juce::approximatelyEqual (style::Zoom::nearest (zoom.now()), zoom.sizeFor (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() != nullptr ? juce::Desktop::getInstance().getDisplays().getPrimaryDisplay()->userBounds.toNearestInt() : wideScreen, 0.75f)),
           "Tailles de fenetre : la taille choisie est retenue");
    style::Zoom::folder.deleteRecursively(); zoom.set (1.0f, false);
}
}
