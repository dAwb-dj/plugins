// Fait tourner le plugin avec un faux transport, vérifie le traitement et enregistre une image de l'interface.
#include "../source/Processor.h"
#include "../source/Presets.h"
#include "../source/Editor.h"
#include <tests/WindowSizes.h>
#include <iostream>

struct Head final : juce::AudioPlayHead
{
    double ppq = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    { PositionInfo p; p.setIsPlaying (playing); p.setBpm (120.0); p.setPpqPosition (ppq); return p; }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; shared::tests::ownWindowFolder();
    ressac::Processor p; Head head; p.setPlayHead (&head);
    constexpr double sr = 48000; constexpr int block = 480;
    p.setRateAndBufferSizeDetails (sr, block); p.prepareToPlay (sr, block);
    juce::AudioBuffer<float> b (p.getTotalNumInputChannels(), block); juce::MidiBuffer m;
    float onBeat = 0, offBeat = 0;
    for (int n = 0; n < 240; ++n)
    {
        head.ppq = n * block * 2.0 / sr;
        for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < block; ++i)
            b.setSample (c, i, 0.7f * (float) std::sin (0.0144 * (n * block + i)));
        p.processBlock (b, m);
        if (n % 50 == 2) onBeat = juce::jmax (onBeat, b.getMagnitude (0, 0, block));
        if (n % 50 == 48) offBeat = juce::jmax (offBeat, b.getMagnitude (0, 0, block));
    }
    juce::MemoryBlock saved; p.state.getParameter ("mix")->setValueNotifyingHost (0.3f); p.getStateInformation (saved);
    p.state.getParameter ("mix")->setValueNotifyingHost (1.0f); p.setStateInformation (saved.getData(), (int) saved.getSize());
    const auto restored = std::abs (p.state.getParameter ("mix")->getValue() - 0.3f) < 0.01f;
    p.state.getParameter ("mix")->setValueNotifyingHost (1.0f);

    // Presets : réglages existants, valeurs dans les bornes, chaque preset retrouvé après chargement.
    bool presetsOk = true;
    for (bool midi : { false, true })
    {
        const auto& list = ressac::factoryPresets (midi);
        shared::PresetBank bank (p.state, list);
        for (auto& error : bank.errors()) { presetsOk = false; std::cout << error << std::endl; }
        for (int i = 0; i < (int) list.size(); ++i)
        {
            bank.apply (i);
            int same = 0;
            for (int k = 0; k < (int) list.size(); ++k) same += bank.matches (k) ? 1 : 0;
            if (bank.current() != i || same != 1) { presetsOk = false; std::cout << "doublon : " << list[(size_t) i].name << std::endl; }
        }
        std::cout << list.size() << " presets" << std::endl;
    }
    shared::PresetBank (p.state, ressac::factoryPresets (false)).apply (1);

    bool metersOk = true, sizesOk = true;
    const auto check = [&] (bool good, const juce::String& what) { std::cout << (good ? "OK     " : "ECHEC  ") << what << std::endl; sizesOk = sizesOk && good; };
    for (bool details : { false, true })
    {
        p.state.state.setProperty ("details", details, nullptr);
        std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor());
        auto& zoom = dynamic_cast<ressac::Editor&> (*e).size();
        shared::tests::windowSizes (*e, zoom, check);
        for (int n = 0; n < 50; ++n)
        {
            head.ppq += block * 2.0 / sr;
            for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < block; ++i) b.setSample (c, i, 0.5f * (float) std::sin (0.0144 * (n * block + i)));
            p.processBlock (b, m);
        }
        metersOk = metersOk && p.inputPeak.held > 0.45f && p.outputPeak.held > 0.3f;
        for (auto* child : zoom.stage.getChildren()) if (auto* meters = dynamic_cast<shared::style::Meters*> (child)) meters->tick();
        const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
        auto out = juce::File::getCurrentWorkingDirectory().getChildFile (argc > 1 ? argv[1] : "ressac")
                       .withFileExtension (details ? "details.png" : "png");
        out.deleteFile();
        juce::FileOutputStream stream (out);
        juce::PNGImageFormat().writeImageToStream (image, stream);

        // Déplier les réglages agrandit la fenêtre à la taille en cours, les replier la rend.
        zoom.set (0.75f, true); const auto before = e->getHeight(); juce::Button* settings = nullptr;
        for (auto* child : zoom.stage.getChildren()) if (auto* b = dynamic_cast<juce::Button*> (child); b != nullptr && b->getButtonText() == "Settings") settings = b;
        settings->onClick(); const auto after = e->getHeight(), width = e->getWidth(); settings->onClick();
        check (std::abs (std::abs (after - before) - 87) <= 1 && width == 510 && e->getHeight() == before, "Settings a 75 % : la hauteur suit, puis revient"); shared::style::Zoom::folder.deleteRecursively();
    }
    const auto ok = onBeat < 0.1f && offBeat > 0.6f && restored && presetsOk && metersOk && sizesOk;
    std::cout << "temps=" << onBeat << " contretemps=" << offBeat << " etat=" << restored << (ok ? " OK" : " ECHEC") << std::endl;
    return ok ? 0 : 1;
}
