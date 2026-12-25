// Passe un faux mix dans chaque preset, vérifie l'assistant de volume, la comparaison et la sauvegarde, puis enregistre une image de l'interface.
#include "../source/Processor.h"
#include "../source/Editor.h"
#include <tests/WindowSizes.h>
#include <iostream>

using namespace vernis;
constexpr double sr = 48000;
constexpr int block = 480;

// Kick, basse, accords larges et charleston, ramenés à un volume donné.
static juce::AudioBuffer<float> makeMix (double seconds, float lufs)
{
    juce::AudioBuffer<float> b (2, (int) (sr * seconds)); juce::Random random (1);
    const auto tau = juce::MathConstants<double>::twoPi; double smooth = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const auto t = i / sr, beat = std::fmod (t, 0.5), hat = std::fmod (t + 0.25, 0.5), duck = std::min (1.0, beat * 5);
        const auto kick = 0.8 * std::exp (-beat * 9) * std::sin (tau * (50 * beat + 4 * (1 - std::exp (-beat * 35))));
        const auto bass = 0.25 * duck * std::tanh (2 * std::sin (tau * 55 * t));
        const auto noise = random.nextDouble() * 2 - 1; smooth += 0.3 * (noise - smooth);
        const auto hats = 0.22 * std::exp (-hat * 30) * (noise - smooth);
        double l = 0, r = 0;
        for (double f : { 220.0, 277.2, 329.6, 440.0 }) for (int h = 1; h < 9; ++h) { l += 0.05 / h * std::sin (tau * f * 1.003 * h * t + h); r += 0.05 / h * std::sin (tau * f * 0.997 * h * t); }
        b.setSample (0, i, (float) (kick + bass + hats + duck * l)); b.setSample (1, i, (float) (kick + bass + 0.8 * hats + duck * r));
    }
    LoudnessMeter m; m.prepare (sr);
    for (int i = 0; i < b.getNumSamples(); ++i) m.process (b.getSample (0, i), b.getSample (1, i));
    b.applyGain (toGain (lufs - m.integrated()));
    return b;
}

static float lufsOf (const juce::AudioBuffer<float>& b, int from = 0)
{ LoudnessMeter m; m.prepare (sr); for (int i = from; i < b.getNumSamples(); ++i) m.process (b.getSample (0, i), b.getSample (1, i)); return m.integrated(); }

// Transport simulé : le réglage auto attend la lecture.
struct Transport final : juce::AudioPlayHead
{
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (playing); return i; }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; shared::tests::ownWindowFolder();
    Processor p; shared::PresetBank bank (p.state, presets, keptByPresets);
    p.setRateAndBufferSizeDetails (sr, block);
    auto failures = 0;
    const auto check = [&] (bool ok, const juce::String& what) { std::cout << (ok ? "OK     " : "ECHEC  ") << what << std::endl; failures += ! ok; };
    const auto set = [&] (const char* name, float v) { auto* x = p.state.getParameter (name); x->setValueNotifyingHost (x->convertTo0to1 (v)); };
    const auto get = [&] (const char* name) { return p.state.getRawParameterValue (name)->load(); };
    juce::MidiBuffer midi;
    std::function<void()> each = [] {};
    const auto run = [&] (juce::AudioBuffer<float> x)
    {
        for (int n = 0; n + block <= x.getNumSamples(); n += block) { juce::AudioBuffer<float> part (x.getArrayOfWritePointers(), 2, n, block); p.processBlock (part, midi); each(); }
        return x;
    };

    for (const auto& error : bank.errors()) check (false, error);
    const auto mix = makeMix (8, -18);
    for (int i = 0; i < (int) presets.size(); ++i)
    {
        bank.apply (i); p.prepareToPlay (sr, block);
        const auto out = run (mix); const auto lufs = lufsOf (out), target = get (id::target);
        check (bank.matches (i) && std::abs (lufs - target) < 0.9f && p.truePeakDb <= get (id::ceiling) + 0.1f,
               shared::PresetBank::nameOf (presets[(size_t) i]) + " : " + juce::String (lufs, 1) + " LUFS (cible " + juce::String (target, 1) + "), crete vraie "
                   + juce::String (p.truePeakDb, 2) + ", limiteur moyen " + juce::String (p.limiterAverage, 1) + " dB");
    }

    // Assistant : un mix trop faible et un mix déjà trop fort arrivent tous deux sur la cible.
    for (const auto level : { -27.0f, -9.0f })
    {
        bank.apply (3); set (id::input, 0); p.prepareToPlay (sr, block);
        p.assistant.start(); auto n = 0, total = 0;
        each = [&] { if (++n % 10 == 0) p.assistant.tick(); };
        const auto source = makeMix (8, level);
        while (p.assistant.running() && ++total < 15) run (source);
        each = [] {};
        const auto got = lufsOf (run (source));
        check (std::abs (got - loudPassageGoal (get (id::target), level)) < 0.7f && std::abs (get (id::input) - (-18 - level)) < 0.6f,
               "Assistant, mix a " + juce::String (level, 0) + " LUFS : " + juce::String (got, 1) + " LUFS, entree " + juce::String (get (id::input), 1)
                   + ", poussee " + juce::String (get (id::push), 1) + ", " + juce::String (total * 8) + " s | " + p.assistant.message());
        const auto kept = get (id::input); bank.apply (4);
        check (juce::exactlyEqual (get (id::input), kept), "Changer de preset garde l'entree calee");
    }

    // Comparaison à volume égal, référence comprise.
    set (id::input, 0); bank.apply (3); p.prepareToPlay (sr, block);
    const auto file = juce::File::createTempFile (".wav");
    {
        const auto loud = makeMix (12, -12);
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (32));
        writer->writeFromAudioSampleBuffer (loud, 0, loud.getNumSamples());
    }
    p.loadReference (file);
    for (int i = 0; i < 500 && p.reference.info().loading; ++i) juce::Thread::sleep (10);
    check (std::abs (p.reference.lufs() + 12) < 0.2f, "Reference chargee et mesuree : " + juce::String (p.reference.lufs(), 1) + " LUFS");
    run (mix); p.equalLoudness = true; float heard[3] {};
    for (int i = 0; i < 3; ++i) { p.setListen ((Listen) i); heard[i] = lufsOf (run (mix), (int) sr); }
    check (std::abs (heard[0] - heard[1]) < 0.5f && std::abs (heard[0] - heard[2]) < 0.5f,
           "Volume egal : master " + juce::String (heard[0], 1) + ", original " + juce::String (heard[1], 1) + ", reference " + juce::String (heard[2], 1));
    p.setNonRealtime (true);
    check (std::abs (lufsOf (run (mix), (int) sr) - p.after.integrated()) < 0.3f, "Bounce : toujours le master, au vrai volume");
    p.setNonRealtime (false);

    // L'original écouté sort avec exactement la latence annoncée.
    p.equalLoudness = false; p.setListen (Listen::original); p.prepareToPlay (sr, block);
    { const auto out = run (mix); const auto d = p.getLatencySamples(); float diff = 0; for (int i = 4800; i < out.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (out.getSample (0, i) - mix.getSample (0, i - d))); check (diff < 1.0e-6f, "Original : intact et aligne sur le master"); }
    p.setListen (Listen::master);

    juce::MemoryBlock saved; set (id::input, 3); p.getStateInformation (saved);
    { Processor q; shared::PresetBank other (q.state, presets, keptByPresets); q.setStateInformation (saved.getData(), (int) saved.getSize());
      check (other.current() == 3 && other.matches (3) && std::abs (q.state.getRawParameterValue (id::input)->load() - 3) < 0.01f && q.reference.file() == file && q.getListen() == Listen::master, "Sauvegarde : reglages, preset et reference retrouves"); }
    set (id::input, 0);

    // Morceau enregistré avant l'EQ à lampe.
    { const auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
      for (auto* name : { id::dose, id::weight, id::weightHz, id::dip, id::forward, id::forwardHz, id::tubeAir, id::tubeAirHz }) xml->removeChildElement (xml->getChildByAttribute ("id", name), true);
      juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old); Processor q; q.setStateInformation (old.getData(), (int) old.getSize());
      const auto t = q.readSettings().tube; check (t.amount > 0.99f && t.weight + t.dip + t.forward + t.air < 0.01f && std::abs (t.drive - get (id::drive)) < 0.01f, "Ancien morceau : son inchange, pas de couleur ajoutee"); }

    { juce::AudioProcessor::BusesLayout mono; mono.inputBuses.add (juce::AudioChannelSet::mono()); mono.outputBuses.add (juce::AudioChannelSet::mono());
      Processor q; check (q.setBusesLayout (mono), "Mono accepte"); q.prepareToPlay (sr, block); juce::AudioBuffer<float> one (1, block); auto fine = true;
      for (int n = 0; n < 200; ++n) { for (int i = 0; i < block; ++i) one.setSample (0, i, mix.getSample (0, n * block + i)); q.processBlock (one, midi); fine &= one.getMagnitude (0, block) <= 0.9f; } check (fine, "Mono : traite sous le plafond"); }

    p.prepareToPlay (sr, block);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    run (mix);
    std::cout << "CPU " << juce::String ((juce::Time::getMillisecondCounterHiRes() - start) / 80.0, 1) << " %" << std::endl;

    // Réglage auto : intro douce puis passage fort, d'un bout à l'autre comme dans Logic.
    Transport transport; p.setPlayHead (&transport);
    const auto playAuto = [&] (const juce::AudioBuffer<float>& x, bool playing)
    {
        transport.playing = playing;
        auto n = 0;
        each = [&] { if (++n % 10 == 0) { p.autopilot.tick(); if (p.autopilot.progress() > 0.94f) juce::Thread::sleep (30); } };
        run (x);
        each = [] {};
    };
    const auto awaitAuto = [&] (const juce::AudioBuffer<float>& x) // la lecture continue pendant le calcul
    { for (int i = 0; i < 200 && p.autopilot.running() && ! p.autopilot.following(); ++i) { playAuto (x, true); juce::Thread::sleep (30); } };
    const auto finishAuto = [&] { for (int i = 0; i < 4000 && p.autopilot.running(); ++i) { p.autopilot.tick(); juce::Thread::sleep (5); } };
    {
        p.reference.clear(); bank.apply (3); set (id::input, 0); p.prepareToPlay (sr, block);
        const auto wanted = std::min (get (id::target) + passageLift, get (id::ceiling) - profileOf (0).tightestPlr), oldPush = get (id::push); // jamais plus dense que le commerce
        p.startAuto();
        playAuto (makeMix (4, -14), false);
        check (p.autopilot.running() && p.autopilot.progress() < 0.01f, "Auto : attend que la lecture demarre");
        const auto quiet = makeMix (24, -26), loud = makeMix (36, -14);
        playAuto (quiet, true); awaitAuto (makeMix (1, -26));
        const auto first = get (id::input); std::cout << "       intro : entree " << first << " | " << p.autopilot.message() << std::endl;
        check (p.autopilot.following() && std::abs (first - 8) < 0.7f, "Auto : regle sur ce qu'il a entendu, puis continue d'ecouter");
        playAuto (loud, true); awaitAuto (makeMix (1, -14));
        std::cout << "       fort  : entree " << get (id::input) << " | " << p.autopilot.message() << std::endl;
        check (std::abs (get (id::input) + 4) < 0.7f, "Auto : recommence quand un passage plus fort arrive");
        transport.playing = false; finishAuto();
        const auto result = lufsOf (run (makeMix (12, -14)));
        check (! p.autopilot.running() && std::abs (result - wanted) < 0.8f, "Auto : s'arrete avec la lecture, resultat " + juce::String (result, 1) + " LUFS pour " + juce::String (wanted, 1));
        check (get (id::cut) <= cutOff + 0.5f, "Auto : coupe-bas laisse a Non");
        p.autopilot.undo();
        p.startAuto(); playAuto (makeMix (24, -6), true); transport.playing = false; finishAuto();
        const auto hot = lufsOf (run (makeMix (12, -6)));
        check (std::abs (hot + 6) < 0.5f, "Auto : morceau deja a -6, rendu a " + juce::String (hot, 1) + " LUFS | " + p.autopilot.message());
        p.autopilot.undo();
        check (bank.matches (3) && std::abs (get (id::input)) < 0.01f && juce::exactlyEqual (get (id::push), oldPush) && ! p.autopilot.canUndo(), "Auto : annuler rend les reglages d'avant");

        p.startAuto(); playAuto (makeMix (24, -14), true); awaitAuto (makeMix (1, -14)); set (id::drive, 0.9f); p.autopilot.tick();
        check (! p.autopilot.running() && std::abs (get (id::drive) - 0.9f) < 0.01f, "Auto : s'efface des qu'on touche un reglage");
        p.startAuto(); p.autopilot.stop(); check (! p.autopilot.running(), "Auto : s'arrete a la demande");
        bank.apply (3); set (id::input, 0); p.loadReference (file);
        for (int i = 0; i < 500 && p.reference.info().loading; ++i) juce::Thread::sleep (10);
        p.startAuto(); playAuto (makeMix (24, -14), true); transport.playing = false; finishAuto();
        check (p.autopilot.message().contains ("reference"), "Auto : utilise la reference chargee | " + p.autopilot.message());
        transport.playing = true;
    }

    std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
    auto& editor = dynamic_cast<Editor&> (*e);
    shared::tests::windowSizes (*e, editor.size(), check);
    auto count = 0; each = [&] { if (++count % 3 == 0) editor.tick(); };
    run (mix);
    editor.refreshPreset();
    const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
    {
        // Un choix dans le menu des presets tient, même si l'affichage se rafraîchit avant que le choix n'arrive.
        juce::ComboBox* box = nullptr;
        std::function<void (juce::Component&)> find = [&] (juce::Component& c)
        {
            for (auto* k : c.getChildren())
                if (auto* b = dynamic_cast<juce::ComboBox*> (k); b != nullptr && b->getTextWhenNothingSelected() == "Presets") box = b;
                else find (*k);
        };
        find (*e);
        const auto before = juce::jmax (0, bank.current());
        const auto wanted = (juce::jmax (0, bank.current()) + 2) % (int) presets.size();
        box->setSelectedId (wanted + 1, juce::sendNotificationAsync);
        editor.refreshPreset();
        ((juce::AsyncUpdater*) box)->handleUpdateNowIfNeeded(); // le choix arrive, comme un instant plus tard dans Logic
        const auto got = bank.current(); bank.apply (before); editor.refreshPreset();
        check (got == wanted, "Preset choisi au premier clic : " + juce::String (got) + " pour " + juce::String (wanted));
        // Pareil pour le menu Mode, pendant que l'interface continue de se rafraîchir.
        juce::ComboBox* modes = nullptr;
        std::function<void (juce::Component&)> findMode = [&] (juce::Component& c)
        {
            for (auto* k : c.getChildren())
                if (auto* b = dynamic_cast<juce::ComboBox*> (k); b != nullptr && b->getNumItems() == numModes) modes = b;
                else findMode (*k);
        };
        findMode (*e);
        const auto oldMode = p.mode(), wantedMode = (oldMode + 3) % numModes;
        modes->setSelectedId (wantedMode + 1, juce::sendNotificationAsync);
        editor.tick(); editor.refreshPreset();
        ((juce::AsyncUpdater*) modes)->handleUpdateNowIfNeeded();
        const auto gotMode = p.mode(); set (id::mode, (float) oldMode); editor.tick();
        check (gotMode == wantedMode, "Mode choisi au premier clic : " + juce::String (gotMode) + " pour " + juce::String (wantedMode));
    }
    juce::File target (juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "vernis.png")); target.deleteFile();
    { juce::FileOutputStream stream (target); juce::PNGImageFormat().writeImageToStream (image, stream); }
    // Chaque mode : même fenêtre, sa teinte.
    for (int m = 1; m < numModes; ++m)
    {
        set (id::mode, (float) m); editor.tick(); run (makeMix (1, -18));
        check (p.mode() == m, juce::String ("Mode choisi : ") + id::modeNames[m]);
        const auto shot = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
        juce::File other (target.getSiblingFile (target.getFileNameWithoutExtension() + "-" + juce::String (id::modeNames[m]).toLowerCase().removeCharacters ("&/ ") + ".png")); other.deleteFile();
        juce::FileOutputStream stream (other); juce::PNGImageFormat().writeImageToStream (shot, stream);
    }
    set (id::mode, 0);
    e.reset(); p.setPlayHead (nullptr);
    file.deleteFile();
    return failures != 0;
}
