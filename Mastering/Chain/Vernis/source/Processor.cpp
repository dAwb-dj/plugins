#include "Processor.h"
#include "Editor.h"

namespace vernis
{
static const juce::Identifier referenceKey { "reference" };

Processor::Processor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "Vernis", createLayout())
{
    const auto raw = [this] (const char* name) { return state.getRawParameterValue (name); };
    input = raw (id::input);
    eqOn = raw (id::eqOn); cut = raw (id::cut);
    for (size_t b = 0; b < 4; ++b) { eqHz[b] = raw (id::eqHz[b]); eqDb[b] = raw (id::eqDb[b]); }
    glueOn = raw (id::glueOn); threshold = raw (id::threshold); ratio = raw (id::ratio); attack = raw (id::attack); release = raw (id::release); glueStyle = raw (id::glueStyle);
    imageOn = raw (id::imageOn); mono = raw (id::mono); widthMid = raw (id::widthMid); widthHigh = raw (id::widthHigh); open = raw (id::open);
    tubeOn = raw (id::tubeOn); dose = raw (id::dose); weight = raw (id::weight); weightHz = raw (id::weightHz); dip = raw (id::dip);
    forward = raw (id::forward); forwardHz = raw (id::forwardHz); tubeAir = raw (id::tubeAir); tubeAirHz = raw (id::tubeAirHz); drive = raw (id::drive);
    clip = raw (id::clip); tape = raw (id::tape);
    push = raw (id::push); ceiling = raw (id::ceiling); limitRelease = raw (id::limitRelease); target = raw (id::target);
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
    const auto kilohertz = show ("kHz", [] (float v) { return String (v / 1000, 1) + " kHz"; })
                               .withValueFromStringFunction ([] (const String& s) { const auto v = s.getFloatValue(); return v < 100 ? v * 1000 : v; });
    const auto millis = show ("ms", [] (float v) { return String (v, v < 10 ? 1 : 0) + " ms"; });
    const auto lufs = show ("LUFS", [] (float v) { return String (v, 1) + " LUFS"; });

    const Settings d;
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id::mode, 1 }, "Mode", StringArray (id::modeNames, numModes), 0)); // le nombre compte : sans lui, la liste déborde sur ce qui suit en mémoire
    add (id::input, "Input", { -24, 24, 0.1f }, d.inputDb, decibels);

    toggle (id::eqOn, "EQ on");
    add (id::cut, "Low cut", skewed (cutOff, 80, 1, 35), d.cutHz, show ("Hz", [] (float v) { return v < cutOff + 0.5f ? String ("Off") : String (roundToInt (v)) + " Hz"; }));
    const char* names[][2] { { "Low frequency", "Low" }, { "Mud frequency", "Mud" }, { "Presence frequency", "Presence" }, { "Air frequency", "Air" } };
    const NormalisableRange<float> ranges[] { skewed (40, 250, 1, 100), skewed (150, 1000, 1, 350), skewed (1000, 8000, 1, 3000), skewed (6000, 18000, 1, 11000) };
    for (size_t b = 0; b < 4; ++b)
    {
        add (id::eqHz[b], names[b][0], ranges[b], d.eqHz[b], hertz);
        add (id::eqDb[b], names[b][1], { -9, 9, 0.1f }, d.eqDb[b], decibels);
    }

    toggle (id::glueOn, "Glue on");
    add (id::threshold, "Glue threshold", { -40, 0, 0.1f }, d.threshold, decibels);
    add (id::ratio, "Glue ratio", skewed (1.2f, 6, 0.1f, 2.5f), d.ratio, show (":1", [] (float v) { return String (v, 1) + ":1"; }));
    add (id::attack, "Glue attack", skewed (1, 100, 0.1f, 20), d.attackMs, millis);
    add (id::release, "Glue release", skewed (50, 1000, 1, 250), d.releaseMs, millis);
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id::glueStyle, 1 }, "Glue style", StringArray { "VCA", "Vari-Mu" }, d.glueStyle));

    toggle (id::imageOn, "Stereo on");
    add (id::mono, "Mono bass", skewed (monoOff, 300, 1, 110), d.monoHz, show ("Hz", [] (float v) { return v < monoOff + 0.5f ? String ("Off") : "< " + String (roundToInt (v)) + " Hz"; }));
    add (id::widthMid, "Width mids", { 0, 2, 0.01f }, d.widthMid, percent);
    add (id::widthHigh, "Width highs", { 0, 2, 0.01f }, d.widthHigh, percent);
    add (id::open, "Spread", { 0, 1, 0.01f }, d.open, percent);

    toggle (id::tubeOn, "Tube EQ on");
    add (id::dose, "Tube amount", { 0, 1, 0.01f }, d.tube.amount, percent);
    add (id::weight, "Tube weight", { 0, 10, 0.1f }, d.tube.weight, decibels);
    add (id::weightHz, "Tube weight frequency", skewed (20, 100, 1, 50), d.tube.weightHz, hertz);
    add (id::dip, "Tube dip", { 0, 8, 0.1f }, d.tube.dip, decibels);
    add (id::forward, "Tube forward", { 0, 8, 0.1f }, d.tube.forward, decibels);
    add (id::forwardHz, "Tube forward frequency", skewed (1000, 5000, 10, 2200), d.tube.forwardHz, kilohertz);
    add (id::tubeAir, "Tube air", { 0, 12, 0.1f }, d.tube.air, decibels);
    add (id::tubeAirHz, "Tube air frequency", skewed (5000, 20000, 100, 12000), d.tube.airHz, kilohertz);
    add (id::drive, "Tube drive", { 0, 1, 0.01f }, d.tube.drive, percent);
    add (id::tape, "Tape", { 0, 1, 0.01f }, d.tape, percent);
    add (id::clip, "Clipper", { 0, 1, 0.01f }, d.clip, percent);

    add (id::push, "Push", { -6, 24, 0.1f }, d.pushDb, decibels);
    add (id::ceiling, "Ceiling", { -6, 0, 0.1f }, d.ceilingDb, decibels);
    add (id::limitRelease, "Limiter release", skewed (20, 500, 1, 120), d.limitReleaseMs, millis);
    add (id::target, "Target loudness", { -20, -5, 0.5f }, -8.5f, lufs);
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
    const auto on = [] (Value v) { return v->load() > 0.5f; };
    s.inputDb = input->load();
    s.eqOn = on (eqOn); s.cutHz = cut->load();
    for (size_t b = 0; b < 4; ++b) { s.eqHz[b] = eqHz[b]->load(); s.eqDb[b] = eqDb[b]->load(); }
    s.glueOn = on (glueOn); s.threshold = threshold->load(); s.ratio = ratio->load(); s.attackMs = attack->load(); s.releaseMs = release->load(); s.glueStyle = juce::roundToInt (glueStyle->load());
    s.imageOn = on (imageOn); s.monoHz = mono->load(); s.widthMid = widthMid->load(); s.widthHigh = widthHigh->load(); s.open = open->load();
    s.tube = { on (tubeOn), dose->load(), weight->load(), weightHz->load(), dip->load(), forward->load(), forwardHz->load(), tubeAir->load(), tubeAirHz->load(), drive->load() };
    s.clip = clip->load(); s.tape = tape->load();
    s.pushDb = push->load(); s.ceilingDb = ceiling->load(); s.limitReleaseMs = limitRelease->load();
    return s;
}

void Processor::prepareToPlay (double rate, int blockSize)
{
    engine.prepare (rate);
    before.prepare (rate); after.prepare (rate); assistant.prepare (rate);
    outputPeak.reset(); highestPeak = 0; truePeakDb = silence;
    dry.assign ((size_t) engine.latency(), {}); dryAt = 0;
    referenceBlock.setSize (2, juce::jmax (1, blockSize));
    for (auto& g : listenGains) { g.prepare (rate, 0.010); g.target = 0; g.snap(); }
    listenGains[(size_t) listen.load()].value = 1;
    averageCoef = coefficient (1.5, rate); averageLimit = 0;
    wasPlaying = false;
    autopilot.rateChanged();
    reference.setRate (rate);
    setLatencySamples (engine.latency());
}

void Processor::startAuto()
{
    assistant.cancel();
    assistant.dismiss();
    setListen (Listen::master);
    equalLoudness = false;
    autopilot.start (getSampleRate(), [this] { return readSettings(); }, [this] { return reference.info().portrait; }, [this] { resetMeasures(); });
}

float Processor::matchDb (Listen l) const
{
    const float levels[] { after.integrated(), before.integrated(), reference.lufs() };
    auto quietest = 100.0f;
    for (const auto v : levels) if (v > silence) quietest = juce::jmin (quietest, v);
    const auto own = levels[(int) l];
    return own > silence ? quietest - own : 0.0f;
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const auto channels = juce::jmin (buffer.getNumChannels(), 2);
    if (channels == 0) return;

    // Chaque lecture repart d'une mesure vierge : après un bounce, l'affichage vaut pour le morceau exporté.
    auto playing = false;
    if (auto* head = getPlayHead()) if (const auto position = head->getPosition()) playing = position->getIsPlaying();
    if (playing && ! wasPlaying) resetMeasures();
    wasPlaying = playing;
    autopilot.process (buffer.getReadPointer (0), buffer.getReadPointer (channels - 1), buffer.getNumSamples(), playing);

    auto settings = readSettings();
    if (channels == 1) settings.imageOn = false;
    engine.beginBlock (settings);

    const auto choice = isNonRealtime() ? Listen::master : getListen();
    const auto equal = equalLoudness.load() && ! isNonRealtime();
    for (int i = 0; i < 3; ++i) listenGains[(size_t) i].target = i == (int) choice ? (equal ? toGain (matchDb ((Listen) i)) : 1.0f) : 0.0f;
    if (isNonRealtime()) for (auto& g : listenGains) g.snap();
    auto& referenceGain = listenGains[(size_t) Listen::reference];

    if (peakReset.exchange (false)) highestPeak = 0;
    float glue = 0, clipped = 0, limited = 0;

    for (int start = 0; start < buffer.getNumSamples(); start += referenceBlock.getNumSamples())
    {
        const auto count = juce::jmin (referenceBlock.getNumSamples(), buffer.getNumSamples() - start);
        const auto useReference = referenceGain.value > 0 || referenceGain.target > 0;
        if (useReference) reference.read (referenceBlock.getWritePointer (0), referenceBlock.getWritePointer (1), count);

        auto writeAt = scopeAt.load (std::memory_order_relaxed);
        for (int n = 0; n < count; ++n)
        {
            const auto at = start + n;
            const float raw[2] { buffer.getSample (0, at), buffer.getSample (channels - 1, at) };
            float f[2] { raw[0], raw[1] };
            const auto m = engine.process (f);
            glue = juce::jmax (glue, m.glue); clipped = juce::jmax (clipped, m.clip); limited = juce::jmax (limited, m.limit + m.guard); // la garde avant l'écrêteur est un limiteur aussi : on l'affiche avec
            averageLimit = m.limit + averageCoef * (averageLimit - m.limit);

            before.process (raw[0], raw[1]);
            after.process (f[0], f[1]);
            assistant.process (raw, f);
            highestPeak = juce::jmax (highestPeak, outputPeak.process (f));

            auto& slot = dry[(size_t) dryAt];
            const auto old = slot;
            slot = { raw[0], raw[1] };
            dryAt = (dryAt + 1) % (int) dry.size();

            const auto gm = listenGains[0].next(), go = listenGains[1].next(), gr = listenGains[2].next();
            for (int c = 0; c < 2; ++c)
            {
                f[c] = gm * f[c] + go * old[(size_t) c] + (useReference ? gr * referenceBlock.getSample (c, n) : 0.0f);
                scope[(size_t) c][(size_t) writeAt].store (f[c], std::memory_order_relaxed);
                if (c < channels) buffer.setSample (c, at, f[c]);
            }
            writeAt = (writeAt + 1) % scopeSize;
        }
        scopeAt.store (writeAt, std::memory_order_release);
    }

    const auto raise = [] (std::atomic<float>& a, float v) { if (v > a.load (std::memory_order_relaxed)) a.store (v, std::memory_order_relaxed); };
    raise (glueDb, glue); raise (clipDb, clipped); raise (limitDb, limited);
    limiterAverage.store (averageLimit, std::memory_order_relaxed);
    assistant.noteLimiter (averageLimit);
    truePeakDb.store (highestPeak > 1.0e-5f ? toDb (highestPeak) : silence, std::memory_order_relaxed);
}

void Processor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    if (dry.empty()) return;
    for (int n = 0; n < buffer.getNumSamples(); ++n)
    {
        auto& slot = dry[(size_t) dryAt];
        dryAt = (dryAt + 1) % (int) dry.size();
        for (int c = 0; c < juce::jmin (2, buffer.getNumChannels()); ++c)
        {
            const auto x = buffer.getSample (c, n);
            buffer.setSample (c, n, slot[(size_t) c]);
            slot[(size_t) c] = x;
        }
    }
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }

void Processor::loadReference (const juce::File& f)
{
    state.state.setProperty (referenceKey, f.getFullPathName(), nullptr);
    reference.load (f);
}

void Processor::getStateInformation (juce::MemoryBlock& data)
{
    if (const auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, data);
}

void Processor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return;
    auto restored = juce::ValueTree::fromXml (*xml);
    if (! restored.getChildWithProperty ("id", id::dose).isValid())
    {
        // Morceau enregistré avant l'EQ à lampe : seule l'ancienne « Chaleur » est rejouée, sans nouvelle couleur.
        const auto put = [&] (const char* name, float v)
        {
            auto child = restored.getChildWithProperty ("id", name);
            if (! child.isValid()) { child = juce::ValueTree ("PARAM"); child.setProperty ("id", name, nullptr); restored.appendChild (child, nullptr); }
            child.setProperty ("value", v, nullptr);
        };
        put (id::dose, 1);
        for (auto* name : { id::weight, id::dip, id::forward, id::tubeAir }) put (name, 0);
        if (const auto tube = restored.getChildWithProperty ("id", id::tubeOn); tube.isValid() && (float) tube["value"] < 0.5f) put (id::clip, 0);
    }
    state.replaceState (restored);
    const auto path = state.state.getProperty (referenceKey).toString();
    if (path.isEmpty()) reference.clear();
    else if (reference.file().getFullPathName() != path) reference.load (juce::File (path));
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new vernis::Processor(); }
