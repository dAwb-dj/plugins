#pragma once
#include <set>
#include "Library.h"
#include "Presets.h"

namespace limaille
{
/** Mots qui décrivent les presets de FirstBank.h, le nom fait foi. Les autres portent les leurs. */
struct Described { const char *name, *tags; };
inline constexpr Described described[] {
    { "Clean Slate", "Clean" }, { "Four Macros", "Clean" },
    { "Forge Sub", "Deep,Warm" }, { "Twin Rails", "Dirty,Deep" }, { "Struck Anvil", "Metallic,Short" }, { "Grinding Wheel", "Dirty,Moving" }, { "Pump Room", "Moving,Deep" }, { "Low Quarry", "Dark,Wide" }, { "Solid Core", "Deep,Short" },
    { "Hundred Sparks", "Bright,Wide" }, { "Slipping Belt", "Hard,Moving" }, { "Copper Whistle", "Soft,Clean" }, { "Factory Siren", "Hard,Bright" }, { "Seven Arcs", "Wide,Bright" }, { "Bright Filings", "Bright,Metallic" }, { "Vocal Alloy", "Vocal,Moving" },
    { "Wire Harp", "Natural,Bright" },
    { "Wide Weld", "Wide,Bright" }, { "Pressed Sheets", "Wide,Hard" }, { "Velvet Clamp", "Warm,Soft" },
    { "Tin Tines", "Metallic,Warm" }, { "Workshop Organ", "Warm,Clean" }, { "Warm Filament", "Warm,Soft" }, { "Radio Ore", "Dirty,Dark" }, { "Rod Piano", "Natural,Metallic" }, { "Pipe Breath", "Natural,Airy" }, { "Tin Carillon", "Metallic,Glassy" },
    { "Magnetic North", "Wide,Warm" }, { "Slow Rust", "Dark,Moving" }, { "Choir of Steel", "Vocal,Wide" }, { "Drifting Poles", "Moving,Soft" }, { "Cold Aurora", "Airy,Glassy" }, { "Frosted Choir", "Vocal,Airy" }, { "Long Girder", "Metallic,Dark" }, { "Ember Field", "Warm,Moving" }, { "Frozen Vowel", "Vocal,Soft" },
    { "Sixteen Hammers", "Rhythmic,Hard" }, { "Random Welder", "Rhythmic,Moving" }, { "Breathing Bellows", "Rhythmic,Airy" }, { "Rolling Bearings", "Rhythmic,Metallic" },
    { "Rising Furnace", "Moving,Dirty" }, { "Falling Girder", "Moving,Dark" }, { "Stray Current", "Dirty,Moving" }, { "Liftoff Grinder", "Moving,Hard" }, { "Impact Yard", "Hard,Deep" },
    { "Paper Weather", "Airy,Natural" }, { "Rain On Iron", "Natural,Metallic" }, { "Rust Preacher", "Vocal,Dirty" }, { "Magnet Swarm", "Moving,Wide" },
    { "Yard Slices", "Rhythmic,Hard" }, { "Log Toms", "Natural,Deep" }, { "Clock Repair", "Metallic,Short" },
    { "Sparks Flying", "Rhythmic,Bright" }, { "Rolling Mill", "Rhythmic,Dirty" }, { "Crossed Threads", "Rhythmic,Moving" }, { "Loose Rivets", "Rhythmic,Metallic" }, { "Night Shift", "Rhythmic,Wide" }, { "Slow Escalator", "Rhythmic,Soft" },
    { "Foundry Line", "Rhythmic,Dirty" }, { "Two Benches", "Rhythmic,Clean" }, { "Paper Lantern", "Rhythmic,Natural" }, { "Punch Card", "Rhythmic,Hard" } };

/** Tous les presets, d'usine et de l'utilisateur, avec ce qu'on en a dit : favoris, notes, mots, remarques.
    Ces marques vivent dans un petit fichier à côté des presets, partagé par tous les exemplaires du synthé. */
class Catalog
{
public:
    struct Entry { int factory = -1; juce::File file; juce::String id, name, category; juce::StringArray tags; bool favourite = false; int stars = 0; juce::String remark; };
    enum class Owner { all, factory, user };
    enum class Order { category, name, stars };
    struct Filter { juce::String text, category; juce::StringArray tags; bool favourites = false; Owner owner = Owner::all; Order order = Order::category; bool plain() const { return text.trim().isEmpty() && category.isEmpty() && tags.isEmpty() && ! favourites && owner == Owner::all; } };

    Library library; Filter filter; std::vector<Entry> all;

    static juce::File marksFile() { return Library::folder().getChildFile ("Marks.xml"); }
    static juce::String idOf (const juce::File& f) { return "user:" + f.getRelativePathFrom (Library::folder()); }

    void scan()
    {
        static const auto fresh = [] { std::vector<std::pair<juce::String, juce::String>> v; for (const auto& sounds : { danceSounds(), retroSounds() }) for (const auto& x : sounds) v.emplace_back (shared::Preset (x).name, x.words); return v; }(); // ceux-là portent leurs mots
        library.scan(); all.clear(); const auto& list = factoryPresets();
        for (size_t i = 0; i < list.size(); ++i)
        {
            Entry e; e.factory = (int) i; e.name = shared::PresetBank::nameOf (list[i]); e.id = "factory:" + e.name; e.category = list[i].category;
            for (const auto& d : described) if (e.name == d.name) e.tags.addTokens (d.tags, ",", ""); for (const auto& [name, words] : fresh) if (e.name == name) e.tags.addTokens (words, ",", "");
            const auto value = [&] (const char* id) { for (const auto& [k, v] : list[i].values) if (juce::String (k) == id) return (int) v; return 0; };
            for (const auto* k : { "a_kind", "b_kind", "c_kind" }) if (const auto v = value (k); v > 0) e.tags.addIfNotAlreadyThere (v == (int) Kind::granular ? "Granular" : v == (int) Kind::spectral ? "Spectral" : "Sampled");
            if (value ("mode") > 0) e.tags.add ("Mono");
            all.push_back (std::move (e));
        }
        for (const auto& it : library.items) { Entry e; e.file = it.file; e.name = it.name; e.id = idOf (it.file); e.category = it.category; all.push_back (std::move (e)); }
        readMarks();
    }

    /** Change les marques d'un preset. Le fichier est relu juste avant : un autre exemplaire du synthé a pu y écrire. Rend faux si l'écriture échoue. */
    template <typename Do> bool mark (const juce::String& id, Do&& change)
    {
        juce::InterProcessLock lock ("dAwb Limaille marks"); const juce::InterProcessLock::ScopedLockType hold (lock); if (! readMarks()) return false; auto* e = find (id); if (e == nullptr) return false; change (*e);
        e->stars = juce::jlimit (0, 5, e->stars); e->remark = e->remark.substring (0, 2000); auto* x = xml->getChildByAttribute ("id", id); if (x == nullptr) { x = xml->createNewChildElement ("PRESET"); x->setAttribute ("id", id); }
        x->setAttribute ("favorite", e->favourite); x->setAttribute ("stars", e->stars); x->setAttribute ("tags", e->tags.joinIntoString (",")); x->setAttribute ("note", e->remark);
        return Library::folder().createDirectory().wasOk() && xml->writeTo (marksFile());
    }
    Entry* find (const juce::String& id) { for (auto& e : all) if (e.id == id) return &e; return nullptr; }

    static bool fits (const Entry& e, const Filter& f)
    {
        if ((f.favourites && ! e.favourite) || (f.owner == Owner::factory && e.factory < 0) || (f.owner == Owner::user && e.factory >= 0) || (f.category.isNotEmpty() && e.category != f.category)) return false;
        for (const auto& t : f.tags) if (! e.tags.contains (t, true)) return false;
        const auto where = simple (e.name + " " + e.category + " " + e.tags.joinIntoString (" ") + " " + e.remark); for (const auto& w : juce::StringArray::fromTokens (simple (f.text), true)) if (w.isNotEmpty() && ! where.contains (w)) return false;
        return true;
    }
    /** Positions dans « all » de ce que le filtre laisse passer, dans l'ordre demandé. */
    std::vector<int> visible() const
    {
        std::vector<int> v; for (int i = 0; i < (int) all.size(); ++i) if (fits (all[(size_t) i], filter)) v.push_back (i);
        if (filter.order != Order::category) std::stable_sort (v.begin(), v.end(), [this] (int a, int b) { const auto &x = all[(size_t) a], &y = all[(size_t) b]; if (filter.order == Order::stars && x.stars != y.stars) return x.stars > y.stars; return x.name.compareNatural (y.name) < 0; });
        return v;
    }
    std::vector<std::pair<juce::String, int>> categories() const { std::vector<std::pair<juce::String, int>> c; for (const auto& e : all) { auto known = false; for (auto& [n, k] : c) if (n == e.category) { ++k; known = true; } if (! known) c.emplace_back (e.category, 1); } return c; }
    juce::StringArray tags() const { juce::StringArray t; for (const auto& e : all) for (const auto& x : e.tags) t.addIfNotAlreadyThere (x, true); t.sortNatural(); return t; }

    static juce::StringArray cleanTags (const juce::String& text) { juce::StringArray t; for (auto w : juce::StringArray::fromTokens (text, ",;\n", "")) { w = w.trim().substring (0, 24); if (w.isNotEmpty()) t.addIfNotAlreadyThere (w.substring (0, 1).toUpperCase() + w.substring (1), true); } while (t.size() > 12) t.remove (t.size() - 1); return t; }
    juce::String problem;

private:
    /** Sans majuscules ni accents. */
    static juce::String simple (const juce::String& s)
    { return s.toLowerCase().replaceCharacters (juce::String::fromUTF8 ("àâäáãçéèêëíìîïñóòôöõúùûüÿ"), "aaaaaceeeeiiiinooooouuuuy"); }
    bool readMarks()
    {
        const auto f = marksFile(); auto now = juce::parseXML (f);
        if (now == nullptr || ! now->hasTagName ("MARKS"))
        {
            // Un fichier illisible n'est jamais écrasé : il est mis de côté.
            if (f.existsAsFile() && f.getSize() > 0 && ! f.moveFileTo (f.getSiblingFile ("Marks damaged.xml").getNonexistentSibling())) { problem = "Could not read Marks.xml"; return false; }
            now = std::make_unique<juce::XmlElement> ("MARKS");
        }
        xml = std::move (now);
        for (const auto* x : xml->getChildIterator()) if (auto* e = find (x->getStringAttribute ("id"))) { e->favourite = x->getBoolAttribute ("favorite"); e->stars = juce::jlimit (0, 5, x->getIntAttribute ("stars")); if (x->hasAttribute ("tags")) e->tags = cleanTags (x->getStringAttribute ("tags")); e->remark = x->getStringAttribute ("note"); }
        return true;
    }
    std::unique_ptr<juce::XmlElement> xml { std::make_unique<juce::XmlElement> ("MARKS") };
};
}
