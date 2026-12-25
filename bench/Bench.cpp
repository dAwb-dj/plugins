// Mesure de la charge CPU d'un plugin, preset par preset, et null test entre deux versions.
//   Bench <dossier>            rend chaque preset, écrit les sorties dans le dossier et affiche le coût
//   Bench --compare <a> <b>    compare deux dossiers de sorties, échantillon par échantillon
// Le coût est le temps passé dans processBlock, en pourcentage d'un cœur, à 48 kHz par blocs de 512.
#include "Processor.h"
#include "Presets.h"
#if BENCH_PLUGIN_LIMAILLE
 #include "Editor.h"
#endif
#include <chrono>
#include <libproc.h>
#include <pthread.h>
#include <unistd.h>
#include <thread>
#include <iostream>

#if BENCH_PLUGIN_RESSAC
namespace plugin = ressac;
static const shared::PresetList& presetList() { return ressac::factoryPresets (false); }
#elif BENCH_PLUGIN_LAMINOIR
namespace plugin = laminoir;
static const shared::PresetList& presetList() { return laminoir::presets; }
#elif BENCH_PLUGIN_VERNIS
namespace plugin = vernis;
static const shared::PresetList& presetList() { return vernis::presets; }
#elif BENCH_PLUGIN_LUETTE
namespace plugin = luette;
static const shared::PresetList& presetList() { return luette::presets; }
#elif BENCH_PLUGIN_LIMAILLE
namespace plugin = limaille;
static const shared::PresetList& presetList() { return limaille::factoryPresets(); }
#endif

constexpr double sr = 48000;
constexpr int block = 512;
constexpr double seconds = 12;

/** Un synthé joue un accord de quatre notes, changé toutes les deux secondes ; un effet ne reçoit pas de notes. */
static void addNotes (juce::MidiBuffer& midi, int start)
{
    midi.clear();
#if BENCH_PLUGIN_LIMAILLE
    constexpr int every = 187 * block; // deux secondes, en blocs entiers
    if (start % every != 0) return;
    for (int c = 0; c < 16; ++c) midi.addEvent (juce::MidiMessage::allNotesOff (c + 1), 0);
    // BENCH_MPE=1 : la même musique, une note par canal, chaque doigt en mouvement (à comparer sans, jamais au bit près).
    static const auto fingers = std::getenv ("BENCH_MPE") != nullptr; auto channel = 1;
    for (const auto n : { 48, 55, 60, 64 }) midi.addEvent (juce::MidiMessage::noteOn (fingers ? ++channel : 1, n + (start / every) % 3 * 2, (juce::uint8) 100), 1);
#else
    juce::ignoreUnused (start);
#endif
}

struct Head final : juce::AudioPlayHead
{
    double ppq = 0; std::atomic<bool> playing { true };
    juce::Optional<PositionInfo> getPosition() const override
    { PositionInfo p; p.setIsPlaying (playing); p.setBpm (128.0); p.setPpqPosition (ppq); return p; }
};

// Un mix rythmé en stéréo, ou une voix chantée avec son souffle, ses S et un bruit de fond.
static juce::AudioBuffer<float> makeSource()
{
    juce::AudioBuffer<float> b (2, (int) (sr * seconds)); juce::Random random (7);
    const auto tau = juce::MathConstants<double>::twoPi;
    double phase = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const auto t = i / sr;
        const auto hiss = 0.003 * (random.nextDouble() * 2 - 1);
#if BENCH_PLUGIN_LUETTE
        const auto phrase = std::fmod (t, 3.0), word = std::fmod (t, 0.4);
        const auto on = phrase < 2.4 ? std::sin (juce::MathConstants<double>::pi * phrase / 2.4) : 0.0;
        phase += tau * 180 * (1 + 0.01 * std::sin (tau * 5.5 * t)) / sr;
        double v = 0;
        for (int h = 1; h <= 24; ++h) v += std::sin (h * phase) / h * (h < 4 ? 1.0 : 1.5 / (1 + std::abs (h - 6)));
        v *= 0.12 * on * (0.6 + 0.4 * std::sin (tau * word / 0.4));
        if (word > 0.34 && phrase < 2.4) v += 0.08 * (random.nextDouble() * 2 - 1);
        b.setSample (0, i, (float) (v + hiss)); b.setSample (1, i, (float) (v + hiss));
#else
        const auto beat = std::fmod (t, 0.46875), bar = std::fmod (t, 1.875), hat = std::fmod (t, 0.234375);
        phase += tau * 55 / sr;
        const auto kick = 0.6 * std::exp (-beat * 12) * std::sin (tau * (50 * beat + 4 * (1 - std::exp (-beat * 35))));
        const auto chord = 0.15 * std::exp (-bar * 1.5);
        const auto noise = 0.08 * std::exp (-hat * 40) * (random.nextDouble() * 2 - 1);
        const auto bass = 0.2 * std::sin (phase) * std::exp (-beat * 3);
        b.setSample (0, i, (float) (kick + bass + chord * (std::sin (tau * 330 * t) + std::sin (tau * 495 * t)) + noise + hiss));
        b.setSample (1, i, (float) (kick + bass + chord * (std::sin (tau * 330.7 * t) + std::sin (tau * 440 * t)) + 0.7 * noise + hiss));
#endif
    }
    return b;
}

/** Cycles du processus entier : contrairement au temps, ils ne dépendent pas de la fréquence que macOS donne au cœur. */
static double gigacycles() { rusage_info_v4 r {}; proc_pid_rusage (getpid(), RUSAGE_INFO_V4, (rusage_info_t*) &r); return (double) r.ri_cycles * 1.0e-9; }

/** Faux écran : retient les zones à redessiner, puis les dessine d'un coup, comme la fenêtre d'un hôte. */
struct Screen final : juce::CachedComponentImage
{
    explicit Screen (juce::Component& c) : owner (c) {}
    void paint (juce::Graphics&) override {}
    bool invalidateAll() override { dirty.add (owner.getLocalBounds()); return true; }
    bool invalidate (const juce::Rectangle<int>& r) override { dirty.add (r.getIntersection (owner.getLocalBounds())); return true; }
    void releaseResources() override {}
    void flush()
    {
        if (dirty.isEmpty()) return;
        if (std::getenv ("BENCH_DIRTY")) for (auto r : dirty) std::cerr << "DIRTY " << r.toString() << std::endl;
        if (image.getWidth() != owner.getWidth() * 2 || image.getHeight() != owner.getHeight() * 2)
            image = juce::Image (juce::Image::ARGB, owner.getWidth() * 2, owner.getHeight() * 2, true);
        // Une passe par zone, comme la fenêtre Metal de JUCE sur macOS : ce qui sépare deux zones n'est pas redessiné.
        for (const auto& zone : dirty)
        {
            juce::Graphics g (image);
            g.addTransform (juce::AffineTransform::scale (2.0f));
            g.reduceClipRegion (zone);
            owner.paintEntireComponent (g, true);
        }
        dirty.clear();
        ++frames;
    }
    juce::Component& owner;
    juce::RectangleList<int> dirty;
    juce::Image image;
    long frames = 0;
};

static int compare (const juce::File& a, const juce::File& b)
{
    auto worst = -400.0;
    for (const auto& f : a.findChildFiles (juce::File::findFiles, false, "*.raw"))
    {
        juce::MemoryBlock x, y;
        f.loadFileAsData (x);
        if (! b.getChildFile (f.getFileName()).loadFileAsData (y) || x.getSize() != y.getSize())
        { std::cout << "ABSENT  " << f.getFileName() << std::endl; worst = 0; continue; }
        const auto* p = (const float*) x.getData(); const auto* q = (const float*) y.getData();
        double most = 0, peak = 0;
        for (size_t i = 0; i < x.getSize() / sizeof (float); ++i)
        { most = std::max (most, (double) std::abs (p[i] - q[i])); peak = std::max (peak, (double) std::abs (p[i])); }
        const auto db = most > 0 ? 20 * std::log10 (most) : -400.0;
        worst = std::max (worst, db);
        std::cout << (most <= 0 ? "IDENTIQUE " : "ECART     ") << juce::String (db, 1).paddedLeft (' ', 7) << " dB  " << f.getFileNameWithoutExtension() << std::endl;
    }
    std::cout << "Pire ecart : " << (worst <= -400 ? juce::String ("aucun (identique au bit pres)") : juce::String (worst, 1) + " dBFS") << std::endl;
    return 0;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc == 4 && juce::String (argv[1]) == "--compare") return compare (juce::File (argv[2]), juce::File (argv[3]));
    const juce::File folder (argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File());
    if (folder != juce::File()) folder.createDirectory();

    plugin::Processor p; Head head; p.setPlayHead (&head);
    shared::PresetBank bank (p.state, presetList());
    const auto source = makeSource();
    const auto channels = juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
#if BENCH_PLUGIN_LUETTE
    {
        // Bruit de fond connu, pour que le débruitage travaille vraiment.
        juce::StringArray values; for (int i = 0; i < 64; ++i) values.add ("-62");
        p.state.state.setProperty ("noise", values.joinIntoString (" "), nullptr);
        juce::MemoryBlock m; p.getStateInformation (m); p.setStateInformation (m.getData(), (int) m.getSize());
    }
#endif

    double total = 0, worstShare = 0; int count = 0;
    // BENCH_UI_ONLY=1 : mesure seulement l'interface, pour essayer vite une idée de dessin.
    const auto presetsToRun = std::getenv ("BENCH_UI_ONLY") != nullptr ? 0 : (int) presetList().size();
    // BENCH_ONLY="Nom, Autre nom" et BENCH_REPEAT=20 : quelques presets, longtemps, pour les observer avec un profileur.
    juce::StringArray only; if (const auto* names = std::getenv ("BENCH_ONLY")) { only.addTokens (juce::String::fromUTF8 (names), ",", ""); only.trim(); }
    const auto rounds = std::getenv ("BENCH_REPEAT") != nullptr ? std::atoi (std::getenv ("BENCH_REPEAT")) : 1;
    for (int turn = 0; turn < rounds; ++turn) for (int i = 0; i < presetsToRun; ++i)
    {
        if (! only.isEmpty() && ! only.contains (shared::PresetBank::nameOf (presetList()[(size_t) i]))) continue;
        bank.apply (i);
#if BENCH_PLUGIN_LIMAILLE
        // BENCH_QUALITY=1 ou 2 : oscillateurs suréchantillonnés 2 ou 4 fois.
        if (const auto* q = std::getenv ("BENCH_QUALITY")) p.change (limaille::indexOf ("quality"), (float) std::atoi (q));
        if (std::getenv ("BENCH_MPE") != nullptr) p.change (limaille::indexOf ("mpe"), 1);
#endif
#if BENCH_PLUGIN_LUETTE
        p.state.getParameter ("denoise")->setValueNotifyingHost (i % 2 == 0 ? 0.0f : 0.5f); // un preset sur deux débruite
        p.syncLatency();
#endif
        p.setRateAndBufferSizeDetails (sr, block);
        p.prepareToPlay (sr, block);
        juce::AudioBuffer<float> io (channels, block), out (2, source.getNumSamples());
        juce::MidiBuffer midi;
        double spent = 0;
        for (int start = 0; start + block <= source.getNumSamples(); start += block)
        {
            head.ppq = start * 128.0 / (60.0 * sr);
            for (int c = 0; c < channels; ++c) io.copyFrom (c, 0, source, c % 2, start, block);
            addNotes (midi, start);
#if BENCH_PLUGIN_LIMAILLE
            if (std::getenv ("BENCH_MPE") != nullptr) for (int c = 2; c < 6; ++c) { midi.addEvent (juce::MidiMessage::pitchWheel (c, 8192 + start / block % 40), 200); midi.addEvent (juce::MidiMessage::channelPressureChange (c, start / block % 128), 200); midi.addEvent (juce::MidiMessage::controllerEvent (c, 74, start / block % 128), 200); }
#endif
            const auto t0 = std::chrono::steady_clock::now();
            p.processBlock (io, midi);
            spent += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            for (int c = 0; c < 2; ++c) out.copyFrom (c, start, io, c, 0, block);
        }
        const auto share = 100 * spent / seconds;
        total += share; worstShare = std::max (worstShare, share); ++count;
        const auto name = shared::PresetBank::nameOf (presetList()[(size_t) i]);
        std::cout << juce::String (share, 3).paddedLeft (' ', 7) << " %  " << name << std::endl;
        if (folder != juce::File())
        {
            juce::MemoryOutputStream data;
            for (int c = 0; c < 2; ++c) data.write (out.getReadPointer (c), sizeof (float) * (size_t) out.getNumSamples());
            folder.getChildFile (juce::String (i).paddedLeft ('0', 2) + " " + name.replaceCharacters ("/:", "--") + ".raw").replaceWithData (data.getData(), data.getDataSize());
        }
    }
    if (count > 0) std::cout << "Moyenne : " << juce::String (total / count, 3) << " % d'un coeur, pire preset " << juce::String (worstShare, 3) << " %" << std::endl;

    if (! only.isEmpty()) return 0;

    // Interface, sans rien ouvrir à l'écran : un faux écran reçoit les demandes de dessin de la fenêtre et les exécute
    // 60 fois par seconde dans une image retina, comme le ferait macOS. On mesure le temps processeur du thread de l'interface,
    // 8 s avec la lecture en route puis 8 s à l'arrêt (l'hôte envoie alors du silence).
    bank.apply (0);
#if BENCH_PLUGIN_LIMAILLE
    limaille::View::forced = true; // sans vraie fenêtre, les vues se croiraient cachées
    bank.apply (5);                // le pire cas : trois ondes, deux filtres, enveloppe et LFO bougent sans arrêt
    for (const auto* id : { "b_on", "c_on", "f1_on", "f2_on" }) p.change (limaille::indexOf (id), 1);
    p.change (limaille::indexOf ("b_route"), 1); p.change (limaille::indexOf ("b_table"), 3); p.change (limaille::indexOf ("c_table"), 6);
    for (const auto* id : { "b_pos", "c_pos", "f1_cut", "f2_cut" }) p.connect (limaille::source::lfo1, limaille::specs()[(size_t) limaille::indexOf (id)].target, 0.4f);
#endif
    p.prepareToPlay (sr, block);
    pthread_set_qos_class_self_np (QOS_CLASS_USER_INTERACTIVE, 0); // la priorité du thread d'interface d'un hôte ; sinon macOS ralentit les minuteries
#if BENCH_PLUGIN_LIMAILLE
    // La taille mesurée se choisit par BENCH_SIZE, et celle retenue sur ce Mac n'est ni lue ni écrite.
    limaille::Zoom::folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("limaille-bench");
#endif
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
#if BENCH_PLUGIN_LIMAILLE
    dynamic_cast<limaille::Editor&> (*editor).size().set (std::getenv ("BENCH_SIZE") ? (float) std::atof (std::getenv ("BENCH_SIZE")) : 1.0f, false);
#endif
    auto* screen = new Screen (*editor);
    editor->setCachedComponentImage (screen);
    editor->setVisible (true);
#if BENCH_PLUGIN_LIMAILLE
    {
        // Coût d'une image sans dépendre des minuteries : son et interface avancent ensemble, sur une minute de musique.
        auto& window = dynamic_cast<limaille::Editor&> (*editor); juce::AudioBuffer<float> io (channels, block); juce::MidiBuffer midi; auto start = 0; double spent = 0; const int frames = std::getenv ("BENCH_FRAMES") ? std::atoi (std::getenv ("BENCH_FRAMES")) : 1500;
        for (int f = -30; f < frames; ++f)
        {
            for (int i = 0; i < 4; ++i, start += block) { head.ppq = start * 128.0 / (60.0 * sr); addNotes (midi, start); p.processBlock (io, midi); }
            timespec a {}, b {}; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &a); window.tick(); screen->flush(); clock_gettime (CLOCK_THREAD_CPUTIME_ID, &b);
            if (f >= 0) spent += (double) (b.tv_sec - a.tv_sec) + 1.0e-9 * (double) (b.tv_nsec - a.tv_nsec);
        }
        std::cout << "Interface, tout bouge, image par image : " << juce::String (1000 * spent / frames, 2) << " ms, soit " << juce::String (100 * spent / frames * limaille::Editor::rate, 1) << " % d'un coeur a " << limaille::Editor::rate << " images/s" << std::endl;
    }
#endif
    for (const bool playing : { true, false })
    {
        std::atomic<bool> stop { false };
        std::thread feeder ([&]
        {
            juce::AudioBuffer<float> io (channels, block); juce::MidiBuffer midi;
            auto next = std::chrono::steady_clock::now();
            for (int start = 0; ! stop; start = (start + block) % (source.getNumSamples() - block))
            {
                next += std::chrono::microseconds ((long long) (1.0e6 * block / sr));
                head.playing = playing;
                head.ppq = start * 128.0 / (60.0 * sr);
                for (int c = 0; c < channels; ++c)
                    if (playing) io.copyFrom (c, 0, source, c % 2, start, block); else io.clear (c, 0, block);
                if (playing) addNotes (midi, start); else { midi.clear(); if (start == 0) midi.addEvent (juce::MidiMessage::allSoundOff (1), 0); }
                p.processBlock (io, midi);
                std::this_thread::sleep_until (next);
            }
        });
        const auto run = [&] (double secondsToRun)
        {
            const auto end = juce::Time::getMillisecondCounterHiRes() + 1000 * secondsToRun; [[maybe_unused]] auto due = 0.0;
            while (juce::Time::getMillisecondCounterHiRes() < end)
            {
                juce::MessageManager::getInstance()->runDispatchLoopUntil (16);
#if BENCH_PLUGIN_LIMAILLE
                // macOS retarde les minuteries d'un programme sans fenêtre : on tient nous-mêmes la cadence de l'interface.
                if (const auto now = juce::Time::getMillisecondCounterHiRes(); now >= due) { due = juce::jmax (due + 1000.0 / limaille::Editor::rate, now); dynamic_cast<limaille::Editor&> (*editor).tick(); }
#endif
                screen->flush();
            }
        };
        run (1);
        const auto cycles0 = gigacycles(); timespec t0 {}; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t0);
        const auto frames0 = screen->frames;
        constexpr double span = 8;
        run (span);
        timespec t1 {}; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t1);
        const auto cycles = gigacycles() - cycles0;
        stop = true; feeder.join();
        const auto spent = (double) (t1.tv_sec - t0.tv_sec) + 1.0e-9 * (double) (t1.tv_nsec - t0.tv_nsec);
        if (folder != juce::File())
        {
            // Image complète de l'interface en fin de lecture, pour comparer le rendu avant / après.
            screen->dirty.add (editor->getLocalBounds()); screen->flush();
            juce::FileOutputStream png (folder.getChildFile (playing ? "interface-lecture.png" : "interface-arret.png"));
            png.setPosition (0); png.truncate();
            juce::PNGImageFormat().writeImageToStream (screen->image, png);
        }
        std::cout << "Interface " << (playing ? "en lecture : " : "a l'arret  : ") << juce::String (100 * spent / span, 2) << " % d'un coeur, "
                  << juce::String ((double) (screen->frames - frames0) / span, 1) << " images/s, "
                  << juce::String (1000 * spent / juce::jmax (1.0, (double) (screen->frames - frames0)), 1) << " ms par image, " << juce::String (cycles / span, 3) << " milliard de cycles/s son compris" << std::endl;
    }
    return 0;
}
