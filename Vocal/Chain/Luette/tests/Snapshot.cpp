// Passe une voix dans chaque preset, vérifie « Caler ma voix », l'écoute de l'original et la sauvegarde, puis enregistre une image de l'interface.
// Arguments : image à écrire, puis fichiers de voix (WAV ou AIFF).
#include "../source/Processor.h"
#include "../source/Editor.h"
#include <tests/WindowSizes.h>
#include <iostream>

using namespace luette;
constexpr double sr = 48000;
constexpr int block = 480;
using Buffer = juce::AudioBuffer<float>;

static float lufsOf (const Buffer& b, int from = 0)
{ LoudnessMeter m; m.prepare (sr); for (int i = from; i < b.getNumSamples(); ++i) m.process (b.getSample (0, i), b.getSample (b.getNumChannels() - 1, i)); return m.integrated(); }

// Aigu (au-dessus de 9 kHz) par rapport au volume, et écart entre passages forts et faibles d'une voix.
static std::pair<float, float> character (const Buffer& b)
{
    Biquad h; h.set (Biquad::highPass (sr, 9000)); double high = 0; std::vector<float> steps; double sum = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const auto v = h.process (b.getSample (0, i), 0); high += v * v; sum += (double) b.getSample (0, i) * b.getSample (0, i);
        if ((i + 1) % 2400 == 0) { const auto db = (float) (10 * std::log10 (sum / 2400 + 1e-12)); if (db > -50) steps.push_back (db); sum = 0; }
    }
    return { (float) (10 * std::log10 (high / b.getNumSamples() + 1e-12)) - lufsOf (b), percentile (steps, 0.95) - percentile (steps, 0.25) };
}

static Buffer load (const juce::File& f, float lufs, float gap = 55)
{
    juce::AudioFormatManager formats; formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (f));
    if (r == nullptr) { std::cout << "Illisible : " << f.getFullPathName() << std::endl; std::exit (2); }
    Buffer raw (1, (int) r->lengthInSamples); r->read (&raw, 0, raw.getNumSamples(), 0, true, false);
    const auto length = (int) (raw.getNumSamples() * sr / r->sampleRate) - 8;
    Buffer b (2, length); juce::LagrangeInterpolator i; i.process (r->sampleRate / sr, raw.getReadPointer (0), b.getWritePointer (0), length);
    // Souffle de pièce, « gap » dB sous la voix.
    b.applyGain (0, 0, length, toGain (lufs - 3 - [&] { Buffer c (1, length); c.copyFrom (0, 0, b, 0, 0, length); return lufsOf (c) - 3; }()));
    juce::Random random (2); const auto hiss = toGain (lufs - gap);
    for (int n = 0; n < length; ++n) b.addSample (0, n, hiss * (2 * random.nextFloat() - 1));
    b.copyFrom (1, 0, b, 0, 0, length);
    return b;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; shared::tests::ownWindowFolder();
    if (argc < 3) { std::cout << "Usage : LuetteSnapshot image.png voix.aiff..." << std::endl; return 2; }
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    Processor p; shared::PresetBank bank (p.state, presets, keptByPresets);
    p.setRateAndBufferSizeDetails (sr, block);
    auto failures = 0;
    const auto check = [&] (bool ok, const juce::String& what) { std::cout << (ok ? "OK     " : "ECHEC  ") << what << std::endl; failures += ! ok; };
    const auto get = [&] (const char* name) { return p.state.getRawParameterValue (name)->load(); };
    juce::MidiBuffer midi;
    std::function<void()> each = [] {};
    const auto run = [&] (Buffer x)
    { for (int n = 0; n + block <= x.getNumSamples(); n += block) { Buffer part (x.getArrayOfWritePointers(), x.getNumChannels(), n, block); p.processBlock (part, midi); each(); } return x; };

    for (const auto& error : bank.errors()) check (false, error);

    Buffer voice;
    for (int a = 2; a < argc; ++a)
    {
        for (const auto level : { -33.0f, -12.0f })
        {
            const auto file = cwd.getChildFile (argv[a]); const auto source = load (file, level);
            p.prepareToPlay (sr, block); p.assistant.start (Assistant::Goal::fit); auto n = 0, loops = 0;
            each = [&] { if (++n % 10 == 0) p.assistant.tick(); };
            while (p.assistant.running() && ++loops < 6) run (source);
            each = [] {};
            check (std::abs (get (id::input) - (referenceLufs - level)) < 1.5f, file.getFileNameWithoutExtension() + " a " + juce::String (level, 0) + " LUFS : entree " + juce::String (get (id::input), 1)
                   + ", coupe-bas " + juce::String (get (id::cut), 0) + ", sifflantes " + juce::String (get (id::sibHz), 0) + ", gate " + juce::String (get (id::gate), 1) + ", debruitage " + juce::String (get (id::denoise), 2) + " | " + p.assistant.message());
            voice = source;
        }
        for (int i = 0; i < (int) presets.size(); ++i)
        {
            const auto kept = get (id::input) + get (id::cut) + get (id::sibHz) + get (id::gate) + get (id::denoise) + get (id::depth);
            bank.apply (i); p.prepareToPlay (sr, block);
            float worst[3] {}, sum[2] {}; auto blocks = 0; for (auto* m : { &p.sibDb, &p.peaksDb, &p.bodyDb }) *m = 0.0f;
            each = [&] { const float now[] { p.sibDb.exchange (0), p.peaksDb.exchange (0), p.bodyDb.exchange (0) }; for (int k = 0; k < 3; ++k) worst[k] = juce::jmax (worst[k], now[k]);
                         if (now[1] + now[2] > 0.5f) { sum[0] += now[1]; sum[1] += now[2]; ++blocks; } };
            const auto out = run (voice); each = [] {}; const auto lufs = lufsOf (out), peak = juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples()));
            const auto was = character (voice), z = character (out); const auto brighter = z.first - was.first, tighter = was.second - z.second;
            if (i == 2)
            {
                // Sans le dé-esseur, qui baisse exprès les S : on juge ici la couleur et la densité de la voix.
                auto* s = p.state.getParameter (id::sib); const auto before = s->getValue(); s->setValueNotifyingHost (0); p.prepareToPlay (sr, block);
                const auto bare = character (run (voice)); s->setValueNotifyingHost (before);
                check (bare.first - was.first > 2 && was.second - bare.second > 2, "Tout devant : nettement plus clair et plus dense (" + juce::String (bare.first - was.first, 1) + " / " + juce::String (was.second - bare.second, 1) + " dB)");
            }
            check (bank.matches (i) && std::abs (lufs - referenceLufs) < 4 && peak < -0.5f && juce::approximatelyEqual (kept, get (id::input) + get (id::cut) + get (id::sibHz) + get (id::gate) + get (id::denoise) + get (id::depth)),
                   shared::PresetBank::nameOf (presets[(size_t) i]).paddedRight (' ', 28) + juce::String (lufs, 1) + " LUFS, crete " + juce::String (peak, 1) + " | aigu " + juce::String (brighter, 1) + ", ecarts " + juce::String (-tighter, 1) + " | s " + juce::String (worst[0], 1)
                       + ", cretes max " + juce::String (worst[1], 1) + " moy " + juce::String (sum[0] / (float) juce::jmax (1, blocks), 1) + ", tenue max " + juce::String (worst[2], 1) + " moy " + juce::String (sum[1] / (float) juce::jmax (1, blocks), 1));
        }
    }

    // Mode auto, sur la même voix rendue boueuse et sourde : l'équilibre se rapproche du repère, la couleur ne bouge pas.
    {
        auto bad = voice; Biquad mud, dark; mud.set (Biquad::bell (sr, 320, 8, 1)); dark.set (Biquad::highShelf (sr, 2200, -7));
        for (int i = 0; i < bad.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) bad.setSample (c, i, (float) dark.process (mud.process (bad.getSample (c, i), c), c));
        bank.apply (0); const auto colourBefore = get (id::air) + get (id::warm) + get (id::impact) + get (id::bright) + get (id::twin);
        p.state.getParameter (id::toneOn)->setValueNotifyingHost (0);
        p.prepareToPlay (sr, block); p.assistant.start (Assistant::Goal::mix); auto n = 0, loops = 0;
        each = [&] { if (++n % 10 == 0) p.assistant.tick(); }; while (p.assistant.running() && ++loops < 6) run (bad); each = [] {};
        p.prepareToPlay (sr, block); const auto out = run (bad);
        const auto off = [] (const Buffer& b) { std::vector<float> m (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples()); const auto f = analyseVoice (m, m.size(), sr); const auto mid = f.band (560, 1800);
                                               return std::pair { f.band (250, 520) - mid, f.band (2300, 5200) - mid }; };
        const auto was = off (bad), now = off (out); const auto level = lufsOf (out);
        check (now.first < was.first - 1.5f && now.second > was.second + 1.5f && std::abs (level - referenceLufs) < 3 && get (id::toneOn) > 0.5f
               && juce::approximatelyEqual (colourBefore, get (id::air) + get (id::warm) + get (id::impact) + get (id::bright) + get (id::twin)),
               "Mode auto : boue " + juce::String (was.first, 1) + " -> " + juce::String (now.first, 1) + ", presence " + juce::String (was.second, 1) + " -> " + juce::String (now.second, 1) + ", " + juce::String (level, 1) + " LUFS | " + p.assistant.message());
        for (int i = 0; i < 12; ++i) p.assistant.forgetIfChanged();
        check (p.assistant.message().isNotEmpty(), "Mode auto : message conserve tant que rien ne bouge");
    }

    // Prise bruyante : le bruit n'est que 22 dB sous la voix. Depuis 0.5.0 la gate atténue en douceur (-15 dB par défaut) :
    // on attend 15 dB de moins dans les pauses, et non plus 35.
    {
        const auto noisy = load (cwd.getChildFile (argv[argc - 1]), -20, 22);
        p.prepareToPlay (sr, block); p.assistant.start (Assistant::Goal::fit); auto n = 0, loops = 0;
        each = [&] { if (++n % 10 == 0) p.assistant.tick(); }; while (p.assistant.running() && ++loops < 6) run (noisy); each = [] {};
        bank.apply (3); p.prepareToPlay (sr, block); const auto out = run (noisy);
        const auto quietest = [&] (const Buffer& b) { auto best = 1.0f; for (int i = (int) sr; i + 4800 < b.getNumSamples(); i += 480) best = juce::jmin (best, b.getRMSLevel (0, i, 4800)); return juce::Decibels::gainToDecibels (best); };
        check (quietest (out) < quietest (noisy) - 15 && p.getLatencySamples() > 1000, "Prise bruyante : pauses de " + juce::String (quietest (noisy), 1) + " a " + juce::String (quietest (out), 1) + " dB, gate " + juce::String (get (id::gate), 1)
               + ", debruitage " + juce::String (get (id::denoise), 2) + ", retard " + juce::String (p.getLatencySamples()) + " | " + p.assistant.message());
        p.original = true; p.prepareToPlay (sr, block); const auto plain = run (noisy); const auto d = p.getLatencySamples(); const auto ratio = plain.getSample (0, 200000 + d) / noisy.getSample (0, 200000); auto diff = 0.0f;
        for (int i = 200000; i < 201000; ++i) diff = juce::jmax (diff, std::abs (plain.getSample (0, i + d) - ratio * noisy.getSample (0, i)));
        check (diff < 2.0e-3f, "Original : aligne, debruitage compris"); p.original = false; voice = noisy;
        p.prepareToPlay (sr, block); const auto t = juce::Time::getMillisecondCounterHiRes(); run (noisy); std::cout << "CPU avec debruitage " << juce::String ((juce::Time::getMillisecondCounterHiRes() - t) / (noisy.getNumSamples() / sr * 10), 1) << " %" << std::endl;
        juce::MemoryBlock m; p.getStateInformation (m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); q.setRateAndBufferSizeDetails (sr, block); q.prepareToPlay (sr, block); check (q.noiseKnown() && q.getLatencySamples() == p.getLatencySamples(), "Bruit appris sauvegarde avec le projet");
    }
    bank.apply (3); p.prepareToPlay (sr, block); run (voice);
    const auto treated = lufsOf (run (voice), (int) sr); p.original = true; const auto plain = run (voice);
    check (std::abs (lufsOf (plain, (int) sr) - treated) < 0.5f, "Original a volume egal : " + juce::String (lufsOf (plain, (int) sr), 1) + " contre " + juce::String (treated, 1));
    p.setNonRealtime (true); check (std::abs (lufsOf (run (voice), (int) sr) - treated) < 0.3f && std::abs (run (voice).getSample (0, 48000) - plain.getSample (0, 48000)) > 1.0e-6f, "Bounce : toujours la voix traitee");
    p.setNonRealtime (false); p.original = false;

    juce::MemoryBlock saved; p.getStateInformation (saved);
    { Processor q; shared::PresetBank other (q.state, presets, keptByPresets); q.setStateInformation (saved.getData(), (int) saved.getSize());
      check (other.current() == 3 && other.matches (3) && std::abs (q.state.getRawParameterValue (id::input)->load() - get (id::input)) < 0.06f, "Sauvegarde : reglages et preset retrouves"); }

    for (const auto& [in, out] : { std::pair { 1, 1 }, { 1, 2 } })
    {
        juce::AudioProcessor::BusesLayout l; l.inputBuses.add (juce::AudioChannelSet::canonicalChannelSet (in)); l.outputBuses.add (juce::AudioChannelSet::canonicalChannelSet (out));
        Processor q; check (q.setBusesLayout (l), juce::String (in) + " vers " + juce::String (out) + " accepte");
        shared::PresetBank (q.state, presets, keptByPresets).apply (7); q.prepareToPlay (sr, block); Buffer part (juce::jmax (in, out), block); auto apart = 0.0f, loud = 0.0f;
        for (int n = 0; n + block < (int) sr * 3; n += block) { part.clear(); part.copyFrom (0, 0, voice, 0, n, block); q.processBlock (part, midi); loud = juce::jmax (loud, part.getMagnitude (0, block)); if (out == 2) for (int i = 0; i < block; ++i) apart = juce::jmax (apart, std::abs (part.getSample (0, i) - part.getSample (1, i))); }
        check (loud > 0.05f && (out == 1 || apart > 0.01f), "  son present" + juce::String (out == 2 ? ", et large" : ""));
    }

    p.prepareToPlay (sr, block);
    const auto start = juce::Time::getMillisecondCounterHiRes(); run (voice);
    std::cout << "CPU " << juce::String ((juce::Time::getMillisecondCounterHiRes() - start) / (voice.getNumSamples() / sr * 10), 1) << " %" << std::endl;

    std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
    auto& editor = dynamic_cast<Editor&> (*e);
    shared::tests::windowSizes (*e, editor.size(), check);
    { p.assistant.start (Assistant::Goal::mix); auto n = 0, loops = 0; each = [&] { if (++n % 10 == 0) p.assistant.tick(); }; while (p.assistant.running() && ++loops < 6) run (voice); p.prepareToPlay (sr, block); }
    auto count = 0; each = [&] { if (++count % 3 == 0) editor.tick(); };
    { Buffer part (2, (int) (sr * 6.4)); for (int c = 0; c < 2; ++c) part.copyFrom (c, 0, voice, c, 0, part.getNumSamples()); run (part); }
    editor.refreshPreset();
    const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
    const auto target = cwd.getChildFile (argv[1]); target.deleteFile();
    { juce::FileOutputStream stream (target); juce::PNGImageFormat().writeImageToStream (image, stream); }

    // Seconde image : les réglages avancés ouverts.
    for (auto* child : editor.size().stage.getChildren())
        if (auto* gear = dynamic_cast<juce::Button*> (child); gear != nullptr && gear->getName() == "Settings") gear->setToggleState (true, juce::sendNotificationSync);
    const auto open = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
    const auto second = target.getSiblingFile (target.getFileNameWithoutExtension() + "-advanced.png"); second.deleteFile();
    { juce::FileOutputStream stream (second); juce::PNGImageFormat().writeImageToStream (open, stream); }

    // Troisième image : les temps de réverbe, au tempo d'un morceau à 128 BPM.
    for (auto* child : editor.size().stage.getChildren())
        if (auto* gear = dynamic_cast<juce::Button*> (child); gear != nullptr && gear->getName() == "Settings") gear->setToggleState (false, juce::sendNotificationSync);
    p.bpm = 128; editor.showTimes(); editor.tick();
    const auto times = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
    const auto third = target.getSiblingFile (target.getFileNameWithoutExtension() + "-times.png"); third.deleteFile();
    { juce::FileOutputStream stream (third); juce::PNGImageFormat().writeImageToStream (times, stream); }
    return failures != 0;
}
