// Joue chaque preset, vérifie la sauvegarde et les liaisons, puis enregistre une image de chaque page.
// Argument : préfixe des images à écrire.
#include "../source/Processor.h"
#include "../source/Editor.h"
#include <iostream>

using namespace limaille;
constexpr double sr = 48000; constexpr int block = 512;

/** Sonie la plus forte sur 400 ms (pondération K de la norme BS.1770, coefficients pour 48 kHz) : l'oreille plutôt que la seule énergie, sinon les basses semblent trop fortes. */
static float loudness (const juce::AudioBuffer<float>& in)
{
    const auto n = in.getNumSamples(); std::vector<double> power ((size_t) n, 0.0);
    for (int c = 0; c < 2; ++c)
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0, z1 = 0, z2 = 0;
        for (int i = 0; i < n; ++i)
        {
            const double x = in.getSample (c, i), y = 1.53512485958697 * x - 2.69169618940638 * x1 + 1.19839281085285 * x2 + 1.69065929318241 * y1 - 0.73248077421585 * y2;
            const auto z = y - 2 * y1 + y2 + 1.99004745483398 * z1 - 0.99007225036621 * z2; x2 = x1; x1 = x; y2 = y1; y1 = y; z2 = z1; z1 = z; power[(size_t) i] += z * z;
        }
    }
    auto most = 1.0e-9; for (int start = 0; start + 19200 <= n; start += 4800) { auto sum = 0.0; for (int i = 0; i < 19200; ++i) sum += power[(size_t) (start + i)]; most = std::max (most, sum / 19200); }
    return (float) (-0.691 + 10 * std::log10 (most));
}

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
        const auto peak = juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples())); const auto lufs = loudness (out);
        check (bank.matches (i) && peak < -0.5f && (i == 0 || std::abs (lufs + 18) < 1.6f), juce::String (preset.name).paddedRight (' ', 20) + " crete " + juce::String (peak, 1) + " dB, sonie " + juce::String (lufs, 1) + " LUFS");
    }
    {
        bank.apply (5); juce::MemoryBlock m; p.getStateInformation (m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); shared::PresetBank other (q.state, factoryPresets());
        check (other.current() == 5 && other.matches (5) && q.shape (0).text() == p.shape (0).text(), "Sauvegarde : reglages, matrice et dessins retrouves");
        bank.apply (0); check (p.shape (0).points.size() == 3 && p.macroName (0) == "Macro 1", "Un preset sans dessin efface celui du precedent");
        const auto target = specs()[(size_t) indexOf ("f1_cut")].target; const auto s = p.connect (source::lfo1, target, 0.3f); check (s == 0 && (int) p.plain (slotParam (0, slot::target)) == target, "Liaison creee"); p.disconnect (s); check (bank.matches (0), "Liaison retiree sans trace");
    }
    {
        // Effets posés, déplacés, copiés : réglages et liaisons suivent.
        bank.apply (0); p.setUnit (0, Fx::delay); p.setUnit (1, Fx::reverb); p.setUnit (2, Fx::chorus); const auto aim = specs()[(size_t) fxParam (0, fx::knob + 3)].target; const auto s = p.connect (source::macro1, aim, 0.5f);
        p.change (fxParam (0, fx::knob + 3), 0.9f); p.moveUnit (0, 2); const auto landed = p.kind (0) == Fx::reverb && p.kind (1) == Fx::chorus && p.kind (2) == Fx::delay && std::abs (p.plain (fxParam (2, fx::knob + 3)) - 0.9f) < 1.0e-4f;
        check (landed && paramAt ((int) p.plain (slotParam (s, slot::target))) == fxParam (2, fx::knob + 3), "Effet deplace : l'ordre, les reglages et la liaison suivent");
        p.copyUnit (0); check (p.kind (0) == Fx::reverb && p.kind (1) == Fx::reverb && p.kind (2) == Fx::chorus && p.kind (3) == Fx::delay && paramAt ((int) p.plain (slotParam (s, slot::target))) == fxParam (3, fx::knob + 3), "Effet duplique juste apres l'original");
        p.moveUnit (3, 8); check (p.kind (8) == Fx::delay && p.kind (3) == Fx::none, "Effet envoye dans le bus A"); p.setUnit (8, Fx::none); check (p.plain (slotParam (s, slot::source)) < 0.5f, "Effet retire : sa liaison aussi");
        p.setUnit (4, Fx::splitTwo); p.setUnit (5, Fx::eq); check (p.splitBefore (5) == Fx::splitTwo && p.splitBefore (4) == Fx::none, "Bandes proposees apres un separateur");
        p.setUnit (6, Fx::delay); check (p.parameter (fxParam (6, fx::knob)).getCurrentValueAsText() == "1/8 D" && std::abs (p.fxValue (6, 0, "1/4") - 6 / 15.0f) < 1.0e-4f && p.title (fxParam (6, fx::knob + 3)) == "Feedback" && p.family (fxParam (6, 0)) == "Main 7 Delay", "Noms et valeurs des boutons lisibles");
    }
    {
        // Presets de l'utilisateur, dans un dossier provisoire.
        Library::root = juce::File::createTempFile ("limaille-presets"); Library library; bank.apply (10); p.change (indexOf ("a_detune"), 41); p.setMacroName (0, "Mine"); p.setShape (1, Shape::parse ("0,0.2,0;1,0.9,0")); const auto file = Library::fileFor ("Lead", "Essai: a/b");
        const auto saved = Library::save (p, file); library.scan(); check (saved && library.items.size() == 1 && library.items[0].category == "Lead" && library.matches (p, library.items[0].file), "Preset enregistre et retrouve : " + (library.items.empty() ? juce::String() : library.items[0].name));
        bank.apply (0); check (! library.matches (p, library.items[0].file), "Un autre son ne lui ressemble pas"); const auto loaded = Library::load (p, library.items[0].file);
        check (loaded && library.matches (p, library.items[0].file) && std::abs (p.plain (indexOf ("a_detune")) - 41) < 0.01f && p.macroName (0) == "Mine" && p.kind (1) == Fx::reverb, "Preset recharge : reglages, effets, dessins et noms de macros");
        juce::MemoryBlock m; p.getStateInformation (m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); Library again; check (again.matches (q, library.items[0].file), "Le projet rouvert retrouve ce preset");
        const auto bad = Library::root.getChildFile ("casse" + Library::extension()); bad.replaceWithText ("<rien"); check (! Library::load (p, bad), "Fichier abime refuse sans rien changer");
        // Un état de la version 0.1, sans effets ni départs, se recharge avec les valeurs neutres.
        auto old = p.state.copyState(); for (int i = old.getNumChildren(); --i >= 0;) { const auto id = old.getChild (i)["id"].toString(); if (id.startsWith ("x") || id.startsWith ("send_") || id.startsWith ("bus_")) old.removeChild (i, nullptr); } p.state.replaceState (old);
        check (p.kind (0) == Fx::none && std::abs (p.plain (sendParam (0, send::main)) - 1) < 1.0e-4f && p.plain (sendParam (0, send::busA)) < 1.0e-4f, "Un projet de la version 0.1 s'ouvre sans effets, le son au rack principal");
        Library::root.deleteRecursively(); Library::root = juce::File();
    }
    if (argc < 2) return failures != 0;
    View::forced = true; bank.apply (1); p.prepareToPlay (sr, block); std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); auto& editor = dynamic_cast<Editor&> (*e);
    const auto shot = [&] (int page, const char* name)
    {
        editor.show (page); editor.tick(); editor.refreshPreset(); const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
        const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1]) + name + ".png"); file.deleteFile(); juce::FileOutputStream stream (file); juce::PNGImageFormat().writeImageToStream (image, stream);
    };
    for (const auto& [preset, page, name] : { std::tuple { 7, 0, "-osc" }, { 7, 1, "-mix" }, { 7, 2, "-fx" }, { 7, 3, "-matrix" }, { 1, 4, "-global" }, { 5, 0, "-growl" } })
    { bank.apply (preset); p.prepareToPlay (sr, block); play ({ 48, 55, 64 }, 5, 0, nullptr); juce::AudioBuffer<float> io (2, block); juce::MidiBuffer m; p.processBlock (io, m); shot (page, name); p.reset(); p.keyboard.reset(); }
    bank.apply (5); p.setUnit (8, Fx::convolver); p.setUnit (9, Fx::eq); p.setUnit (12, Fx::splitThree); p.setUnit (13, Fx::phaser); p.setUnit (14, Fx::widener); editor.show (2); editor.showBuses (true); shot (2, "-bus");
    {
        // Les gestes de l'interface, appelés comme le ferait JUCE au bout d'un clic ou d'un dépôt. Le trajet réel de la souris n'est pas couvert ici.
        std::vector<FxCard*> cards; std::vector<Control*> controls; juce::Component* panel = nullptr;
        const std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* f = dynamic_cast<FxCard*> (k)) cards.push_back (f); if (auto* q = dynamic_cast<Control*> (k)) controls.push_back (q); if (dynamic_cast<SavePanel*> (k) != nullptr) panel = k; walk (*k); } };
        const auto box = [] (juce::Component& in, const char* title) -> juce::ComboBox* { for (auto* k : in.getChildren()) if (auto* b = dynamic_cast<juce::ComboBox*> (k); b != nullptr && b->getTitle() == title) return b; return nullptr; };
        bank.apply (0); editor.show (2); editor.showBuses (false); walk (editor); check (cards.size() == (size_t) fxCount && panel != nullptr, "Seize places d'effet dans la fenetre");
        box (*cards[0], "Effect")->setSelectedId ((int) Fx::delay + 1, juce::sendNotificationSync); box (*cards[1], "Effect")->setSelectedId ((int) Fx::reverb + 1, juce::sendNotificationSync); editor.tick();
        box (*cards[1], "Mode")->setSelectedId (3, juce::sendNotificationSync); check (p.kind (0) == Fx::delay && p.kind (1) == Fx::reverb && p.plain (fxParam (1, fx::mode)) == 2.0f, "Menus Effet et Mode : le choix arrive au moteur");
        const juce::DragAndDropTarget::SourceDetails lifted (juce::var ("unit 0"), cards[0], {}); const auto takes = cards[1]->isInterestedInDragSource (lifted); cards[1]->itemDropped (lifted); editor.tick();
        check (takes && p.kind (0) == Fx::reverb && p.kind (1) == Fx::delay && box (*cards[0], "Effect")->getSelectedId() == (int) Fx::reverb + 1, "Depot d'un effet sur un autre : l'ordre change, les menus suivent");
        controls.clear(); walk (*cards[1]); auto* knob = controls.empty() ? nullptr : controls[0]; const juce::DragAndDropTarget::SourceDetails chip (juce::var (source::lfo1), cards[0], {});
        check (knob != nullptr && knob->isInterestedInDragSource (chip) && ! knob->isInterestedInDragSource (lifted) && ! cards[1]->isInterestedInDragSource (chip), "Un bouton accepte une modulation, une place accepte un effet, jamais l'inverse");
        if (knob != nullptr) { knob->itemDropped (chip); auto found = false; for (int s = 0; s < slotCount; ++s) found |= (int) p.plain (slotParam (s, slot::source)) == source::lfo1 && paramAt ((int) p.plain (slotParam (s, slot::target))) == fxParam (1, fx::knob); check (found, "Depot du LFO 1 sur un bouton d'effet : liaison creee"); }
        Library::root = juce::File::createTempFile ("limaille-panel"); editor.openSave(); Library made; juce::TextEditor* name = nullptr; juce::TextButton* save = nullptr;
        for (auto* k : panel->getChildren()) { if (auto* t = dynamic_cast<juce::TextEditor*> (k)) name = t; if (auto* b = dynamic_cast<juce::TextButton*> (k); b != nullptr && b->getButtonText() == "Save") save = b; }
        name->setText ("From panel", juce::sendNotificationSync); save->onClick(); made.scan(); check (made.items.size() == 1 && made.items[0].name == "From panel" && ! panel->isVisible(), "Panneau Save : le fichier est ecrit et le panneau se ferme");
        Library::root.deleteRecursively(); Library::root = juce::File();
    }
    {
        // Un moteur différent par oscillateur, deux états par moteur.
        bank.apply (0); for (int o = 0; o < oscCount; ++o) p.change (oscParam (o, osc::on), 1); const auto run = [&] (const char* name) { p.prepareToPlay (sr, block); p.adopt(); p.prepareToPlay (sr, block); editor.show (0); editor.tick(); play ({ 60, 64 }, 0.7, 0, nullptr); juce::AudioBuffer<float> io (2, block); juce::MidiBuffer m; p.processBlock (io, m); shot (0, name); p.reset(); p.keyboard.reset(); };
        p.setEngine (0, Kind::sample); p.setEngine (1, Kind::granular); p.setEngine (2, Kind::spectral); p.setSound (0, "factory:Glass Choir"); run ("-engines");
        p.setSound (0, "factory:Yard Kit"); p.setEngine (1, Kind::multisample); p.setSieve (2, Shape::parse ("0,1,0;0.4,1,0;0.5,0.15,0;0.7,0.8,0.3;1,0,0")); p.change (srcParam (2, src::sieve), 1); p.change (srcParam (0, src::slices), 5);
        const std::function<void (juce::Component&)> press = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* b = dynamic_cast<juce::TextButton*> (k); b != nullptr && b->getButtonText() == "Sieve" && b->isVisible()) { b->setToggleState (true, juce::dontSendNotification); b->onClick(); } press (*k); } }; editor.show (0); editor.tick(); press (editor); run ("-engines2");
        p.setSound (1, "~/nowhere/Lost Piano.sfz"); p.setSound (0, ""); run ("-missing");
    }
    bank.apply (5); editor.show (0); editor.openSave(); shot (0, "-save");
    return failures != 0;
}
