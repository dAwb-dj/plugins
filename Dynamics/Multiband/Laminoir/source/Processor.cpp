#include "Processor.h"
#include "Editor.h"

namespace laminoir
{
Processor::Processor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "Laminoir", createLayout())
{
    const auto raw = [this] (const juce::String& name) { return state.getRawParameterValue (name); };
    depth = raw (id::depth);
    time = raw (id::time);
    input = raw (id::input);
    output = raw (id::output);
    lowHz = raw (id::lowHz);
    highHz = raw (id::highHz);
    drive = raw (id::drive);
    for (int b = 0; b < numBands; ++b)
        bandValues[(size_t) b] = { raw (id::of (b, id::up)), raw (id::of (b, id::down)), raw (id::of (b, id::gain)),
                                   raw (id::of (b, id::floor)), raw (id::of (b, id::ceiling)) };
}

juce::AudioProcessorValueTreeState::ParameterLayout Processor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const auto add = [&] (const String& pid, const String& name, NormalisableRange<float> range, float def, const AudioParameterFloatAttributes& a)
    { layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid, 1 }, name, range, def, a)); };

    const auto percent = AudioParameterFloatAttributes()
                             .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })
                             .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue() / 100.0f; });
    const auto decibels = AudioParameterFloatAttributes().withLabel ("dB")
                              .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; });
    const auto hertz = AudioParameterFloatAttributes().withLabel ("Hz")
                           .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " Hz"; });
    const auto skewed = [] (float low, float high, float step, float centre)
    { NormalisableRange<float> r (low, high, step); r.setSkewForCentre (centre); return r; };

    const Settings def;
    add (id::depth, "Depth", { 0.0f, 1.0f, 0.001f }, def.depth, percent);
    add (id::time, "Time", skewed (0.1f, 10.0f, 0.001f, 1.0f), def.time, percent);
    add (id::input, "Input", { -24.0f, 24.0f, 0.1f }, def.inputDb, decibels);
    add (id::output, "Output", { -24.0f, 24.0f, 0.1f }, def.outputDb, decibels);
    add (id::drive, "Drive", { 0.0f, 1.0f, 0.001f }, 0.0f, percent);
    add (id::lowHz, "Low/mid crossover", skewed (40.0f, 600.0f, 1.0f, 150.0f), def.lowHz, hertz);
    add (id::highHz, "Mid/high crossover", skewed (1000.0f, 12000.0f, 1.0f, 3000.0f), def.highHz, hertz);

    const std::array<String, numBands> names { "Low", "Mid", "High" };
    for (int b = 0; b < numBands; ++b)
    {
        const auto& d = def.bands[(size_t) b];
        const auto& name = names[(size_t) b];
        add (id::of (b, id::up), name + " upward", { 0.0f, 1.0f, 0.001f }, d.up, percent);
        add (id::of (b, id::down), name + " downward", { 0.0f, 1.0f, 0.001f }, d.down, percent);
        add (id::of (b, id::gain), name + " gain", { -24.0f, 24.0f, 0.1f }, d.gainDb, decibels);
        add (id::of (b, id::floor), name + " floor", { -80.0f, 0.0f, 0.1f }, d.floorDb, decibels);
        add (id::of (b, id::ceiling), name + " ceiling", { -80.0f, 0.0f, 0.1f }, d.ceilingDb, decibels);
    }
    return layout;
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto main = l.getMainOutputChannelSet();
    return (main == juce::AudioChannelSet::mono() || main == juce::AudioChannelSet::stereo()) && main == l.getMainInputChannelSet();
}

Settings Processor::readSettings() const
{
    Settings s;
    s.depth = depth->load();
    s.time = time->load();
    s.inputDb = input->load();
    s.outputDb = output->load();
    s.lowHz = lowHz->load();
    s.highHz = highHz->load();
    for (size_t b = 0; b < numBands; ++b)
    {
        const auto& v = bandValues[b];
        s.bands[b] = { v.up->load(), v.down->load(), v.gain->load(), v.floor->load(), v.ceiling->load() };
        s.solo[b] = solo[b].load (std::memory_order_relaxed);
    }
    return s;
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    engine.beginBlock (readSettings());
    saturation.set (drive->load(), fresh); fresh = false;

    const auto channels = juce::jmin (buffer.getNumChannels(), maxChannels);
    const auto hold = [&] (std::atomic<float>& peak)
    { peak.store (juce::jmax (peak.load (std::memory_order_relaxed), buffer.getMagnitude (0, buffer.getNumSamples())), std::memory_order_relaxed); };
    hold (inputPeak);
    for (int n = 0; n < buffer.getNumSamples(); ++n)
    {
        float frame[maxChannels] {};
        for (int c = 0; c < channels; ++c) frame[c] = buffer.getSample (c, n);
        const auto mono = [&] { return channels == 2 ? 0.5f * (frame[0] + frame[1]) : frame[0]; };
        inputTrail.push (mono());
        engine.processFrame (frame, channels);
        saturation.process (frame, channels);
        outputTrail.push (mono());
        for (int c = 0; c < channels; ++c) buffer.setSample (c, n, frame[c]);
    }

    hold (outputPeak);

    for (int b = 0; b < numBands; ++b)
    {
        const auto m = engine.getMeter (b);
        meters[(size_t) b].levelDb.store (m.levelDb, std::memory_order_relaxed);
        meters[(size_t) b].gainDb.store (m.gainDb, std::memory_order_relaxed);
    }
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

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new laminoir::Processor(); }
