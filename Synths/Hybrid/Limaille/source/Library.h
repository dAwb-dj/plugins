#pragma once
#include "Processor.h"

namespace limaille
{
/** Presets de l'utilisateur : un fichier par son, rangé par catégorie, dans le dossier Presets de macOS. */
class Library
{
public:
    struct Item { juce::File file; juce::String category, name; };
    static juce::String extension() { return "." + juce::String (JucePlugin_Name).toLowerCase(); }
    static inline juce::File root; // les tests écrivent ailleurs
    static juce::File folder() { return root != juce::File() ? root : juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets/dAwb").getChildFile (JucePlugin_Name); }

    void scan()
    {
        items.clear();
        for (const auto& f : folder().findChildFiles (juce::File::findFiles, true, "*" + extension())) { const auto parent = f.getParentDirectory(); items.push_back ({ f, parent == folder() ? "User" : parent.getFileName(), f.getFileNameWithoutExtension() }); }
        std::sort (items.begin(), items.end(), [] (const Item& a, const Item& b) { const auto c = a.category.compareNatural (b.category); return c != 0 ? c < 0 : a.name.compareNatural (b.name) < 0; });
    }
    static juce::File fileFor (const juce::String& category, const juce::String& name)
    { return folder().getChildFile (juce::File::createLegalFileName (category.trim().isEmpty() ? juce::String ("User") : category.trim())).getChildFile (juce::File::createLegalFileName (name.trim()) + extension()); }

    /** Écrit les réglages en cours. Le fichier précédent n'est remplacé qu'une fois le nouveau écrit en entier. */
    static bool save (Processor& p, const juce::File& file)
    {
        if (! file.getParentDirectory().createDirectory()) return false;
        p.history.quiet ([&] { p.state.state.setProperty ("preset", file.getFileNameWithoutExtension(), nullptr); p.state.state.setProperty ("userPreset", file.getFullPathName(), nullptr); });
        auto copy = p.state.copyState(); copy.removeProperty ("userPreset", nullptr); // le chemin ne vaut que sur ce Mac
        const auto xml = copy.createXml(); return xml != nullptr && xml->writeTo (file);
    }
    static bool load (Processor& p, const juce::File& file)
    {
        const auto xml = juce::parseXML (file); if (xml == nullptr || ! xml->hasTagName (p.state.state.getType())) return false;
        auto tree = juce::ValueTree::fromXml (*xml); tree.setProperty ("preset", file.getFileNameWithoutExtension(), nullptr); tree.setProperty ("userPreset", file.getFullPathName(), nullptr);
        p.history.whole ("Preset", [&] { p.replace (tree); }); return true;
    }
    /** Vrai si les réglages en cours sont encore ceux du fichier. */
    bool matches (Processor& p, const juce::File& file)
    {
        if (file != read || file.getLastModificationTime() != date)
        {
            read = file; date = file.getLastModificationTime(); values.clear(); texts.clear(); const auto xml = juce::parseXML (file); if (xml == nullptr) return false;
            std::map<juce::String, float> found; for (const auto* e : xml->getChildWithTagNameIterator ("PARAM")) if (e->hasAttribute ("value")) found[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");
            for (int i = 0; i < paramCount; ++i) { const auto& s = specs()[(size_t) i]; const auto it = found.find (s.id); values.push_back (p.parameter (i).convertTo0to1 (it == found.end() ? s.def : it->second)); }
            texts = drawings (juce::ValueTree::fromXml (*xml));
        }
        if (values.size() != (size_t) paramCount) return false;
        for (int i = 0; i < paramCount; ++i) if (std::abs (p.parameter (i).getValue() - values[(size_t) i]) > 0.002f && ! isKept (i)) return false;
        return drawings (p.state.state) == texts;
    }
    std::vector<Item> items;

private:
    static bool isKept (int i) { for (const auto* id : deviceSettings) if (specs()[(size_t) i].id == id) return true; return false; }
    static juce::String drawings (const juce::ValueTree& t)
    { juce::StringArray all; for (int i = 0; i < t.getNumProperties(); ++i) if (const auto n = t.getPropertyName (i).toString(); n != "preset" && n != "userPreset") all.add (n + "=" + t[t.getPropertyName (i)].toString()); all.sort (false); return all.joinIntoString ("\n"); }
    juce::File read; juce::Time date; std::vector<float> values; juce::String texts;
};
}
