#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <map>

namespace limaille
{
/** Annuler et rétablir, pour tout ce que la main change : boutons, menus, dessins, motifs, clips, tables et presets.

    Un pas ne garde que ce qui a bougé, avant et après. L'automation de l'hôte passe sans geste : elle n'entre jamais dans l'historique.
    Tout se joue dans le thread de l'interface ; seul « forget » peut venir d'ailleurs. */
class History final : private juce::AudioProcessorParameter::Listener
{
public:
    History (juce::AudioProcessorValueTreeState& s, const std::vector<juce::RangedAudioParameter*>& p) : state (s), parameters (p) {}
    ~History() override { for (auto* p : parameters) p->removeListener (this); }
    void start() { for (auto* p : parameters) p->addListener (this); resync(); }

    /** L'hôte vient de charger un projet : l'ancien passé n'a plus de sens. */
    void forget() { stale = true; }
    /** Un dessin, un nom ou un son a changé dans l'état. */
    void text (const juce::Identifier& name)
    {
        if (! here()) return; refresh(); const auto after = state.state.getProperty (name); auto& known = texts[name.toString()]; if (known == after) return; const auto before = known; known = after; if (busy) return;
        const auto [it, fresh] = open.texts.try_emplace (name.toString(), before, after); if (! fresh) it->second.second = after; touched = juce::Time::getMillisecondCounter();
    }
    /** Ferme le pas en cours une fois la main levée. À appeler régulièrement. */
    void tick (bool pressed) { refresh(); if (gestures <= 0 && ! pressed && ! open.empty() && juce::Time::getMillisecondCounter() - touched > 300) settle(); }

    /** Un changement d'un bloc, comme un preset : un seul pas, quoi qu'il touche. */
    template <typename Do> void whole (const juce::String& name, Do&& change) { settle(); auto s = compare (change); s.name = name; push (std::move (s)); }
    /** Suite automatique du dernier pas : les réglages qu'un son apporte en arrivant s'annulent avec lui. */
    template <typename Do> void join (Do&& change)
    {
        settle(); auto s = compare (change); if (past.empty() || ! future.empty()) return; auto& last = past.back();
        for (const auto& [i, v] : s.values) { const auto [it, fresh] = last.values.try_emplace (i, v); if (! fresh) it->second.second = v.second; } for (const auto& [n, v] : s.texts) { const auto [it, fresh] = last.texts.try_emplace (n, v); if (! fresh) it->second.second = v.second; }
    }
    /** Un changement qui ne s'annule pas : le nom du preset qu'on vient d'enregistrer. */
    template <typename Do> void quiet (Do&& change) { settle(); compare (change); }

    bool canUndo() { refresh(); return ! past.empty() || moved (open); }
    bool canRedo() { refresh(); return ! future.empty() && ! moved (open); }
    juce::String undoName() const { return moved (open) ? nameOf (open) : past.empty() ? juce::String() : nameOf (past.back()); }
    juce::String redoName() const { return future.empty() ? juce::String() : nameOf (future.back()); }
    bool undo() { settle(); if (past.empty()) return false; auto s = std::move (past.back()); past.pop_back(); apply (s, true); future.push_back (std::move (s)); return true; }
    bool redo() { settle(); if (future.empty()) return false; auto s = std::move (future.back()); future.pop_back(); apply (s, false); past.push_back (std::move (s)); return true; }
    std::function<juce::String (int)> title; // nom d'un réglage

private:
    struct Step
    {
        std::map<int, std::pair<float, float>> values; std::map<juce::String, std::pair<juce::var, juce::var>> texts; juce::String name;
        bool empty() const { return values.empty() && texts.empty(); }
    };
    static bool here() { return juce::MessageManager::existsAndIsCurrentThread(); }
    static bool moved (const Step& s) { for (const auto& [i, v] : s.values) if (! juce::exactlyEqual (v.first, v.second)) return true; for (const auto& [n, v] : s.texts) if (v.first != v.second) return true; return false; }

    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int i, bool begins) override
    {
        if (! here() || busy || ! juce::isPositiveAndBelow (i, (int) parameters.size())) return; refresh(); const auto v = parameters[(size_t) i]->getValue();
        if (begins) { ++gestures; open.values.try_emplace (i, v, v); return; }
        gestures = juce::jmax (0, gestures - 1); if (const auto it = open.values.find (i); it != open.values.end()) it->second.second = v; touched = juce::Time::getMillisecondCounter();
    }
    void refresh() { if (stale.exchange (false)) { past.clear(); future.clear(); open = {}; gestures = 0; resync(); } }
    void resync() { texts.clear(); const auto& t = state.state; for (int i = 0; i < t.getNumProperties(); ++i) texts[t.getPropertyName (i).toString()] = t[t.getPropertyName (i)]; }
    void settle()
    {
        refresh(); auto s = std::move (open); open = {}; for (auto& [i, v] : s.values) if (gestures > 0) v.second = parameters[(size_t) i]->getValue(); push (std::move (s));
    }
    void push (Step s)
    {
        for (auto it = s.values.begin(); it != s.values.end();) it = juce::exactlyEqual (it->second.first, it->second.second) ? s.values.erase (it) : std::next (it);
        for (auto it = s.texts.begin(); it != s.texts.end();) it = it->second.first == it->second.second ? s.texts.erase (it) : std::next (it);
        if (s.empty()) return; future.clear(); past.push_back (std::move (s)); if (past.size() > 100) past.erase (past.begin());
    }
    template <typename Do> Step compare (Do&& change)
    {
        std::vector<float> before; for (auto* p : parameters) before.push_back (p->getValue()); resync(); const auto old = texts; busy = true; change(); busy = false; resync();
        Step s; for (size_t i = 0; i < before.size(); ++i) if (const auto v = parameters[i]->getValue(); ! juce::exactlyEqual (v, before[i])) s.values[(int) i] = { before[i], v };
        for (const auto& [n, v] : old) if (const auto it = texts.find (n); it == texts.end() || it->second != v) s.texts[n] = { v, it == texts.end() ? juce::var() : it->second };
        for (const auto& [n, v] : texts) if (old.find (n) == old.end()) s.texts[n] = { juce::var(), v };
        return s;
    }
    void apply (const Step& s, bool back)
    {
        busy = true;
        for (const auto& [i, v] : s.values) { auto* p = parameters[(size_t) i]; p->beginChangeGesture(); p->setValueNotifyingHost (back ? v.first : v.second); p->endChangeGesture(); }
        for (const auto& [n, v] : s.texts) { const auto& to = back ? v.first : v.second; if (to.isVoid()) state.state.removeProperty (n, nullptr); else state.state.setProperty (n, to, nullptr); }
        busy = false; resync();
    }
    juce::String nameOf (const Step& s) const
    {
        if (s.name.isNotEmpty()) return s.name; if (s.values.size() == 1 && title) return title (s.values.begin()->first); if (s.texts.empty()) return "Several controls";
        const auto n = s.texts.begin()->first; for (const auto& [key, name] : std::initializer_list<std::pair<const char*, const char*>> { { "arp", "Arp pattern" }, { "clip", "Clip" }, { "lfo", "LFO drawing" }, { "path", "LFO drawing" }, { "sieve", "Sieve" }, { "drawn", "Wavetable" }, { "wave", "Wavetable" }, { "sample", "Sound" }, { "macroName", "Macro name" } }) if (n.startsWith (key)) return name;
        return "Change";
    }

    juce::AudioProcessorValueTreeState& state; const std::vector<juce::RangedAudioParameter*>& parameters;
    std::vector<Step> past, future; Step open; std::map<juce::String, juce::var> texts; int gestures = 0; juce::uint32 touched = 0; bool busy = false; std::atomic<bool> stale { false };
};
}
