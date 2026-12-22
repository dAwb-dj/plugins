#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Style.h"
#include <utility>
#include <vector>

namespace shared
{
/** Preset d'usine. Valeurs dans l'unité du paramètre ; un paramètre absent prend sa valeur par défaut. */
struct Preset
{
    const char* category;
    const char* name;
    std::vector<std::pair<const char*, float>> values;
    std::vector<std::pair<const char*, const char*>> texts {}; // propriétés de l'état : dessins, noms. Absente du preset, elle est effacée
};

using PresetList = std::vector<Preset>;

/** Applique les presets aux paramètres et retient le dernier choisi dans l'état sauvegardé. */
class PresetBank
{
public:
    /** « kept » : paramètres qu'un preset ne touche jamais, comme un gain d'entrée calé sur le morceau. */
    PresetBank (juce::AudioProcessorValueTreeState& s, const PresetList& p, juce::StringArray kept = {})
        : state (s), presets (p), untouched (std::move (kept)) {}

    const PresetList& list() const { return presets; }
    juce::AudioProcessor& processor() const { return state.processor; }
    static juce::String nameOf (const Preset& p) { return juce::String::fromUTF8 (p.name); }

    void apply (int index)
    {
        const auto& preset = presets[(size_t) index];
        for (auto* p : parameters())
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (target (*p, preset));
            p->endChangeGesture();
        }
        for (const auto& name : textKeys())
        {
            const auto wanted = textOf (preset, name);
            if (wanted.isEmpty()) state.state.removeProperty (name, nullptr); else state.state.setProperty (name, wanted, nullptr);
        }
        state.state.setProperty (key, nameOf (preset), nullptr);
    }

    /** Dernier preset choisi, sinon le premier si les réglages y correspondent, sinon -1. */
    int current() const
    {
        const auto name = state.state.getProperty (key).toString();
        for (size_t i = 0; i < presets.size(); ++i)
            if (nameOf (presets[i]) == name) return (int) i;
        return ! presets.empty() && matches (0) ? 0 : -1;
    }

    bool matches (int index) const
    {
        for (auto* p : parameters())
            if (std::abs (p->getValue() - target (*p, presets[(size_t) index])) > 0.002f) return false;
        for (const auto& name : textKeys())
            if (state.state.getProperty (name).toString() != textOf (presets[(size_t) index], name)) return false;
        return true;
    }

    /** Pour les tests : paramètres inconnus, valeurs hors limites et noms en double. */
    juce::StringArray errors() const
    {
        juce::StringArray found, names;
        for (const auto& preset : presets)
        {
            if (names.contains (nameOf (preset))) found.add (nameOf (preset) + " : duplicate name");
            names.add (nameOf (preset));
            for (const auto& [id, value] : preset.values)
            {
                const auto* p = state.getParameter (id);
                if (p == nullptr) found.add (nameOf (preset) + " : " + id + " unknown");
                else if (! p->getNormalisableRange().getRange().contains (value)
                         && ! juce::approximatelyEqual (value, p->getNormalisableRange().end)) found.add (nameOf (preset) + " : " + id + " out of range");
            }
        }
        return found;
    }

private:
    juce::StringArray textKeys() const
    {
        juce::StringArray all;
        for (const auto& preset : presets) for (const auto& [name, value] : preset.texts) all.addIfNotAlreadyThere (name);
        return all;
    }
    static juce::String textOf (const Preset& preset, const juce::String& wanted)
    {
        for (const auto& [name, value] : preset.texts) if (wanted == name) return juce::String::fromUTF8 (value);
        return {};
    }
    std::vector<juce::RangedAudioParameter*> parameters() const
    {
        std::vector<juce::RangedAudioParameter*> all;
        for (auto* p : state.processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p); ranged != nullptr && state.getParameter (ranged->paramID) == ranged
                && ! untouched.contains (ranged->paramID))
                all.push_back (ranged);
        return all;
    }

    static float target (const juce::RangedAudioParameter& p, const Preset& preset)
    {
        for (const auto& [id, value] : preset.values)
            if (p.paramID == id) return p.convertTo0to1 (value);
        return p.getDefaultValue();
    }

    inline static const juce::Identifier key { "preset" };
    juce::AudioProcessorValueTreeState& state;
    const PresetList& presets;
    const juce::StringArray untouched;
};

/** Menu des presets par catégorie, avec précédent et suivant. Un point signale des réglages modifiés. */
class PresetBar final : public juce::Component, private juce::Timer, private juce::AudioProcessorParameter::Listener, private juce::AsyncUpdater
{
public:
    PresetBar (juce::AudioProcessorValueTreeState& state, const PresetList& presets, juce::StringArray kept = {}) : bank (state, presets, std::move (kept))
    {
        std::vector<std::pair<juce::String, juce::String>> items;
        for (const auto& preset : presets) items.emplace_back (juce::String::fromUTF8 (preset.category), PresetBank::nameOf (preset));
        style::fillByFamily (menu, items);
        menu.setTextWhenNothingSelected ("Presets");
        menu.onChange = [this] { if (const auto item = menu.getSelectedId(); item > 0) { shown = item; choose (item - 1); } };
        previous.onClick = [this] { step (-1); };
        next.onClick = [this] { step (1); };
        previous.setTitle (juce::String ("Previous preset"));
        next.setTitle ("Next preset");
        for (juce::Component* c : std::initializer_list<juce::Component*> { &previous, &menu, &next }) addAndMakeVisible (c);
        refresh();
        // Remis à jour quand un réglage bouge, plutôt que cinq fois par seconde ; un passage par seconde rattrape le reste.
        for (auto* p : state.processor.getParameters()) p->addListener (this);
        startTimer (1000);
    }

    ~PresetBar() override
    {
        for (auto* p : bank.processor().getParameters()) p->removeListener (this);
        cancelPendingUpdate();
    }

    void refresh()
    {
        // Un choix fait dans le menu n'arrive qu'un instant plus tard : d'ici là, ne pas remettre l'ancien par-dessus.
        if (menu.isPopupActive() || menu.getSelectedId() != shown) return;
        const auto index = bank.current();
        if (index >= 0 && bank.matches (index)) menu.setSelectedId (index + 1, juce::dontSendNotification);
        else menu.setText (index < 0 ? juce::String() : PresetBank::nameOf (bank.list()[(size_t) index]) + juce::String::fromUTF8 (" •"), juce::dontSendNotification);
        shown = menu.getSelectedId();
    }

    void resized() override
    {
        auto area = getLocalBounds();
        previous.setBounds (area.removeFromLeft (area.getHeight()));
        next.setBounds (area.removeFromRight (area.getHeight()));
        menu.setBounds (area.reduced (4, 0));
    }

private:
    void timerCallback() override { refresh(); }
    void handleAsyncUpdate() override { refresh(); }
    void parameterValueChanged (int, float) override { triggerAsyncUpdate(); }
    void parameterGestureChanged (int, bool) override {}
    void choose (int index) { bank.apply (index); refresh(); }
    void step (int direction)
    {
        const auto count = (int) bank.list().size(), index = bank.current();
        choose (index < 0 ? 0 : (index + direction + count) % count);
    }

    PresetBank bank;
    juce::ComboBox menu;
    int shown = 0; // ce que le menu affichait en dernier de notre fait
    juce::TextButton previous { "<" }, next { ">" };
};
}
