#include "Processor.h"
#include "Editor.h"

namespace luette
{
static const juce::Identifier noiseKey { "noise" };

Processor::Processor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "Luette", createLayout())
{
    const auto raw = [this] (const char* name) { return state.getRawParameterValue (name); };
    input = raw (id::input);
    cleanOn = raw (id::cleanOn); cut = raw (id::cut); gate = raw (id::gate); depth = raw (id::depth); denoise = raw (id::denoise);
    sib = raw (id::sib); sibHz = raw (id::sibHz);
    compOn = raw (id::compOn); comp = raw (id::comp); attack = raw (id::attack); compStyle = raw (id::compStyle);
    toneOn = raw (id::toneOn); warm = raw (id::warm); warmType = raw (id::warmType);
    for (size_t b = 0; b < 4; ++b) { eqHz[b] = raw (id::eqHz[b]); eqDb[b] = raw (id::eqDb[b]); }
    shineOn = raw (id::shineOn); impact = raw (id::impact); bright = raw (id::bright); air = raw (id::air); twin = raw (id::twin);
    output = raw (id::output);
    gateLook = raw (id::gateLook); gateAttack = raw (id::gateAttack); gateHold = raw (id::gateHold); gateRelease = raw (id::gateRelease); gateHyst = raw (id::gateHyst);
    peakRelease = raw (id::peakRelease); parallel = raw (id::parallel); ceiling = raw (id::ceiling);
    assistant.onNoise = [this] (const NoiseProfile& p) { learn (p); };
    startTimerHz (5);
}

juce::AudioProcessorValueTreeState::ParameterLayout Processor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const auto fr = [] (const char* s) { return String::fromUTF8 (s); };
    const auto add = [&] (const char* pid, const char* name, NormalisableRange<float> range, float def, const AudioParameterFloatAttributes& a)
    { layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid, 1 }, fr (name), range, def, a)); };
    const auto toggle = [&] (const char* pid, const char* name)
    { layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid, 1 }, fr (name), true)); };
    const auto show = [] (const char* label, auto f) { return AudioParameterFloatAttributes().withLabel (label).withStringFromValueFunction ([f] (float v, int) { return f (v); }); };
    const auto skewed = [] (float low, float high, float step, float centre)
    { NormalisableRange<float> r (low, high, step); r.setSkewForCentre (centre); return r; };

    const auto percent = AudioParameterFloatAttributes()
                             .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; })
                             .withValueFromStringFunction ([] (const String& s) { return s.getFloatValue() / 100.0f; });
    const auto decibels = show ("dB", [] (float v) { return String (v, 1) + " dB"; });
    const auto hertz = show ("Hz", [] (float v) { return String (roundToInt (v)) + " Hz"; });
    const auto millis = show ("ms", [] (float v) { return String (v, v < 10 ? 1 : 0) + " ms"; });

    const Settings d;
    add (id::input, "Input", { -24, 36, 0.1f }, d.inputDb, decibels);

    toggle (id::cleanOn, "Cleanup on");
    add (id::cut, "Low cut", skewed (40, 300, 1, 100), d.cutHz, hertz);
    add (id::gate, "Gate threshold", { Gate::off, -20, 0.5f }, d.gateDb, show ("dB", [] (float v) { return v < Gate::off + 0.6f ? String ("Off") : String (v, 1) + " dB"; }));
    add (id::depth, "Gate range", { 0, 60, 1 }, d.gateDepth, show ("dB", [] (float v) { return (v > 0.5f ? "-" : "") + String (roundToInt (v)) + " dB"; })
                                                                     .withValueFromStringFunction ([] (const String& t) { return std::abs (t.getFloatValue()); }));
    add (id::denoise, "Denoise", { 0, 1, 0.01f }, d.denoise, percent);

    add (id::sib, "De-ess", { 0, 1, 0.01f }, d.sib, percent);
    add (id::sibHz, "De-ess frequency", skewed (3000, 11000, 10, 6500), d.sibHz, hertz);

    toggle (id::compOn, "Compression on");
    add (id::comp, "Compression", { 0, 1, 0.01f }, d.comp, percent);
    add (id::attack, "Attack", skewed (0.5f, 30, 0.1f, 5), d.attackMs, millis);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id::compStyle, 1 }, "Compression style", StringArray { "Clean", "Vintage" }, d.compStyle));

    toggle (id::toneOn, "Tone on");
    const char* names[][2] { { "Body frequency", "Body" }, { "Mud frequency", "Mud" }, { "Presence frequency", "Presence" }, { "Highs frequency", "Highs" } };
    const NormalisableRange<float> ranges[] { skewed (80, 500, 1, 180), skewed (150, 1200, 1, 400), skewed (1000, 8000, 1, 3000), skewed (5000, 18000, 1, 11000) };
    for (size_t b = 0; b < 4; ++b)
    {
        add (id::eqHz[b], names[b][0], ranges[b], d.eqHz[b], hertz);
        add (id::eqDb[b], names[b][1], { -12, 12, 0.1f }, d.eqDb[b], decibels);
    }
    add (id::warm, "Warmth", { 0, 1, 0.01f }, d.warm, percent);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id::warmType, 1 }, "Warmth type", StringArray { "Tube", "Tape", "Console" }, d.warmType));

    toggle (id::shineOn, "Color on");
    add (id::impact, "Impact", { 0, 1, 0.01f }, d.impact, percent);
    add (id::bright, "Brightness", { 0, 1, 0.01f }, d.bright, percent);
    add (id::air, "Air", { 0, 1, 0.01f }, d.air, percent);
    add (id::twin, "Double", { 0, 1, 0.01f }, d.twin, percent);

    add (id::output, "Output", { -24, 12, 0.1f }, d.outputDb, decibels);

    // Réglages avancés
    add (id::gateLook, "Gate lookahead", { 0, Gate::maxLookMs, 0.1f }, d.gate.lookMs, millis);
    add (id::gateAttack, "Gate attack", skewed (0.1f, 20, 0.1f, 2), d.gate.attackMs, millis);
    add (id::gateHold, "Gate hold", skewed (0, 500, 1, 120), d.gate.holdMs, millis);
    add (id::gateRelease, "Gate release", skewed (20, 1000, 1, 250), d.gate.releaseMs, millis);
    add (id::gateHyst, "Gate hysteresis", { 0, 12, 0.5f }, d.gate.hysteresis, decibels);
    add (id::peakRelease, "Peak release", skewed (20, 500, 1, 100), d.peakReleaseMs, millis);
    add (id::parallel, "Vintage parallel mix", { 0, 1, 0.01f }, d.parallel, percent);
    add (id::ceiling, "Output ceiling", { -6, 0, 0.1f }, d.ceilingDb, decibels);
    return layout;
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    // Mono vers stéréo compris : une piste de voix mono gagne la largeur du doublage.
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    return (in == mono && (out == mono || out == stereo)) || (in == stereo && out == stereo);
}

Settings Processor::readSettings() const
{
    Settings s;
    const auto on = [] (Value v) { return v->load() > 0.5f; };
    s.inputDb = input->load();
    s.cleanOn = on (cleanOn); s.cutHz = cut->load(); s.gateDb = gate->load(); s.gateDepth = depth->load(); s.denoise = denoise->load();
    s.sib = sib->load(); s.sibHz = sibHz->load();
    s.compOn = on (compOn); s.comp = comp->load(); s.attackMs = attack->load(); s.compStyle = juce::roundToInt (compStyle->load());
    s.toneOn = on (toneOn); s.warm = warm->load(); s.warmType = juce::roundToInt (warmType->load());
    for (size_t b = 0; b < 4; ++b) { s.eqHz[b] = eqHz[b]->load(); s.eqDb[b] = eqDb[b]->load(); }
    s.shineOn = on (shineOn); s.impact = impact->load(); s.bright = bright->load(); s.air = air->load(); s.twin = twin->load();
    s.outputDb = output->load();
    s.gate = { gateAttack->load(), gateHold->load(), gateRelease->load(), gateHyst->load(), gateLook->load() };
    s.peakReleaseMs = peakRelease->load(); s.parallel = parallel->load(); s.ceilingDb = ceiling->load();
    s.listenSib = listenSib && ! isNonRealtime(); s.listenNoise = listenNoise && ! isNonRealtime();
    return s;
}

void Processor::prepareToPlay (double rate, int)
{
    engine.prepare (rate);
    before.prepare (rate); after.prepare (rate); assistant.prepare (rate);
    dry.assign ((size_t) engine.longestLatency() + 1, {}); dryAt = 0;
    profileChanged = true;
    originalMix.prepare (rate, 0.010); originalMix.target = original ? 1.0f : 0.0f; originalMix.snap();
    originalGain.prepare (rate, 0.050); originalGain.target = 1; originalGain.snap();
    wasPlaying = false;
    syncLatency();
}

void Processor::syncLatency()
{
    const auto rate = getSampleRate();
    if (rate <= 0) return;
    const auto wanted = VoiceEngine::latencyFor (readSettings(), rate);
    if (wanted != getLatencySamples()) setLatencySamples (wanted);
}

void Processor::learn (const NoiseProfile& p)
{
    { const juce::SpinLock::ScopedLockType lock (profileLock); profile = p; }
    profileChanged = true;
    juce::StringArray values;
    if (p.known()) for (const auto v : p.db) values.add (juce::String (v, 1));
    state.state.setProperty (noiseKey, values.joinIntoString (" "), nullptr);
}

float Processor::matchDb() const
{
    const auto in = before.integrated(), out = after.integrated();
    return in > silence && out > silence ? juce::jlimit (-24.0f, 36.0f, out - in) : input->load() + output->load();
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto inputs = juce::jmin (getMainBusNumInputChannels(), buffer.getNumChannels()), outputs = juce::jmin (getMainBusNumOutputChannels(), buffer.getNumChannels(), 2);
    if (inputs == 0 || outputs == 0) return;

    auto playing = false;
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
        {
            playing = position->getIsPlaying();
            if (const auto tempo = position->getBpm(); tempo && *tempo > 1) bpm = (float) *tempo;
            if (const auto signature = position->getTimeSignature(); signature && signature->numerator > 0 && signature->denominator > 0)
            { beatsPerBar = signature->numerator; beatUnit = signature->denominator; }
        }
    if (playing && ! wasPlaying) { before.requestReset(); after.requestReset(); }
    wasPlaying = playing;

    if (profileChanged.load())
    {
        const juce::SpinLock::ScopedTryLockType lock (profileLock);
        if (lock.isLocked()) { profileChanged = false; engine.setProfile (profile); }
    }
    const auto settings = readSettings();
    engine.beginBlock (settings);
    const auto late = (size_t) engine.latency();
    originalMix.target = original && ! isNonRealtime() ? 1.0f : 0.0f;
    if (isNonRealtime()) originalMix.snap();
    originalGain.target = toGain (matchDb());

    VoiceEngine::Meter most;
    auto writeAt = scopeAt.load (std::memory_order_relaxed);
    for (int n = 0; n < buffer.getNumSamples(); ++n)
    {
        const float raw[2] { buffer.getSample (0, n), buffer.getSample (inputs > 1 ? 1 : 0, n) };
        float f[2] { raw[0], raw[1] };
        assistant.process (0.5f * (raw[0] + raw[1]));
        before.process (raw[0], raw[1]);

        const auto m = engine.process (f);
        most.in = juce::jmax (most.in, m.in); most.clean = juce::jmax (most.clean, m.clean); most.sib = juce::jmax (most.sib, m.sib);
        most.peaks = juce::jmax (most.peaks, m.peaks); most.body = juce::jmax (most.body, m.body); most.bands = m.bands;
        if (outputs == 1) f[0] = f[1] = 0.5f * (f[0] + f[1]);
        after.process (f[0], f[1]);

        dry[dryAt] = { raw[0], raw[1] };
        const auto old = dry[(dryAt + dry.size() - late) % dry.size()];
        dryAt = (dryAt + 1) % dry.size();

        const auto mix = originalMix.next(), gain = originalGain.next();
        for (int c = 0; c < 2; ++c)
        {
            f[c] += mix * (gain * old[(size_t) c] - f[c]);
            scope[(size_t) c][(size_t) writeAt].store (f[c], std::memory_order_relaxed);
            if (c < outputs) buffer.setSample (c, n, f[c]);
        }
        writeAt = (writeAt + 1) % scopeSize;
    }
    scopeAt.store (writeAt, std::memory_order_release);

    const auto raise = [] (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); };
    raise (sibDb, most.sib); raise (peaksDb, most.peaks); raise (bodyDb, most.body);
    raise (voicePeak, most.in); raise (cleanPeak, most.clean);
    for (size_t b = 0; b < 5; ++b) bandsDb[b].store (most.bands[b], std::memory_order_relaxed);
}

void Processor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    const auto inputs = juce::jmin (getMainBusNumInputChannels(), buffer.getNumChannels()), outputs = juce::jmin (getMainBusNumOutputChannels(), buffer.getNumChannels(), 2);
    if (inputs == 0 || dry.empty()) return;
    const auto late = (size_t) getLatencySamples();
    for (int n = 0; n < buffer.getNumSamples(); ++n)
    {
        dry[dryAt] = { buffer.getSample (0, n), buffer.getSample (inputs > 1 ? 1 : 0, n) };
        const auto old = dry[(dryAt + dry.size() - juce::jmin (late, dry.size() - 1)) % dry.size()];
        dryAt = (dryAt + 1) % dry.size();
        for (int c = 0; c < outputs; ++c) buffer.setSample (c, n, old[(size_t) c]);
    }
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }

void Processor::getStateInformation (juce::MemoryBlock& data)
{
    if (const auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, data);
}

void Processor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return;
    state.replaceState (juce::ValueTree::fromXml (*xml));
    NoiseProfile p;
    const auto values = juce::StringArray::fromTokens (state.state.getProperty (noiseKey).toString(), " ", {});
    if (values.size() == NoiseProfile::points) for (int i = 0; i < values.size(); ++i) p.db[(size_t) i] = values[i].getFloatValue();
    learn (p);
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new luette::Processor(); }
