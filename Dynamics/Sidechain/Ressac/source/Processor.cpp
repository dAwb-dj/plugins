#include "Processor.h"
#include "Editor.h"

namespace ressac
{
// Durées en noires, dans l'ordre du menu « Cycle ».
static constexpr std::array<double, 11> rateBeats { 4.0, 2.0, 4.0 / 3.0, 1.5, 1.0, 2.0 / 3.0, 0.75, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0 };
static const juce::StringArray rateNames { "1/1", "1/2", "1/2 T", "1/4 .", "1/4", "1/4 T", "1/8 .", "1/8", "1/8 T", "1/16", "1/16 T" };

juce::AudioProcessor::BusesProperties Processor::buses()
{
    auto b = BusesProperties()
                 .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                 .withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    return isMidiVariant ? b : b.withInput ("Sidechain", juce::AudioChannelSet::stereo(), true);
}

Processor::Processor() : AudioProcessor (buses()), state (*this, nullptr, "Ressac", createLayout()) {}

juce::AudioProcessorValueTreeState::ParameterLayout Processor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const auto fr = [] (const char* s) { return String::fromUTF8 (s); };
    const auto percent = AudioParameterFloatAttributes()
                             .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })
                             .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue() / 100.0f; });
    const auto add = [&] (const char* pid, const String& name, NormalisableRange<float> range, float def, AudioParameterFloatAttributes a)
    { layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid, 1 }, name, range, def, a)); };

    StringArray curveNames;
    for (auto& c : curves) curveNames.add (fr (c.name));
    NormalisableRange<float> hz (40.0f, 1000.0f, 1.0f);
    hz.setSkewForCentre (200.0f);

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id::trigger, 1 }, fr ("Déclenchement"),
                                                        StringArray { "Sync", isMidiVariant ? "MIDI" : "Audio" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id::curve, 1 }, "Courbe", curveNames, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id::rate, 1 }, "Cycle", rateNames, 4));
    add (id::length, "Longueur", { 0.1f, 1.0f, 0.001f }, 1.0f, percent);
    add (id::shift, fr ("Décalage"), { -0.5f, 0.5f, 0.001f }, 0.0f, percent);
    add (id::mix, "Mix", { 0.0f, 1.0f, 0.001f }, 1.0f, percent);
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { id::bandOn, 1 }, "Graves seulement", false));
    add (id::bandHz, "Coupure", hz, 150.0f, AudioParameterFloatAttributes().withLabel ("Hz")
             .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " Hz"; }));
    if (! isMidiVariant)
        add (id::threshold, "Seuil", { -48.0f, 0.0f, 0.1f }, -20.0f, AudioParameterFloatAttributes().withLabel ("dB")
                 .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; }));
    add (id::attack, "Attaque", { 2.0f, 30.0f, 0.1f }, 10.0f, AudioParameterFloatAttributes().withLabel ("ms")
             .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " ms"; }));
    return layout;
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto main = l.getMainOutputChannelSet();
    if ((main != mono && main != stereo) || main != l.getMainInputChannelSet()) return false;
    if (l.inputBuses.size() < 2) return true;
    const auto side = l.getChannelSet (true, 1);
    return side.isDisabled() || side == mono || side == stereo;
}

Settings Processor::readSettings() const
{
    Settings s;
    if (value (id::trigger) > 0.5f) s.trigger = isMidiVariant ? Trigger::midi : Trigger::audio;
    s.curve       = (int) value (id::curve);
    s.cycleBeats  = rateBeats[(size_t) value (id::rate)];
    s.length      = value (id::length);
    s.shift       = value (id::shift);
    s.mix         = value (id::mix);
    s.attack      = value (id::attack) / 1000.0;
    s.lowBandOnly = value (id::bandOn) > 0.5f;
    s.bandHz      = value (id::bandHz);
    if (! isMidiVariant) s.threshold = juce::Decibels::decibelsToGain (value (id::threshold));
    return s;
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    Transport transport;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            transport.playing = position->getIsPlaying();
            transport.ppq = position->getPpqPosition().orFallback (0.0);
            if (const auto bpm = position->getBpm(); bpm.hasValue() && *bpm > 0.0) transport.bpm = *bpm;
        }
    engine.beginBlock (readSettings(), transport);

    auto main = getBusBuffer (buffer, true, 0);
    juce::AudioBuffer<float> side;
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled()) side = getBusBuffer (buffer, true, 1);

    const auto channels = juce::jmin (main.getNumChannels(), DuckEngine::maxChannels);
    auto event = midi.cbegin();

    float loudestIn = 0.0f, loudestOut = 0.0f;
    for (int n = 0; n < buffer.getNumSamples(); ++n)
    {
        for (; event != midi.cend() && (*event).samplePosition <= n; ++event)
            if ((*event).getMessage().isNoteOn()) engine.trigger();

        float key = 0.0f;
        for (int c = 0; c < side.getNumChannels(); ++c) key += side.getSample (c, n) / (float) side.getNumChannels();

        float frame[DuckEngine::maxChannels] {};
        float peak = 0.0f;
        for (int c = 0; c < channels; ++c)
        {
            frame[c] = main.getSample (c, n);
            peak = juce::jmax (peak, std::abs (frame[c]));
        }
        engine.processFrame (frame, channels, key);
        for (int c = 0; c < channels; ++c) 
        {
            main.setSample (c, n, frame[c]);
            loudestOut = juce::jmax (loudestOut, std::abs (frame[c]));
        }
        loudestIn = juce::jmax (loudestIn, peak);

        pushScope (peak, engine.getPhase());
    }
    inputPeak.push (loudestIn);
    outputPeak.push (loudestOut);
    playhead.store (engine.getPhase(), std::memory_order_relaxed);
}

void Processor::pushScope (float peak, float phase)
{
    if (phase < 0.0f) { lastBin = -1; return; }
    const auto bin = juce::jlimit (0, scopeSize - 1, (int) (phase * scopeSize));
    auto& slot = scope[(size_t) bin];
    slot.store (bin == lastBin ? juce::jmax (slot.load (std::memory_order_relaxed), peak) : peak, std::memory_order_relaxed);
    lastBin = bin;
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }

void Processor::getStateInformation (juce::MemoryBlock& data)
{
    if (const auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, data);
}

void Processor::setStateInformation (const void* data, int size)
{
    if (const auto xml = getXmlFromBinary (data, size); xml != nullptr && xml->hasTagName (state.state.getType()))
        state.replaceState (juce::ValueTree::fromXml (*xml));
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ressac::Processor(); }
