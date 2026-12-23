#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Factory.h"
#include "Score.h"
#include "Sketch.h"
#include "Tables.h"

namespace limaille
{
/** Lecture des fichiers : WAV, AIFF et FLAC, instruments SFZ, tables d'ondes. Rien ici ne tourne sur le thread audio. */
struct Loaded { std::shared_ptr<const Material> sound; std::shared_ptr<const Wavetable> table; juce::String problem; };

namespace import
{
    bool isSound (const juce::File&); bool isInstrument (const juce::File&);
    Loaded sound (const juce::File&);
    Loaded instrument (const juce::File& sfz, int versions = Clip::most); juce::File grandPianoFile();
    /** Une table d'ondes tirée d'un fichier : images de 2048 échantillons si sa longueur s'y prête, un cycle seul s'il est court,
        sinon 64 cycles prélevés le long du son. */
    Loaded table (const juce::File&);
    /** Un fichier MIDI, toutes pistes réunies, compté en temps. Rend un message si rien n'a pu être lu. */
    bool isMidi (const juce::File&); juce::String midi (const juce::File&, Phrase&);
    /** Écrit une table en WAV 24 bits, 2048 échantillons par image. */
    bool writeTable (const juce::File&, const Wavetable&);
    /** Note MIDI entendue dans un son tenu, 0 si rien n'est clair. */
    float pitchOf (const Clip&);
    /** Un fichier s'écrit « ~/... » s'il est dans le dossier personnel : le chemin survit à un autre nom d'utilisateur. */
    juce::String refer (const juce::File&);
    juce::File resolve (const juce::String& reference, const juce::Array<juce::File>& also);
}

/** Les sons et les tables importées des trois oscillateurs d'un exemplaire du synthé. Le chargement se fait sur un fil à part ;
    le moteur ne lit que des pointeurs, et un son remplacé n'est libéré qu'une fois le moteur passé au suivant. */
class Sources
{
public:
    ~Sources() { if (worker != nullptr) worker->removeAllJobs (true, 30000); }
    struct Wish { juce::String sound, table; Kind kind = Kind::wavetable; std::shared_ptr<const juce::String> drawn {}; /* table dessinée, si « table » commence par drawn: */ bool operator== (const Wish& o) const { return sound == o.sound && table == o.table && kind == o.kind && drawn == o.drawn; } };
    /** Demande ce que l'oscillateur doit lire. « now » : charge sur place, pour la préparation et l'export. */
    void ask (int o, const Wish&, const juce::Array<juce::File>& folders, bool now);

    const Material* material (int o) const { return places[(size_t) o].sound.load (std::memory_order_acquire); }
    const Wavetable* table (int o) const { return places[(size_t) o].table.load (std::memory_order_acquire); }
    std::shared_ptr<const Material> hold (int o) const { const std::lock_guard<std::mutex> l (lock); return places[(size_t) o].own.sound; }
    std::shared_ptr<const Wavetable> holdTable (int o) const { const std::lock_guard<std::mutex> l (lock); return places[(size_t) o].own.table; }
    juce::String problem (int o) const { const std::lock_guard<std::mutex> l (lock); return places[(size_t) o].own.problem; }
    bool busy (int o) const { return places[(size_t) o].loading.load(); }
    /** Vrai si l'oscillateur attend un fichier introuvable ou illisible. */
    bool failed (int o) const { return places[(size_t) o].bad.load(); }
    /** Augmente à chaque arrivée, pour l'interface. */
    int arrivals() const { return arrived.load(); }

    void passed() { blocks.fetch_add (1, std::memory_order_release); } // le moteur a fini un bloc
    /** Libère ce que le moteur ne peut plus lire. « idle » : il est arrêté. */
    void sweep (bool idle);

private:
    struct Place { Wish asked, wanted; Loaded own; std::atomic<const Material*> sound { nullptr }; std::atomic<const Wavetable*> table { nullptr }; std::atomic<bool> loading { false }, bad { false }; juce::uint32 tried = 0; bool any = false; };
    void load (int o, const Wish&, const juce::Array<juce::File>&);
    std::array<Place, oscCount> places; mutable std::mutex lock; std::mutex work; std::unique_ptr<juce::ThreadPool> worker;
    std::vector<std::pair<juce::uint32, Loaded>> old; std::atomic<juce::uint32> blocks { 0 }; std::atomic<int> arrived { 0 };
};
}
