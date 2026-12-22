// Joue chaque preset, vérifie la sauvegarde et les liaisons, puis enregistre une image de chaque page.
// Argument : préfixe des images à écrire.
#include "../source/Processor.h"
#include "../source/Editor.h"
#include <iostream>

using namespace limaille;
constexpr double sr = 48000; constexpr int block = 512;

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; auto failures = 0;
    const auto check = [&] (bool ok, const juce::String& what) { std::cout << (ok ? "OK     " : "ECHEC  ") << what << std::endl; failures += ! ok; };
    Processor p; shared::PresetBank bank (p.state, factoryPresets()); p.setPlayConfigDetails (0, 2, sr, block);
    const auto play = [&] (std::initializer_list<int> notes, double held, double after, juce::AudioBuffer<float>* keep = nullptr, std::function<void()> each = {})
    {
        juce::AudioBuffer<float> io (2, block); const auto total = (int) ((held + after) * sr / block), up = (int) (held * sr / block); if (keep != nullptr) keep->setSize (2, total * block);
        for (int b = 0; b < total; ++b)
        {
            juce::MidiBuffer midi; if (b == 0) for (const auto n : notes) midi.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0); if (b == up) for (const auto n : notes) midi.addEvent (juce::MidiMessage::noteOff (1, n), 17);
            p.processBlock (io, midi); if (keep != nullptr) for (int c = 0; c < 2; ++c) keep->copyFrom (c, b * block, io, c, 0, block); if (each) each();
        }
    };
    for (const auto& e : bank.errors()) check (false, e);
    for (int i = 0; i < (int) factoryPresets().size(); ++i)
    {
        const auto& preset = factoryPresets()[(size_t) i]; bank.apply (i); p.prepareToPlay (sr, block); juce::AudioBuffer<float> out;
        const juce::String kind (preset.category); if (kind == "Bass") play ({ 48 }, 1.5, 0.5, &out); else if (kind == "FX") play ({ 60, 64, 67 }, 4, 0.5, &out); // une montée se juge entière
        else play ({ 60, 64, 67 }, 1.5, 0.5, &out);
        const auto peak = juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples())); auto loud = 0.0f; for (int n = 0; n + 9600 <= out.getNumSamples(); n += 4800) loud = juce::jmax (loud, out.getRMSLevel (0, n, 9600)); const auto rms = juce::Decibels::gainToDecibels (loud);
        check (bank.matches (i) && peak < -0.5f && rms > -26 && rms < -11, juce::String (preset.name).paddedRight (' ', 20) + " crete " + juce::String (peak, 1) + ", passage fort " + juce::String (rms, 1) + " dB");
    }
    {
        bank.apply (5); juce::MemoryBlock m; p.getStateInformation (m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); shared::PresetBank other (q.state, factoryPresets());
        check (other.current() == 5 && other.matches (5) && q.shape (0).text() == p.shape (0).text(), "Sauvegarde : reglages, matrice et dessins retrouves");
        bank.apply (0); check (p.shape (0).points.size() == 3 && p.macroName (0) == "Macro 1", "Un preset sans dessin efface celui du precedent");
        const auto target = specs()[(size_t) indexOf ("f1_cut")].target; const auto s = p.connect (source::lfo1, target, 0.3f); check (s == 0 && (int) p.plain (slotParam (0, slot::target)) == target, "Liaison creee"); p.disconnect (s); check (bank.matches (0), "Liaison retiree sans trace");
    }
    if (argc < 2) return failures != 0;
    View::forced = true; bank.apply (1); p.prepareToPlay (sr, block); std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); auto& editor = dynamic_cast<Editor&> (*e);
    const auto shot = [&] (int page, const char* name)
    {
        editor.show (page); editor.tick(); editor.refreshPreset(); const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
        const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1]) + name + ".png"); file.deleteFile(); juce::FileOutputStream stream (file); juce::PNGImageFormat().writeImageToStream (image, stream);
    };
    for (const auto& [preset, page, name] : { std::tuple { 7, 0, "-osc" }, { 7, 1, "-mix" }, { 1, 2, "-matrix" }, { 1, 3, "-global" }, { 5, 0, "-growl" } })
    { bank.apply (preset); p.prepareToPlay (sr, block); play ({ 48, 55, 64 }, 5, 0, nullptr); juce::AudioBuffer<float> io (2, block); juce::MidiBuffer m; p.processBlock (io, m); shot (page, name); p.reset(); p.keyboard.reset(); }
    return failures != 0;
}
