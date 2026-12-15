#pragma once
#include "Style.h"

namespace shared::style
{
/** Petit sélecteur à segments, relié à un paramètre à choix : un clic choisit, le segment actif prend la couleur du plugin. */
class Choice final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Choice (juce::AudioProcessorValueTreeState& state, const char* parameter, const Theme& t, juce::String help)
        : theme (&t), attachment (*state.getParameter (parameter), [this] (float v) { selected = juce::roundToInt (v); repaint(); })
    {
        if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (state.getParameter (parameter))) names = p->choices;
        setTooltip (std::move (help));
        setTitle (state.getParameter (parameter)->getName (64));
        attachment.sendInitialUpdate();
    }

    /** Pour un plugin dont la couleur change (les modes de Vernis). Le thème doit vivre plus longtemps que le sélecteur. */
    void setTheme (const Theme& t) { theme = &t; repaint(); }

    void paint (juce::Graphics& g) override
    {
        const auto& theme = *this->theme;
        const auto area = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (theme.night.withAlpha (0.7f));
        g.fillRoundedRectangle (area, 6);
        g.setColour (theme.seam);
        g.drawRoundedRectangle (area, 6, 1);
        const auto each = area.getWidth() / (float) juce::jmax (1, names.size());
        g.setFont (font (12.0f, true));
        for (int i = 0; i < names.size(); ++i)
        {
            const auto cell = area.withX (area.getX() + each * (float) i).withWidth (each);
            if (i == selected)
            {
                g.setColour (theme.accent);
                g.fillRoundedRectangle (cell.reduced (2), 4.5f);
            }
            g.setColour (i == selected ? theme.night : i == hovered ? theme.text : theme.soft);
            g.drawText (names[i], cell, juce::Justification::centred);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { setHovered (cellAt (e.x)); }
    void mouseExit (const juce::MouseEvent&) override { setHovered (-1); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        const auto i = cellAt (e.x);
        if (i >= 0 && i != selected) attachment.setValueAsCompleteGesture ((float) i);
    }

private:
    int cellAt (int x) const { return names.isEmpty() ? -1 : juce::jlimit (0, names.size() - 1, x * names.size() / juce::jmax (1, getWidth())); }
    void setHovered (int i) { if (i != hovered) { hovered = i; repaint(); } }

    const Theme* theme;
    juce::StringArray names;
    int selected = 0, hovered = -1;
    juce::ParameterAttachment attachment;
};
}
