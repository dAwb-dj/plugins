#include "Processor.h"
#include "Editor.h"

namespace limaille
{
Processor::Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, JucePlugin_Name, createLayout())
{
    for (const auto& s : specs()) { parameters.push_back (state.getParameter (s.id)); raw.push_back (state.getRawParameterValue (s.id)); }
    state.state.addListener (this); history.title = [this] (int i) { return title (i); }; history.start();
    bakeAll();
    startTimerHz (20);
}

Processor::~Processor() { state.state.removeListener (this); }

static juce::String describe (const Spec& s, float v)
{
    using juce::String;
    if (s.unit == "%") return String (juce::roundToInt (v * 100)) + " %";
    if (s.unit == "deg") return String (juce::roundToInt (v * 360)) + String::charToString (0xb0);
    if (s.unit == "pan") { const auto p = juce::roundToInt (v * 100); return p == 0 ? String ("C") : p < 0 ? "L " + String (-p) : "R " + String (p); }
    if (s.unit == "Hz") return v >= 1000 ? String (v / 1000, 2) + " kHz" : v >= 100 ? String (juce::roundToInt (v)) + " Hz" : String (v, v >= 10 ? 1 : 2) + " Hz";
    if (s.unit == "s") return v < 0.01f ? String (v * 1000, 1) + " ms" : v < 1 ? String (juce::roundToInt (v * 1000)) + " ms" : String (v, 2) + " s";
    if (s.unit == "dB") return String (v, 1) + " dB";
    if (s.unit == "ct") return String (v, 1) + " ct";
    if (s.unit == "st") return String (v, 1) + " st";
    if (s.unit == "note") return juce::MidiMessage::getMidiNoteName (juce::roundToInt (v), true, true, 3);
    return String (juce::roundToInt (v));
}
static float understand (const Spec& s, const juce::String& t)
{
    const auto v = t.getFloatValue(); const auto low = t.toLowerCase();
    if (s.unit == "%") return v / 100;
    if (s.unit == "deg") return v / 360;
    if (s.unit == "pan") return low.contains ("l") ? -std::abs (low.retainCharacters ("0123456789.").getFloatValue()) / 100 : low.retainCharacters ("0123456789.-").getFloatValue() / 100;
    if (s.unit == "Hz") return low.contains ("k") ? v * 1000 : v;
    if (s.unit == "s") return low.contains ("m") ? v / 1000 : v;
    if (s.unit == "note" && low.isNotEmpty() && ! juce::CharacterFunctions::isDigit (low[0])) for (int n = 0; n < 128; ++n) if (juce::MidiMessage::getMidiNoteName (n, true, true, 3).equalsIgnoreCase (low.trim())) return (float) n;
    return v;
}

//==============================================================================
juce::String Processor::fxText (int unit, int knob, float n) const
{
    const auto& knobs = kindOf (kind (unit)).knobs; if (knob >= (int) knobs.size()) return {};
    const auto& s = knobs[(size_t) knob]; const auto at = kindOf (kind (unit)).find ("Sync"); const auto synced = at >= 0 && plain (fxParam (unit, fx::knob + at)) > 0.5f;
    if (s.unit == "sync") return n > 0.5f ? "On" : "Off";
    if (s.unit == "time" || s.unit == "rate") return synced ? juce::String (divisions[divisionAt (n)].name) : describe (Spec { "", "", 0, 1, 0, Spec::Law::linear, s.unit == "time" ? "s" : "Hz", 0, 0, {} }, s.unit == "time" ? freeTime (n) : freeRate (n));
    if (s.unit == "sweep") { const auto v = s.toPlain (n), hz = sweepOf (v); return std::abs (v) <= 0.02f ? juce::String ("Off") : (v < 0 ? "LP " : "HP ") + (hz >= 1000 ? juce::String (hz / 1000, 1) + "k" : juce::String (juce::roundToInt (hz))); }
    if (s.unit == "q") return juce::String (s.toPlain (n), 2);
    if (s.unit == ":1") return juce::String (s.toPlain (n), 1) + ":1";
    if (s.unit == "Hz" && s.lo < 0) return juce::String (s.toPlain (n), 1) + " Hz";
    return describe (s, s.toPlain (n));
}
float Processor::fxValue (int unit, int knob, const juce::String& t) const
{
    const auto& knobs = kindOf (kind (unit)).knobs; if (knob >= (int) knobs.size()) return 0;
    const auto& s = knobs[(size_t) knob]; if (s.unit == "sync") return t.containsIgnoreCase ("on") || t.getIntValue() > 0 ? 1.0f : 0.0f;
    for (int i = 0; i < 16; ++i) if ((s.unit == "time" || s.unit == "rate") && t.trim().equalsIgnoreCase (divisions[i].name)) return (float) i / 15;
    if (s.unit == "time") return juce::jlimit (0.0f, 1.0f, std::log2 (juce::jmax (0.001f, understand (Spec { "", "", 0, 1, 0, Spec::Law::linear, "s", 0, 0, {} }, t)) / 0.001f) / 10.965784f);
    if (s.unit == "rate") return juce::jlimit (0.0f, 1.0f, std::log2 (juce::jmax (0.02f, t.getFloatValue()) / 0.02f) / 9.965784f);
    if (s.unit == "sweep") { const auto hz = juce::jmax (20.0f, t.retainCharacters ("0123456789.").getFloatValue() * (t.containsIgnoreCase ("k") ? 1000 : 1)); return s.toNorm (t.containsIgnoreCase ("lp") ? juce::jlimit (-1.0f, 0.0f, std::log2 (hz / 18000) / 7.5f) : t.containsIgnoreCase ("hp") ? juce::jlimit (0.0f, 1.0f, std::log2 (hz / 25) / 8) : 0.0f); }
    return s.toNorm (understand (s, t));
}

juce::String Processor::family (int param) const
{
    if (param < subAt) return juce::String ("Osc ") + juce::String::charToString ((juce::juce_wchar) ('A' + param / osc::count));
    if (param < noiseAt) return "Sub";
    if (param < filterAt) return "Noise";
    if (param < envAt) return "Filter " + juce::String (1 + (param - filterAt) / filter::count);
    if (param < lfoAt) return "Env " + juce::String (1 + (param - envAt) / env::count);
    if (param < macroAt) return "LFO " + juce::String (1 + (param - lfoAt) / lfo::count);
    if (param < sendAt) return "Global";
    if (param < srcAt) return "Sends";
    if (param < fxAt) return juce::String ("Osc ") + juce::String::charToString ((juce::juce_wchar) ('A' + (param - srcAt) / src::count)) + " sound";
    if (param >= playAt) return "Play";
    if (param >= busAt) return "Buses";
    const auto u = (param - fxAt) / fx::count, r = rackOf (u); static constexpr const char* racks[] { "Main ", "Bus A ", "Bus B " };
    return racks[r] + juce::String (u - rackStart[r] + 1) + " " + juce::String (kindOf (kind (u)).name);
}
juce::String Processor::title (int param) const
{
    if (param < fxAt || param >= busAt) return specs()[(size_t) param].name;
    const auto k = (param - fxAt) % fx::count - fx::knob; const auto& knobs = kindOf (kind ((param - fxAt) / fx::count)).knobs;
    return k < 0 ? (k + fx::knob == fx::mix ? "Mix" : "Level") : k < (int) knobs.size() ? juce::String (knobs[(size_t) k].name) : juce::String ("Unused");
}

std::array<float, fx::count> Processor::unitValues (int u) const { std::array<float, fx::count> v {}; for (int k = 0; k < fx::count; ++k) v[(size_t) k] = plain (fxParam (u, k)); return v; }
void Processor::setAll (int u, const std::array<float, fx::count>& v) { for (int k = 0; k < fx::count; ++k) change (fxParam (u, k), v[(size_t) k]); }

void Processor::setUnit (int u, Fx f)
{
    if (kind (u) == f) return;
    // Les boutons changent de sens : leurs liaisons n'en ont plus.
    for (int s = 0; s < slotCount; ++s) if (const auto p = paramAt ((int) plain (slotParam (s, slot::target))); p >= fxParam (u, f == Fx::none ? 0 : (int) fx::knob) && p < fxParam (u + 1, 0)) disconnect (s);
    std::array<float, fx::count> v {}; const auto& k = kindOf (f);
    v[fx::type] = (float) (int) f; v[fx::on] = 1; v[fx::mode] = (float) k.mode; v[fx::lane] = f == Fx::none ? 0 : plain (fxParam (u, fx::lane)); v[fx::mix] = k.mix;
    for (size_t i = 0; i < knobCount; ++i) v[fx::knob + i] = i < k.knobs.size() ? k.knobs[i].toNorm (k.knobs[i].def) : 0.5f;
    setAll (u, v);
}

int Processor::addUnit (int rack, Fx f, int at)
{
    // À la suite du dernier effet ; si le bout du rack est pris, dans le dernier trou.
    auto free = -1; for (int u = rackStart[rack + 1] - 1; u >= rackStart[rack]; --u) { if (kind (u) == Fx::none) free = u; else if (free >= 0) break; }
    if (free < 0) return -1; setUnit (free, f); if (at >= 0 && at < free) { moveUnit (free, at); return at; } return free;
}

void Processor::moveUnit (int from, int to)
{
    if (from == to) return;
    std::array<int, fxCount> goes; for (int i = 0; i < fxCount; ++i) goes[(size_t) i] = i; // où va chaque place
    const auto target = kind (to) == Fx::none;
    if (target || rackOf (from) != rackOf (to)) std::swap (goes[(size_t) from], goes[(size_t) to]); // vers une place vide ou un autre rack : échange
    else { const auto step = from < to ? 1 : -1; for (int i = from; i != to; i += step) goes[(size_t) (i + step)] = i; goes[(size_t) from] = to; }
    std::array<std::array<float, fx::count>, fxCount> all; for (int i = 0; i < fxCount; ++i) all[(size_t) i] = unitValues (i);
    std::array<int, slotCount> aims; for (int s = 0; s < slotCount; ++s) aims[(size_t) s] = paramAt ((int) plain (slotParam (s, slot::target)));
    for (int i = 0; i < fxCount; ++i) if (goes[(size_t) i] != i) setAll (goes[(size_t) i], all[(size_t) i]);
    for (int s = 0; s < slotCount; ++s)
        if (const auto p = aims[(size_t) s]; p >= fxAt && p < busAt) { const auto u = (p - fxAt) / fx::count; if (const auto g = goes[(size_t) u]; g != u) change (slotParam (s, slot::target), (float) specs()[(size_t) fxParam (g, (p - fxAt) % fx::count)].target); }
}

void Processor::copyUnit (int u)
{
    const auto r = rackOf (u); auto place = -1;
    for (int i = u + 1; i < rackStart[r + 1] && place < 0; ++i) if (kind (i) == Fx::none) place = i;
    for (int i = u - 1; i >= rackStart[r] && place < 0; --i) if (kind (i) == Fx::none) place = i;
    if (place < 0) return;
    setAll (place, unitValues (u)); if (place > u + 1) moveUnit (place, u + 1);
}

Fx Processor::splitBefore (int u) const
{
    auto found = Fx::none;
    for (int i = rackStart[rackOf (u)]; i < u; ++i)
        if (plain (fxParam (i, fx::on)) > 0.5f && kind (i) != Fx::none) { if (isSplit (kind (i))) found = kind (i); else if (plain (fxParam (i, fx::lane)) < 0.5f) found = Fx::none; } // un effet sur « All » réunit les bandes
    return found;
}

juce::AudioProcessorValueTreeState::ParameterLayout Processor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < paramCount; ++i)
    {
        const auto& s = specs()[(size_t) i];
        const ParameterID id { s.id, i < subAt && i % osc::count == osc::from2 ? 6 : i >= playAt + play::mpe && i < slotAt ? 5 : i >= playAt && i < slotAt ? 4 : i >= srcAt && i < fxAt ? 3 : i >= sendAt && i < slotAt ? 2 : 1 }; // version du synthé où le réglage est arrivé : 0.1 à 0.5, puis 0.8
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
            if (s.unit == "fx")
            {
                // Le texte dépend de l'effet posé à cette place.
                const auto unit = (i - fxAt) / fx::count, knob = (i - fxAt) % fx::count - fx::knob;
                layout.add (std::make_unique<AudioParameterFloat> (id, s.name, range, s.def, AudioParameterFloatAttributes().withStringFromValueFunction ([this, unit, knob] (float v, int) { return fxText (unit, knob, v); })
                                .withValueFromStringFunction ([this, unit, knob] (const String& t) { return fxValue (unit, knob, t); })));
                continue;
            }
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
    for (int o = 0; o < oscCount; ++o) if (name == key ("sieve", o)) bakeSieve (o);
    for (int s = 0; s < slotsPerBank; ++s) if (name == key ("arp", s)) readScore (s); else if (name == key ("clip", s)) readScore (slotsPerBank + s);
    readWishes(); history.text (name);
    ++drawings;
}

void Processor::bake (int l)
{
    LfoTables t; shape (l).bake (t.drawn); path (l).bake (t.pathX, t.pathY);
    { const juce::SpinLock::ScopedLockType lock (drawingLock); pending[(size_t) l] = t; }
    redrawn[(size_t) l] = true; ++drawings;
}

void Processor::bakeSieve (int o)
{
    std::array<float, 257> t; const auto s = sieve (o); for (int i = 0; i <= 256; ++i) t[(size_t) i] = s.at ((float) i / 256);
    { const juce::SpinLock::ScopedLockType lock (drawingLock); pendingSieves[(size_t) o] = t; } sieved[(size_t) o] = true;
}

/** Relit la banque de motifs et de clips, ou un seul emplacement, et la passe au thread audio. */
void Processor::readScore (int only)
{
    const auto before = scores.hold(); auto next = before != nullptr && only >= 0 ? std::make_shared<Score> (*before) : std::make_shared<Score>();
    for (int s = 0; s < slotsPerBank; ++s)
    {
        const auto i = (size_t) s;
        if (only < 0 || only == s) next->arps[i] = std::make_shared<Arp> (Arp::parse (state.state.getProperty (key ("arp", s)).toString().toStdString()));
        if (only < 0 || only == slotsPerBank + s) { const auto t = state.state.getProperty (key ("clip", s)).toString(); next->clips[i] = t.isEmpty() ? nullptr : std::make_shared<Phrase> (Phrase::parse (t.toStdString())); }
    }
    scores.publish (std::move (next));
}

void Processor::record (bool on)
{
    collect(); if (on == player.recording.load()) return;
    if (on) { recordingSlot = slotNow (true); if (! hasPhrase (recordingSlot)) setPhrase (recordingSlot, Phrase()); change (playAt + play::mode, (float) (int) PlayMode::clip); for (auto& o : open) o.on = false; }
    player.recording = on;
}

void Processor::collect()
{
    Player::Take t; if (! player.pull (t)) return; auto c = phrase (recordingSlot); auto changed = false;
    do
    {
        auto& o = open[(size_t) t.note]; if (o.on) { auto length = t.at - o.at; if (length <= 0) length = c.loop ? length + c.length : 0.05f; c.notes.push_back ({ o.at, juce::jmax (0.05f, length), t.note, o.velocity }); changed = true; }
        o = t;
    } while (player.pull (t));
    if (changed) { c.tidy(); setPhrase (recordingSlot, c); }
}

void Processor::readWishes()
{
    const std::lock_guard<std::mutex> lock (wishLock); const juce::File preset (state.state.getProperty ("userPreset").toString());
    for (int o = 0; o < oscCount; ++o) { wishes[(size_t) o].sound = soundOf (o); wishes[(size_t) o].table = waveOf (o); const auto text = state.state.getProperty (key ("drawn", o)).toString(); auto& held = wishes[(size_t) o].drawn; if (text.isEmpty()) held = nullptr; else if (held == nullptr || *held != text) held = std::make_shared<const juce::String> (text); }
    folders.clearQuick(); if (preset != juce::File()) folders.add (preset.getParentDirectory());
    folders.add (juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Audio/Presets/dAwb").getChildFile (JucePlugin_Name).getChildFile ("Samples"));
}

void Processor::loadTables (bool now)
{
    auto& store = TableStore::get();
    store.loadSub();
    {
        std::array<Sources::Wish, oscCount> asked; juce::Array<juce::File> where; { const std::lock_guard<std::mutex> lock (wishLock); asked = wishes; where = folders; }
        for (int o = 0; o < oscCount; ++o) if (plain (oscParam (o, osc::on)) > 0.5f) { asked[(size_t) o].kind = engineOf (o); sources.ask (o, asked[(size_t) o], where, now); }
    }
    for (int o = 0; o < oscCount; ++o)
        if (const auto t = (int) plain (oscParam (o, osc::table)); plain (oscParam (o, osc::on)) > 0.5f && engineOf (o) == Kind::wavetable && store.ready (t) == nullptr) store.load (t);
    std::array<float, paramCount> all; for (size_t i = 0; i < all.size(); ++i) all[i] = plain ((int) i);
    engine.build (all.data());
}

void Processor::timerCallback() { loadTables(); sources.sweep (false); scores.sweep (false); adopt(); collect(); history.tick (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()); }

void Processor::adopt()
{
    for (int o = 0; o < oscCount; ++o)
    {
        auto& waited = adopting[(size_t) o]; if (waited.isEmpty()) continue; if (waited != soundOf (o)) { waited.clear(); continue; } if (sources.busy (o)) continue;
        waited.clear(); const auto m = sources.hold (o); if (m == nullptr || engineOf (o) == Kind::wavetable) continue;
        history.join ([&] { const auto put = [&] (int k, float v) { change (srcParam (o, k), v); }; put (src::start, 0); put (src::end, 1); put (src::loopStart, m->loopStart); put (src::loopEnd, m->loopEnd); put (src::root, std::round (m->root));
        if (engineOf (o) == Kind::sample) { put (src::loop, m->hasLoop ? 1.0f : 0.0f); put (src::fade, m->hasLoop ? 0.0f : 0.1f); } else if (engineOf (o) != Kind::multisample) put (src::loop, 1); });
    }
}

//==============================================================================
void Processor::setSound (int o, const juce::String& r) { change (oscParam (o, osc::on), 1); state.state.setProperty (key ("sample", o), r, nullptr); adopting[(size_t) o] = r; }
void Processor::setDrawn (int o, const Sketch& s) { change (oscParam (o, osc::on), 1); change (srcParam (o, src::kind), 0); state.state.setProperty (key ("drawn", o), juce::String (s.text()), nullptr); state.state.setProperty (key ("wave", o), "drawn:Drawn table", nullptr); }
void Processor::setWave (int o, const juce::String& r) { if (! r.startsWith ("drawn:")) state.state.removeProperty (key ("drawn", o), nullptr); if (r.isEmpty()) state.state.removeProperty (key ("wave", o), nullptr); else state.state.setProperty (key ("wave", o), r, nullptr); }

void Processor::openFile (int o, const juce::File& f, bool asTable)
{
    change (oscParam (o, osc::on), 1);
    if (asTable) { change (srcParam (o, src::kind), 0); setWave (o, import::refer (f)); return; }
    const auto now = engineOf (o); if (import::isInstrument (f)) change (srcParam (o, src::kind), (float) (int) Kind::multisample); else if (now == Kind::wavetable || now == Kind::multisample) change (srcParam (o, src::kind), (float) (int) Kind::sample);
    setSound (o, import::refer (f));
}

void Processor::setEngine (int o, Kind k)
{
    if (engineOf (o) == k) return;
    change (srcParam (o, src::kind), (float) (int) k); if (k == Kind::wavetable) return;
    const auto now = soundOf (o); const auto index = now.startsWith ("factory:") ? soundNamed (now.substring (8).toStdString()) : -1; const auto instrument = index >= 0 ? factorySounds[index].instrument : now.endsWithIgnoreCase (".sfz");
    if (now.isEmpty() || (k == Kind::multisample) != instrument) setSound (o, k == Kind::multisample ? "factory:Tine Piano" : k == Kind::sample ? "factory:Metal Hit" : "factory:Choir"); else adopting[(size_t) o] = now;
}

juce::String Processor::nameOfSound (int o) const
{
    const auto r = engineOf (o) == Kind::wavetable ? waveOf (o) : soundOf (o); if (r.startsWith ("factory:")) return r.substring (8);
    if (r.isEmpty()) return engineOf (o) == Kind::wavetable ? juce::String (tableNames[(size_t) plain (oscParam (o, osc::table))]) : juce::String ("No sound");
    const auto n = r.fromLastOccurrenceOf ("/", false, false); return n.containsChar ('.') ? n.upToLastOccurrenceOf (".", false, false) : n;
}

void Processor::prepareToPlay (double rate, int block)
{
    engine.prepare (rate); player.prepare (rate); sources.sweep (true); scores.sweep (true);
    loadTables (true);
    spare.assign ((size_t) juce::jmax (block, 1), 0.0f);
}

int Processor::fingerOf (const juce::MidiMessage& m) const { return mainChannel < 0 || m.getChannel() < 1 || m.getChannel() - 1 == mainChannel ? -1 : m.getChannel() - 1; }

void Processor::handle (const juce::MidiMessage& m)
{
    const auto finger = fingerOf (m); const auto out = [this, finger] (bool on, int note, float velocity) { if (on) engine.noteOn (note, velocity, player.straight() ? finger : -1); else engine.noteOff (note); };
    if (m.isNoteOn()) { if (finger >= 0) fingers[(size_t) m.getNoteNumber()] |= (uint16_t) (1 << finger); player.keyDown (m.getNoteNumber(), m.getFloatVelocity(), out); }
    else if (m.isNoteOff())
    {
        // En MPE, deux doigts peuvent tenir la même touche : seul le dernier la lâche vraiment.
        const auto n = m.getNoteNumber(); auto& on = fingers[(size_t) n]; if (finger >= 0) on = (uint16_t) (on & ~(1 << finger));
        if (finger >= 0 && on != 0) { if (const auto placed = player.placed (n); player.straight() && placed >= 0) engine.noteOff (placed, finger); } else player.keyUp (n, out);
    }
    else if (m.isPitchWheel()) { const auto v = juce::jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8191.0f); if (finger >= 0) engine.touch (finger).bend = v; else engine.setBend (v); }
    else if (m.isChannelPressure()) { const auto v = (float) m.getChannelPressureValue() / 127.0f; if (finger >= 0) engine.touch (finger).pressure = v; else engine.setPressure (v); }
    else if (m.isAftertouch()) engine.setPressure ((float) m.getAfterTouchValue() / 127.0f);
    else if (m.isAllNotesOff()) { player.releaseAll (out); engine.releaseAll(); pedal = false; fingers.fill (0); }
    else if (m.isAllSoundOff()) { player.releaseAll (out); engine.killAll(); pedal = false; fingers.fill (0); }
    else if (m.isController())
    {
        if (m.getControllerNumber() == 1) engine.setWheel ((float) m.getControllerValue() / 127.0f);
        if (m.getControllerNumber() == 74) { const auto v = (float) m.getControllerValue() / 127.0f; if (finger >= 0) engine.touch (finger).slide = v; else engine.setSlide (v); }
        if (m.getControllerNumber() == 64) { pedal = m.getControllerValue() >= 64; player.setPedal (pedal, out); engine.setPedal (pedal && player.straight()); }
    }
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const auto total = buffer.getNumSamples(), channels = juce::jmin (buffer.getNumChannels(), getMainBusNumOutputChannels());
    if (channels == 0 || spare.empty()) return;
    keyboard.processNextMidiBuffer (midi, 0, total, true);

    for (size_t i = 0; i < raw.size(); ++i) values[i] = raw[i]->load (std::memory_order_relaxed);
    if (isNonRealtime()) loadTables (true); // à l'export, le son attend ses tables
    for (int l = 0; l < lfoCount; ++l)
        if (redrawn[(size_t) l].load())
        {
            const juce::SpinLock::ScopedTryLockType lock (drawingLock);
            if (lock.isLocked()) { redrawn[(size_t) l] = false; engine.setLfo (l, pending[(size_t) l]); }
        }
    for (int o = 0; o < oscCount; ++o)
        if (sieved[(size_t) o].load())
        { const juce::SpinLock::ScopedTryLockType lock (drawingLock); if (lock.isLocked()) { sieved[(size_t) o] = false; engine.setSieve (o, pendingSieves[(size_t) o].data()); } }
    {
        const auto wanted = (int) values[(size_t) (playAt + play::mpe)]; const auto to = wanted == 0 ? -1 : wanted == 1 ? 0 : 15;
        if (to != mainChannel) { mainChannel = to; fingers.fill (0); player.releaseAll ([this] (bool, int note, float) { engine.noteOff (note); }); engine.releaseAll(); }
    }
    auto& store = TableStore::get();
    for (int o = 0; o < oscCount; ++o)
    {
        const auto* own = sources.table (o); engine.setTable (o, own != nullptr ? own : store.ready ((int) values[(size_t) oscParam (o, osc::table)]));
        engine.setMaterial (o, sources.material (o));
    }
    engine.setSubTable (store.subTable());
    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition()) engine.setTransport (position->getBpm().orFallback (120.0), position->getPpqPosition().orFallback (0.0), position->getIsPlaying());
    {
        // L'arpégiateur et les clips se calent sur la position du morceau, si l'hôte en donne une.
        auto bpm = 120.0, ppq = 0.0; auto runs = false;
        if (auto* head = getPlayHead()) if (const auto position = head->getPosition()) { bpm = position->getBpm().orFallback (120.0); runs = position->getIsPlaying() && position->getPpqPosition().hasValue(); ppq = position->getPpqPosition().orFallback (0.0); }
        const auto now = [&] (int k) { return (int) values[(size_t) (playAt + k)]; }; const auto before = player.straight();
        player.follow ({ (PlayMode) now (play::mode), now (play::arp), now (play::clip), now (play::transpose), now (play::root), now (play::scale) }, scores.read(), bpm, ppq, runs, [this] (bool on, int note, float v) { if (on) engine.noteOn (note, v); else engine.noteOff (note); });
        if (before != player.straight()) engine.setPedal (pedal && player.straight()); // la pédale tient les touches de l'arpège, pas ses notes
    }
    const auto automated = player.automates(); const auto lead = [&] (auto&& use) { for (int m = 0; m < macroCount; ++m) if (const auto v = player.macro (m); v >= 0) use (m, v); };
    if (automated) lead ([&] (int m, float v) { values[(size_t) (macroAt + m)] = v; });
    engine.setParameters (values.data());

    // Le son avance d'un événement MIDI au suivant : chaque note tombe à l'échantillon près.
    auto at = 0;
    const auto send = [this] (bool on, int note, float v) { if (on) engine.noteOn (note, v); else engine.noteOff (note); };
    const auto advance = [&] (int until)
    {
        while (at < until)
        {
            // Un morceau s'arrête au prochain départ ou à la prochaine fin de note de l'arpège ou du clip.
            auto most = channels > 1 ? until - at : juce::jmin (until - at, (int) spare.size()); if (automated) { most = juce::jmin (most, 128); lead ([this] (int m, float v) { engine.setMacro (m, v); }); }
            const auto n = player.until (most); if (n == 0) { player.fire (send); continue; }
            auto* left = buffer.getWritePointer (0, at); auto* right = channels > 1 ? buffer.getWritePointer (1, at) : spare.data();
            engine.render (left, right, n);
            if (channels == 1) for (int s = 0; s < n; ++s) left[s] = 0.5f * (left[s] + right[s]);
            at += n; player.advance (n);
        }
    };
    for (const auto item : midi) { advance (juce::jlimit (0, total, item.samplePosition)); handle (item.getMessage()); }
    advance (total);
    for (int c = channels; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, total);
    sources.passed(); scores.passed(); player.show();
    peakLeft.push (buffer.getMagnitude (0, 0, total)); peakRight.push (buffer.getMagnitude (channels > 1 ? 1 : 0, 0, total));
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }

void Processor::getStateInformation (juce::MemoryBlock& data)
{ if (const auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, data); }

void Processor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType())) return;
    auto tree = juce::ValueTree::fromXml (*xml); renew (tree); state.replaceState (tree);
    bakeAll(); history.forget();
}

/** Les noms d'avant la 0.7 deviennent les nouveaux ; aucun réglage ne bouge. */
void Processor::renew (juce::ValueTree& tree)
{
    if (tree.hasProperty ("preset")) tree.setProperty ("preset", nameNow (tree["preset"].toString()), nullptr);
    for (int o = 0; o < oscCount; ++o)
        if (const auto was = tree[key ("sample", o)].toString(); was.startsWith ("factory:"))
            if (const auto i = soundNamed (was.substring (8).toStdString()); i >= 0) tree.setProperty (key ("sample", o), "factory:" + juce::String (factorySounds[i].name), nullptr);
}

void Processor::replace (juce::ValueTree tree)
{
    renew (tree);
    for (const auto* id : deviceSettings)
    {
        const auto now = plain (indexOf (id)); auto child = tree.getChildWithProperty ("id", id);
        if (! child.isValid()) { child = juce::ValueTree ("PARAM"); child.setProperty ("id", id, nullptr); tree.appendChild (child, nullptr); }
        child.setProperty ("value", now, nullptr);
    }
    state.replaceState (tree);
}
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new limaille::Processor(); }
