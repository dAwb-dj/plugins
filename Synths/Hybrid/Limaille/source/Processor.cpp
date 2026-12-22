#include "Processor.h"
#include "Editor.h"

namespace limaille
{
Processor::Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, JucePlugin_Name, createLayout())
{
    for (const auto& s : specs()) { parameters.push_back (state.getParameter (s.id)); raw.push_back (state.getRawParameterValue (s.id)); }
    state.state.addListener (this);
    bakeAll();
    startTimerHz (20);
}

Processor::~Processor() { state.state.removeListener (this); }

static juce::String describe (const Spec& s, float v)
{
    using juce::String;
    if (s.unit == "%") return String (juce::roundToInt (v * 100)) + " %";
    if (s.unit == "pan") { const auto p = juce::roundToInt (v * 100); return p == 0 ? String ("C") : p < 0 ? "L " + String (-p) : "R " + String (p); }
    if (s.unit == "Hz") return v >= 1000 ? String (v / 1000, 2) + " kHz" : v >= 100 ? String (juce::roundToInt (v)) + " Hz" : String (v, v >= 10 ? 1 : 2) + " Hz";
    if (s.unit == "s") return v < 0.01f ? String (v * 1000, 1) + " ms" : v < 1 ? String (juce::roundToInt (v * 1000)) + " ms" : String (v, 2) + " s";
    if (s.unit == "dB") return String (v, 1) + " dB";
    if (s.unit == "ct") return String (v, 1) + " ct";
    if (s.unit == "st") return String (v, 1) + " st";
    return String (juce::roundToInt (v));
}
static float understand (const Spec& s, const juce::String& t)
{
    const auto v = t.getFloatValue(); const auto low = t.toLowerCase();
    if (s.unit == "%") return v / 100;
    if (s.unit == "pan") return low.contains ("l") ? -std::abs (low.retainCharacters ("0123456789.").getFloatValue()) / 100 : low.retainCharacters ("0123456789.-").getFloatValue() / 100;
    if (s.unit == "Hz") return low.contains ("k") ? v * 1000 : v;
    if (s.unit == "s") return low.contains ("m") ? v / 1000 : v;
    return v;
}

juce::AudioProcessorValueTreeState::ParameterLayout Processor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < paramCount; ++i)
    {
        const auto& s = specs()[(size_t) i];
        const ParameterID id { s.id, 1 };
        // Le câblage de la matrice est sauvegardé mais ne s'automatise pas ; ses quantités, si.
        const auto automatable = i < slotAt || (i - slotAt) % slot::count == slot::amount;
        if (s.law == Spec::Law::toggle) layout.add (std::make_unique<AudioParameterBool> (id, s.name, s.def > 0.5f, AudioParameterBoolAttributes().withAutomatable (automatable)));
        else if (s.law == Spec::Law::choice)
        {
            StringArray names; for (const auto& c : s.choices) names.add (c);
            layout.add (std::make_unique<AudioParameterChoice> (id, s.name, names, (int) s.def, AudioParameterChoiceAttributes().withAutomatable (automatable)));
        }
        else
        {
            const auto* spec = &s;
            NormalisableRange<float> range (s.lo, s.hi, [spec] (float, float, float n) { return spec->toPlain (n); }, [spec] (float, float, float v) { return spec->toNorm (v); },
                                            [spec] (float lo, float hi, float v) { return jlimit (lo, hi, spec->step > 0 ? std::round (v / spec->step) * spec->step : v); });
            range.interval = s.step;
            layout.add (std::make_unique<AudioParameterFloat> (id, s.name, range, s.def, AudioParameterFloatAttributes().withAutomatable (automatable)
                            .withStringFromValueFunction ([spec] (float v, int) { return describe (*spec, v); })
                            .withValueFromStringFunction ([spec] (const String& t) { return understand (*spec, t); })));
        }
    }
    return layout;
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{ const auto out = l.getMainOutputChannelSet(); return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo(); }

void Processor::change (int index, float value)
{
    auto& p = parameter (index); const auto n = p.convertTo0to1 (value);
    if (juce::approximatelyEqual (p.getValue(), n)) return;
    p.beginChangeGesture(); p.setValueNotifyingHost (n); p.endChangeGesture();
}

int Processor::connect (int source, int target, float amount)
{
    for (int s = 0; s < slotCount; ++s)
        if (plain (slotParam (s, slot::source)) < 0.5f && paramAt ((int) plain (slotParam (s, slot::target))) < 0)
        {
            disconnect (s);
            change (slotParam (s, slot::target), (float) target); change (slotParam (s, slot::amount), amount);
            change (slotParam (s, slot::source), (float) source);
            return s;
        }
    return -1;
}

void Processor::disconnect (int s) { for (int k = 0; k < slot::count; ++k) change (slotParam (s, k), specs()[(size_t) slotParam (s, k)].def); }

//==============================================================================
void Processor::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& name)
{
    if (tree != state.state) return;
    for (int l = 0; l < lfoCount; ++l) if (name == key ("lfo", l) || name == key ("path", l)) bake (l);
    ++drawings;
}

void Processor::bake (int l)
{
    LfoTables t; shape (l).bake (t.drawn); path (l).bake (t.pathX, t.pathY);
    { const juce::SpinLock::ScopedLockType lock (drawingLock); pending[(size_t) l] = t; }
    redrawn[(size_t) l] = true; ++drawings;
}

void Processor::loadTables()
{
    auto& store = TableStore::get();
    store.loadSub();
    for (int o = 0; o < oscCount; ++o)
        if (const auto t = (int) plain (oscParam (o, osc::table)); plain (oscParam (o, osc::on)) > 0.5f && store.ready (t) == nullptr) store.load (t);
}

void Processor::prepareToPlay (double rate, int block)
{
    loadTables();
    engine.prepare (rate);
    spare.assign ((size_t) juce::jmax (block, 1), 0.0f);
}

void Processor::handle (const juce::MidiMessage& m)
{
    if (m.isNoteOn()) engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff()) engine.noteOff (m.getNoteNumber());
    else if (m.isPitchWheel()) engine.setBend (juce::jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8191.0f));
    else if (m.isChannelPressure()) engine.setPressure ((float) m.getChannelPressureValue() / 127.0f);
    else if (m.isAftertouch()) engine.setPressure ((float) m.getAfterTouchValue() / 127.0f);
    else if (m.isAllNotesOff()) engine.releaseAll();
    else if (m.isAllSoundOff()) engine.killAll();
    else if (m.isController())
    {
        if (m.getControllerNumber() == 1) engine.setWheel ((float) m.getControllerValue() / 127.0f);
        if (m.getControllerNumber() == 64) engine.setPedal (m.getControllerValue() >= 64);
    }
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto total = buffer.getNumSamples(), channels = juce::jmin (buffer.getNumChannels(), getMainBusNumOutputChannels());
    if (channels == 0 || spare.empty()) return;
    keyboard.processNextMidiBuffer (midi, 0, total, true);

    for (size_t i = 0; i < raw.size(); ++i) values[i] = raw[i]->load (std::memory_order_relaxed);
    if (isNonRealtime()) loadTables(); // à l'export, le son attend ses tables
    for (int l = 0; l < lfoCount; ++l)
        if (redrawn[(size_t) l].load())
        {
            const juce::SpinLock::ScopedTryLockType lock (drawingLock);
            if (lock.isLocked()) { redrawn[(size_t) l] = false; engine.setLfo (l, pending[(size_t) l]); }
        }
    auto& store = TableStore::get();
    for (int o = 0; o < oscCount; ++o) engine.setTable (o, store.ready ((int) values[(size_t) oscParam (o, osc::table)]));
    engine.setSubTable (store.subTable());
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition()) engine.setTransport (position->getBpm().orFallback (120.0), position->getPpqPosition().orFallback (0.0), position->getIsPlaying());
    engine.setParameters (values.data());

    // Le son avance d'un événement MIDI au suivant : chaque note tombe à l'échantillon près.
    auto at = 0;
    const auto advance = [&] (int until)
    {
        while (at < until)
        {
            const auto n = channels > 1 ? until - at : juce::jmin (until - at, (int) spare.size());
            auto* left = buffer.getWritePointer (0, at); auto* right = channels > 1 ? buffer.getWritePointer (1, at) : spare.data();
            engine.render (left, right, n);
            if (channels == 1) for (int s = 0; s < n; ++s) left[s] = 0.5f * (left[s] + right[s]);
            at += n;
        }
    };
    for (const auto item : midi) { advance (juce::jlimit (0, total, item.samplePosition)); handle (item.getMessage()); }
    advance (total);
    for (int c = channels; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, total);
    peakLeft.push (buffer.getMagnitude (0, 0, total)); peakRight.push (buffer.getMagnitude (channels > 1 ? 1 : 0, 0, total));
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }

void Processor::getStateInformation (juce::MemoryBlock& data)
{ if (const auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, data); }

void Processor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return;
    state.replaceState (juce::ValueTree::fromXml (*xml));
    bakeAll();
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new limaille::Processor(); }
