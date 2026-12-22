#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <ui/Style.h>
#include "Engine.h"

namespace limaille
{
class Processor final : public juce::AudioProcessor, private juce::Timer, private juce::ValueTree::Listener
{
public:
    Processor();
    ~Processor() override;

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using AudioProcessor::processBlock;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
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

    void loadTables();
    const Engine::Display& display() const { return engine.display; }

    juce::AudioProcessorValueTreeState state;
    juce::MidiKeyboardState keyboard;
    shared::style::Peak peakLeft, peakRight;
    std::atomic<int> drawings { 0 }; // augmente à chaque dessin ou nom changé

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void setAll (int unit, const std::array<float, fx::count>&); std::array<float, fx::count> unitValues (int unit) const;
    void timerCallback() override { loadTables(); }
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeRedirected (juce::ValueTree&) override { bakeAll(); }
    void bake (int lfo);
    void bakeAll() { for (int l = 0; l < lfoCount; ++l) bake (l); }
    void handle (const juce::MidiMessage&);

    Engine engine;
    std::vector<juce::RangedAudioParameter*> parameters;
    std::vector<std::atomic<float>*> raw;
    std::array<float, paramCount> values {};
    std::vector<float> spare; // second canal quand la sortie est mono

    juce::SpinLock drawingLock;
    std::array<LfoTables, lfoCount> pending;
    std::array<std::atomic<bool>, lfoCount> redrawn {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
}
