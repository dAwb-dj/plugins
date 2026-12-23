#pragma once
#include <set>
#include "Library.h"
#include "Names.h"
#include "Presets.h"

namespace limaille
{
/** Mots qui décrivent les presets de FirstBank.h, le nom fait foi. Les autres portent les leurs. */
struct Described { const char *name, *tags; };
inline constexpr Described described[] {
    { "Init", "Clean" }, { "Init - Saw with Macros", "Clean" },
    { "Bass - Warm Sub", "Deep,Warm" }, { "Bass - Detuned Saw", "Dirty,Deep" }, { "Bass - FM Slap", "Metallic,Short" }, { "Bass - Growl", "Dirty,Moving" }, { "Bass - Triplet Wobble", "Moving,Deep" }, { "Bass - Reese", "Dark,Wide" }, { "Bass - Deep Sub", "Deep,Short" },
    { "Lead - Bright Super Saw", "Bright,Wide" }, { "Lead - Sync Saw", "Hard,Moving" }, { "Lead - Whistle", "Soft,Clean" }, { "Lead - Hoover", "Hard,Bright" }, { "Lead - Smooth Super Saw", "Wide,Bright" }, { "Lead - Square and Saw", "Bright,Metallic" }, { "Lead - Vocal", "Vocal,Moving" },
    { "Pluck - Harp", "Natural,Bright" },
    { "Chords - Wide Super Saw", "Wide,Bright" }, { "Chords - Soft Lo-Fi", "Warm,Soft" },
    { "Keys - Electric Piano", "Metallic,Warm" }, { "Keys - Drawbar Organ", "Warm,Clean" }, { "Keys - Warm Synth Keys", "Warm,Soft" }, { "Keys - Lo-Fi Keys", "Dirty,Dark" }, { "Keys - Tine Piano", "Natural,Metallic" }, { "Keys - Pipe Organ", "Warm,Wide" },
    { "Pad - Wide Shimmer", "Wide,Warm" }, { "Pad - Dark Noise", "Dark,Moving" }, { "Pad - Choir", "Vocal,Wide" }, { "Pad - Slow Filter", "Moving,Soft" }, { "Pad - Cold Air", "Airy,Glassy" }, { "Pad - Granular Choir", "Vocal,Airy" }, { "Pad - Bowed Metal", "Metallic,Dark" }, { "Texture - Low Drone", "Warm,Moving" }, { "Pad - Soft Voice", "Vocal,Soft" },
    { "Rhythm - Gated Super Saw", "Rhythmic,Hard" }, { "Rhythm - Random Filter", "Rhythmic,Moving" }, { "Rhythm - Sixteenth Pulse", "Rhythmic,Metallic" },
    { "FX - Saw Riser 2 Bars", "Moving,Dirty" }, { "FX - Metal Fall", "Moving,Dark" }, { "FX - Electric Glitch", "Dirty,Moving" }, { "FX - Noise Riser 4 Bars", "Moving,Hard" }, { "FX - Deep Impact", "Hard,Deep" },
    { "Texture - Paper Noise", "Airy,Natural" }, { "Texture - Rain", "Natural,Metallic" }, { "Texture - Robot Voice", "Vocal,Dirty" }, { "Texture - Electric Swarm", "Moving,Wide" },
    { "Drums - Full Kit", "Rhythmic,Hard" }, { "Drums - Wood Toms", "Natural,Deep" }, { "Drums - Metal Ticks", "Metallic,Short" },
    { "Arp - Bright Pluck", "Rhythmic,Bright" }, { "Arp - Bass Line", "Rhythmic,Dirty" }, { "Arp - Bells", "Rhythmic,Moving" }, { "Arp - Random Bells", "Rhythmic,Metallic" }, { "Arp - Chord Rhythm", "Rhythmic,Wide" }, { "Arp - Slow Organ", "Rhythmic,Soft" },
    { "Sequence - Bass Line", "Rhythmic,Dirty" }, { "Sequence - Bass and Vocal", "Rhythmic,Clean" }, { "Sequence - Soft Keys", "Rhythmic,Natural" }, { "Sequence - Drum Loop", "Rhythmic,Hard" } };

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
        if (! Library::folder().createDirectory().wasOk()) return false;
        // Premier enregistrement après le changement de noms : l'ancien fichier reste à côté.
        if (const auto kept = marksFile().getSiblingFile ("Marks before 0.7.xml"); renamedMarks && ! kept.exists() && ! marksFile().copyFileTo (kept)) return false;
        return xml->writeTo (marksFile());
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
        xml = std::move (now); renamedMarks = false;
        for (auto* x : xml->getChildIterator())
        {
            const auto id = x->getStringAttribute ("id"); if (! id.startsWith ("factory:")) continue;
            const auto next = "factory:" + nameNow (id.substring (8)); if (next == id || xml->getChildByAttribute ("id", next) != nullptr) continue;
            x->setAttribute ("id", next); renamedMarks = true;
            auto words = juce::StringArray::fromTokens (x->getStringAttribute ("tags"), ",", ""); for (auto& w : words) for (const auto& [was, is] : { std::pair { "Skyline", "Festival" }, { "Voltage", "Electro" }, { "Parade", "House" }, { "Ignite", "Bass" }, { "Sunset", "Progressive" }, { "Monument", "Big Room" } }) if (w == was) w = is;
            if (x->hasAttribute ("tags")) x->setAttribute ("tags", words.joinIntoString (","));
        }
        for (const auto* x : xml->getChildIterator()) if (auto* e = find (x->getStringAttribute ("id"))) { e->favourite = x->getBoolAttribute ("favorite"); e->stars = juce::jlimit (0, 5, x->getIntAttribute ("stars")); if (x->hasAttribute ("tags")) e->tags = cleanTags (x->getStringAttribute ("tags")); e->remark = x->getStringAttribute ("note"); }
        return true;
    }
    bool renamedMarks = false;
    std::unique_ptr<juce::XmlElement> xml { std::make_unique<juce::XmlElement> ("MARKS") };
};
}
