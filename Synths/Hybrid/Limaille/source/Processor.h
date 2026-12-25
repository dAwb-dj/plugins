#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <ui/Style.h>
#include "Engine.h"
#include "Handoff.h"
#include "History.h"
#include "Import.h"

namespace limaille
{
class Processor final : public juce::AudioProcessor, private juce::Timer, private juce::ValueTree::Listener
{
public:
    Processor();
    ~Processor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); player.clear(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool supportsMPE() const override { return true; }
    double getTailLengthSeconds() const override { return 10.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // Pour l'interface
    juce::RangedAudioParameter& parameter (int index) const { return *parameters[(size_t) index]; }
    float plain (int index) const { return (size_t) index < raw.size() ? raw[(size_t) index]->load (std::memory_order_relaxed) : specs()[(size_t) index].def; }
    void change (int index, float value);
    /** Relie une source à un réglage dans la première ligne libre de la matrice. Rend la ligne, ou -1 si tout est pris. */
    int connect (int source, int target, float amount);
    void disconnect (int slot);
    /** Effets : une place reçoit un type avec ses réglages d'origine, se déplace (les autres se décalent) ou se copie. Les liaisons suivent. */
    Fx kind (int unit) const { return (Fx) (int) plain (fxParam (unit, fx::type)); }
    void setUnit (int unit, Fx kind);
    /** Pose un effet dans un rack, à la suite des autres ou juste avant la place « at ». Rend sa place, ou -1 si le rack est plein. */
    int addUnit (int rack, Fx f, int at = -1);
    void moveUnit (int from, int to);
    void copyUnit (int unit);
    /** Dernier séparateur allumé avant cette place, dans le même rack : il décide des bandes proposées. */
    Fx splitBefore (int unit) const;
    /** Nom d'un réglage tel qu'on le voit : « Main 2 Delay, Feedback » plutôt que « FX 2 control 4 ». */
    juce::String family (int param) const; juce::String title (int param) const;
    juce::String fxText (int unit, int knob, float norm) const; float fxValue (int unit, int knob, const juce::String&) const;
    Shape shape (int lfo) const { return Shape::parse (state.state.getProperty (key ("lfo", lfo)).toString().toStdString()); }
    Path path (int lfo) const { return Path::parse (state.state.getProperty (key ("path", lfo)).toString().toStdString()); }
    void setShape (int lfo, const Shape& s) { state.state.setProperty (key ("lfo", lfo), juce::String (s.text()), nullptr); }
    void setPath (int lfo, const Path& p) { state.state.setProperty (key ("path", lfo), juce::String (p.text()), nullptr); }
    juce::String macroName (int m) const { const auto s = state.state.getProperty (key ("macroName", m)).toString(); return s.isEmpty() ? "Macro " + juce::String (m + 1) : s; }
    void setMacroName (int m, const juce::String& s) { state.state.setProperty (key ("macroName", m), s, nullptr); }
    static juce::Identifier key (const char* what, int i) { return juce::String (what) + juce::String (i + 1); }

    void loadTables (bool now = false);

    // Sons enregistrés et tables importées
    Kind engineOf (int o) const { return (Kind) (int) plain (srcParam (o, src::kind)); }
    /** Ce que l'oscillateur lit : « factory:Nom », un chemin de fichier, ou rien. */
    juce::String soundOf (int o) const { return state.state.getProperty (key ("sample", o)).toString(); }
    juce::String waveOf (int o) const { return state.state.getProperty (key ("wave", o)).toString(); }
    /** Choix fait à la main : les réglages prennent les points et la note du fichier dès qu'il est lu. */
    void setSound (int o, const juce::String& reference);
    void setWave (int o, const juce::String& reference);
    /** Table dessinée à la main, gardée dans l'état du synthé. */
    void setDrawn (int o, const Sketch&);
    /** Fichier déposé ou choisi : comme table d'ondes, ou pour le moteur en cours (Sample si c'était une table, Multisample pour un SFZ). */
    void openFile (int o, const juce::File&, bool asTable);
    /** Change de moteur, avec un son d'usine s'il n'y en a pas encore. */
    void setEngine (int o, Kind);
    /** Donne aux réglages les points et la note d'un son tout juste chargé, s'il vient d'un choix fait à la main. */
    void adopt();
    juce::String nameOfSound (int o) const;
    static void renew (juce::ValueTree&);
    Shape sieve (int o) const { const auto t = state.state.getProperty (key ("sieve", o)).toString(); return Shape::parse (t.isEmpty() ? "0,1,0;1,1,0" : t.toStdString()); }
    void setSieve (int o, const Shape& s) { state.state.setProperty (key ("sieve", o), juce::String (s.text()), nullptr); }
    // Arpégiateur et clips
    PlayMode playMode() const { return (PlayMode) (int) plain (playAt + play::mode); }
    int slotNow (bool clip) const { return (int) plain (playAt + (clip ? play::clip : play::arp)); }
    std::shared_ptr<const Score> score() const { return scores.hold(); }
    Arp arp (int slot) const { return *score()->arps[(size_t) slot]; }
    /** Un emplacement vide rend un clip vierge. */
    Phrase phrase (int slot) const { const auto c = score()->clips[(size_t) slot]; return c != nullptr ? *c : Phrase(); }
    bool hasPhrase (int slot) const { return score()->clips[(size_t) slot] != nullptr; }
    void setArp (int slot, const Arp& a) { state.state.setProperty (key ("arp", slot), juce::String (a.text()), nullptr); }
    void setPhrase (int slot, const Phrase& c) { state.state.setProperty (key ("clip", slot), juce::String (c.text()), nullptr); }
    void clearPhrase (int slot) { state.state.removeProperty (key ("clip", slot), nullptr); }
    void record (bool);
    /** Range dans le clip les notes enregistrées depuis le dernier passage. */
    void collect();
    Player player;
    Sources sources;
    const Engine::Display& display() const { return engine.display; }

    juce::AudioProcessorValueTreeState state;
    juce::MidiKeyboardState keyboard;
    shared::style::Peak peakLeft, peakRight;
    /** Charge un état entier à la place de l'actuel, sauf les réglages d'appareil (« deviceSettings »). */
    void replace (juce::ValueTree);
    /** Un pas en arrière, ou en avant. */
    void undo (bool forward = false) { record (false); if (forward) history.redo(); else history.undo(); }
    std::atomic<int> drawings { 0 }; // augmente à chaque dessin ou nom changé

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void setAll (int unit, const std::array<float, fx::count>&); std::array<float, fx::count> unitValues (int unit) const;
    void timerCallback() override;
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override { bakeAll(); }
    void readWishes(); void bakeSieve (int osc); void readScore (int only = -1);
    void bake (int lfo);
    void bakeAll() { for (int l = 0; l < lfoCount; ++l) bake (l); for (int o = 0; o < oscCount; ++o) bakeSieve (o); readWishes(); readScore(); }
    void handle (const juce::MidiMessage&);

    /** Canal MPE d'un message, de 0 à 15, ou -1 : MPE éteint, ou canal principal. */
    int fingerOf (const juce::MidiMessage&) const;
    std::array<uint16_t, 128> fingers {}; int mainChannel = -1; // canaux qui tiennent chaque touche ; canal principal, -1 sans MPE

    Engine engine; Handoff<Score> scores; bool pedal = false; std::array<Player::Take, 128> open {}; int recordingSlot = 0; // notes enregistrées encore tenues
    std::vector<juce::RangedAudioParameter*> parameters;
public:
    History history { state, parameters };
private:
    std::vector<std::atomic<float>*> raw;
    std::array<float, paramCount> values {};
    std::vector<float> spare; // second canal quand la sortie est mono

    juce::SpinLock drawingLock;
    std::array<LfoTables, lfoCount> pending;
    std::array<std::atomic<bool>, lfoCount> redrawn {};
    std::array<std::array<float, 257>, oscCount> pendingSieves {}; std::array<std::atomic<bool>, oscCount> sieved {};
    std::mutex wishLock; std::array<Sources::Wish, oscCount> wishes; juce::Array<juce::File> folders; std::array<juce::String, oscCount> adopting; // référence du son choisi à la main, le temps qu'il arrive

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
}
