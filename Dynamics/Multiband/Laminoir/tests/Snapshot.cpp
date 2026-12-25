// Fait passer un signal rythmé dans chaque preset, vérifie le traitement et enregistre une image de l'interface.
#include "../source/Processor.h"
#include "../source/Editor.h"
#include <tests/WindowSizes.h>
#include <iostream>

constexpr double sr = 48000;
constexpr int block = 480;

// Kick, accord qui s'éteint et charleston.
static juce::AudioBuffer<float> makeLoop (double seconds)
{
    juce::AudioBuffer<float> b (2, (int) (sr * seconds)); juce::Random random (1);
    const auto tau = juce::MathConstants<double>::twoPi;
    for (int i = 0; i < b.getNumSamples(); ++i)
    {
        const auto t = i / sr, beat = std::fmod (t, 0.5), bar = std::fmod (t, 2.0), hat = std::fmod (t, 0.25);
        const auto v = 0.5 * std::exp (-beat * 12) * std::sin (tau * (50 * beat + 4 * (1 - std::exp (-beat * 35))))
                     + 0.18 * std::exp (-bar * 2.5) * (std::sin (tau * 330 * t) + std::sin (tau * 495 * t))
                     + 0.1 * std::exp (-hat * 40) * (random.nextDouble() * 2 - 1);
        b.setSample (0, i, (float) v); b.setSample (1, i, (float) v);
    }
    return b;
}

static float levelDb (const juce::AudioBuffer<float>& b)
{
    const auto from = b.getNumSamples() / 2;
    return juce::Decibels::gainToDecibels (b.getRMSLevel (0, from, b.getNumSamples() - from));
}

// Écart entre passages forts et faibles, par tranches de 100 ms (90e et 10e centiles).
static float spread (const juce::AudioBuffer<float>& b)
{
    std::vector<float> v;
    for (int i = b.getNumSamples() / 2; i + 4800 <= b.getNumSamples(); i += 4800) v.push_back (juce::Decibels::gainToDecibels (b.getRMSLevel (0, i, 4800)));
    std::sort (v.begin(), v.end());
    return v[v.size() * 9 / 10] - v[v.size() / 10];
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; shared::tests::ownWindowFolder();
    laminoir::Processor p; shared::PresetBank bank (p.state, laminoir::presets);
    p.setRateAndBufferSizeDetails (sr, block);
    std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
    auto& editor = dynamic_cast<laminoir::Editor&> (*e);
    const auto source = makeLoop (8); juce::MidiBuffer midi;
    auto failures = 0;
    const auto check = [&] (bool ok, const juce::String& what) { std::cout << (ok ? "OK     " : "ECHEC  ") << what << std::endl; failures += ! ok; };

    shared::tests::windowSizes (*e, editor.size(), check);

    const auto render = [&]
    {
        auto out = source; p.prepareToPlay (sr, block);
        for (int n = 0; n < out.getNumSamples() / block; ++n)
        {
            juce::AudioBuffer<float> part (out.getArrayOfWritePointers(), 2, n * block, block);
            p.processBlock (part, midi);
            if (n % 3 == 0) editor.tick();
        }
        return out;
    };

    for (const auto& error : bank.errors()) check (false, error);
    for (int i = 0; i < (int) laminoir::presets.size(); ++i)
    {
        bank.apply (i);
        const auto out = render(); const auto change = levelDb (out) - levelDb (source);
        check (bank.matches (i) && bank.current() == i && std::abs (change) < 4.0f,
               shared::PresetBank::nameOf (laminoir::presets[(size_t) i]) + " : volume " + juce::String (change, 1) + " dB, crete "
                   + juce::String (juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples())), 1)
                   + " dB, ecart fort/faible " + juce::String (spread (source), 1) + " -> " + juce::String (spread (out), 1) + " dB");
    }

    bank.apply (3);
    juce::MemoryBlock saved; p.getStateInformation (saved);
    bank.apply (0); p.setStateInformation (saved.getData(), (int) saved.getSize());
    check (bank.current() == 3 && bank.matches (3), "Sauvegarde : reglages et nom du preset retrouves");
    p.state.getParameter ("depth")->setValueNotifyingHost (0.1f);
    check (bank.current() == 3 && ! bank.matches (3), "Reglage modifie : signale comme tel");

    bank.apply (0);
    // Glisser une séparation à la souris sur le spectre règle la coupure.
    auto& view = editor.spectrum;
    const auto mouse = [&] (float x, bool dragged)
    {
        const juce::Point<float> from { view.toX (90.0f), 120.0f };
        const auto now = juce::Time::getCurrentTime();
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { x, 120.0f }, juce::ModifierKeys::leftButtonModifier,
                                 1.0f, 0, 0, 0, 0, &view, &view, now, from, now, 1, dragged);
    };
    view.mouseDown (mouse (view.toX (90.0f), false));
    view.mouseDrag (mouse (view.toX (250.0f), true));
    view.mouseUp (mouse (view.toX (250.0f), true));
    const auto moved = p.state.getRawParameterValue ("lowHz")->load();
    check (std::abs (moved - 250.0f) < 3.0f, "Separation glissee de 90 a " + juce::String (moved) + " Hz");
    bank.apply (0);

    const auto start = juce::Time::getMillisecondCounterHiRes();
    const auto out = render();
    std::cout << "CPU " << (juce::Time::getMillisecondCounterHiRes() - start) / 80.0 << " %" << std::endl;
    check (spread (out) < spread (source) - 5.0f, "A fond : dynamique resserree");

    const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
    juce::File file (juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "laminoir.png")); file.deleteFile();
    juce::FileOutputStream stream (file); juce::PNGImageFormat().writeImageToStream (image, stream);
    return failures != 0;
}
