#pragma once
#include <atomic>
#include <cstring>
#include "Effects.h"
#include "Modulators.h"
#include "Oscillator.h"
#include "Player.h"
#include "Sampled.h"

/** Moteur de Limaille, sans dépendance à JUCE.

    Chemin d'une voix : sources (oscillateurs, sub, bruit) -> chemins « filtre 1 », « filtre 2 », « direct » -> filtres -> enveloppe 1
    -> départs vers le rack principal et les bus A et B. Les effets passent après la somme des voix (Effects.h).
    Un oscillateur lit une table d'ondes (Oscillator.h) ou un son enregistré (Sampled.h) selon son réglage « engine ». */
namespace limaille
{
struct Link { int source, via; float amount, curve; bool bipolar; };
/** Un réglage modulé et ses liaisons, rangées à la suite dans Context::links. */
struct Target { int param, first, count; };

/** Tout ce que les voix lisent sans jamais l'écrire pendant un morceau. */
struct Context
{
    float rate = 48000, bpm = 120;
    float base[liveCount] {}, norm[liveCount] {};       // réglages lissés, en clair et de 0 à 1
    const Wavetable* tables[oscCount] {}; const Wavetable* subTable = nullptr;
    const Material* materials[oscCount] {}; Kind kinds[oscCount] {}; Cloud* clouds[oscCount] {}; Weave* weaves[oscCount] {}; // une place par voix, créées à la demande
    float sieves[oscCount][257] {};
    LfoTables lfoTables[lfoCount];
    float lfoX[lfoCount] {}, lfoY[lfoCount] {};           // LFO communs (libres ou mono)
    bool lfoUsed[lfoCount] {}, lfoShared[lfoCount] {}, envUsed[envCount] {};
    Link links[slotCount] {}; Target targets[slotCount] {}; int targetCount = 0; // réglages visés dans les voix
    Target after[slotCount] {}; int afterCount = 0;                                  // et dans les effets
    float wheel = 0, bend = 0, pressure = 0;
    int order[oscCount] { 0, 1, 2 }; bool heard[oscCount] {}; bool subHeard = false, noiseHeard = false;
    int zones[oscCount][4] { { 0, 127, 1, 127 }, { 0, 127, 1, 127 }, { 0, 127, 1, 127 } }; // touches et vélocités de chaque oscillateur
};

inline float lfoHz (const Context& c, const float* p)
{ return p[lfo::sync] > 0.5f ? c.bpm / (60.0f * divisions[std::clamp ((int) p[lfo::division], 0, 15)].beats) : p[lfo::rate]; }

class Voice
{
public:
    void prepare (float rate) { for (auto& f : filters) f.prepare (rate); active = false; }

    void start (const Context& c, int midiNote, float velocity, float glideFrom, bool alternate, uint32_t seed, uint64_t when)
    {
        random.s = seed | 1u;
        note = midiNote; pitch = glideFrom; order = when; active = held = true; sustained = dying = false; fade = 1; gain = 0;
        strike = velocity; chance = random.unit(); swing = alternate ? 1.0f : 0.0f; drift = 0; driftGoal = 2 * random.unit() - 1; driftAt = 0;
        std::memcpy (value, c.base, sizeof value); aim (c, velocity);
        for (auto& e : envs) e.start (true);
        for (auto& l : lfos) l.start (random);
        modulate (c, 0); // les positions de départ peuvent elles-mêmes être modulées
        for (int o = 0; o < oscCount; ++o) oscs[o].start (value + oscParam (o, 0), random);
        subOsc.start(); noiseGen.start (random);
        for (int o = 0; o < oscCount; ++o) sampled[o].start ({ midiNote, velocity, (uint32_t) when, seed ^ (0x51f15eu * (uint32_t) (o + 1)) }, false);
        for (auto& f : filters) f.reset();
        std::memset (mono, 0, sizeof mono); for (auto& p : sent) for (auto& v : p) v = -1;
    }
    /** Change de note sans couper le son. */
    void move (const Context& c, int midiNote, float velocity, bool retrigger)
    {
        note = midiNote; aim (c, velocity); held = true; sustained = false;
        if (retrigger) { strike = velocity; again = true; for (auto& e : envs) e.start (false); for (auto& l : lfos) l.start (random); }
    }
    void release() { held = sustained = false; for (auto& e : envs) e.release(); }
    void kill() { dying = true; }
    void silence() { active = false; }

    /** Ajoute n échantillons (32 au plus) aux trois sorties : principale, bus A, bus B. */
    void render (const Context& c, int n, float (&out)[3][2][chunk])
    {
        const auto seconds = (float) n / c.rate;
        modulate (c, seconds);

        // Hauteur : portamento à durée constante, dérive lente, molette.
        const auto glide = value[globalAt + global::glide];
        if (glide < 0.0005f) pitch = (float) note;
        else if (glideLeft > 0) { pitch += ((float) note - pitch) * std::min (1.0f, seconds / glideLeft); glideLeft -= seconds; }
        else pitch = (float) note;
        if ((driftAt += seconds) > 0.4f) { driftAt = 0; driftGoal = 2 * random.unit() - 1; }
        drift += (driftGoal - drift) * std::min (1.0f, seconds * 2);
        const auto bendRange = c.bend >= 0 ? c.base[globalAt + global::bendUp] : c.base[globalAt + global::bendDown];
        const auto tuned = pitch + c.bend * bendRange + 0.01f * (value[globalAt + global::tune] + 12 * value[globalAt + global::drift] * drift);

        float in[5][2][chunk]; std::memset (in, 0, sizeof in); // filtre 1, filtre 2, direct, puis droit vers chaque bus
        sources (c, tuned, n, in);

        const auto* f1 = value + filterParam (0, 0); const auto* f2 = value + filterParam (1, 0);
        const auto series = c.base[globalAt + global::series] > 0.5f;
        const auto run = [&] (int f, const float* p)
        { if (p[filter::on] > 0.5f && feeds[f]) filters[f].process (p, p[filter::cut] * std::exp2 (p[filter::key] * (tuned - 60) / 12), n, in[f][0], in[f][1]); };
        run (0, f1);
        if (series && feeds[0]) { feeds[1] = true; for (int ch = 0; ch < 2; ++ch) for (int s = 0; s < n; ++s) { in[1][ch][s] += in[0][ch][s]; in[0][ch][s] = 0; } }
        run (1, f2);

        // Enveloppe 1 : toujours le volume. La vélocité s'y applique selon son réglage.
        const auto sensitivity = c.base[globalAt + global::velocity];
        auto goal = envs[0].level() * (1 - sensitivity + sensitivity * strike * strike);
        if (dying) { fade = std::max (0.0f, fade - seconds / 0.003f); goal *= fade; }
        const auto step = (goal - gain) / (float) n; float loud[chunk]; for (int s = 0; s < n; ++s) loud[s] = gain += step;
        const auto add = [&] (int path, int end, float from, float to)
        { const auto d = (to - from) / (float) n; for (int ch = 0; ch < 2; ++ch) for (int s = 0; s < n; ++s) out[end][ch][s] += loud[s] * (from + d * (float) (s + 1)) * in[path][ch][s]; };
        for (int path = 0; path < pathCount; ++path)
            for (int end = 0; end < send::count; ++end)
            {
                const auto to = value[sendParam (path, end)]; auto& from = sent[path][end]; if (from < 0) from = to;
                if (feeds[path] && (from > 0 || to > 0)) add (path, end, from, to);
                from = to;
            }
        for (int b = 0; b < busCount; ++b) if (feeds[3 + b]) add (3 + b, 1 + b, 1, 1);
        gain = goal;
        if ((envs[0].idle() || (dying && fade <= 0))) active = false;
    }

    void glideOver (float seconds) { glideLeft = seconds; }
    const float* values() const { return value; }
    const Trace& trace (int o) const { return sampled[o].seen(); }
    int place = 0; // rang dans le moteur : désigne sa mémoire de travail
    const LfoState& lfoState (int l) const { return lfos[l]; }
    float envLevel (int e) const { return envs[e].level(); }

    bool active = false, held = false, sustained = false, dying = false;
    int note = 60; uint64_t order = 0; float pitch = 60;

private:
    void aim (const Context& c, float velocity)
    { const auto v = std::max (1, (int) std::lround (velocity * 127)); for (int o = 0; o < oscCount; ++o) { const auto* z = c.zones[o]; inZone[o] = note >= z[0] && note <= z[1] && v >= z[2] && v <= z[3]; } }
    void sources (const Context& c, float tuned, int n, float (&in)[5][2][chunk])
    {
        for (auto& f : feeds) f = false;
        const auto cycles = [&] (float semitones) { return std::min (0.49f, 440.0f * std::exp2 ((semitones - 69) / 12) / c.rate); };
        const auto send = [&] (int route, auto&& render)
        {
            const auto r = (Route) route;
            if (r == Route::both)
            {
                float l[chunk] {}, rr[chunk] {}; render (l, rr); feeds[0] = feeds[1] = true;
                for (int f = 0; f < 2; ++f) for (int s = 0; s < n; ++s) { in[f][0][s] += l[s]; in[f][1][s] += rr[s]; }
            }
            else { const auto k = r < Route::both ? route : route - 1; feeds[k] = true; render (in[k][0], in[k][1]); }
        };
        if (c.noiseHeard) { const auto* p = value + noiseAt; send ((int) p[noise::route], [&] (float* l, float* r) { noiseGen.render (p, cycles (tuned), c.rate, n, l, r, mono[4]); }); }
        if (c.subHeard && c.subTable != nullptr)
        { const auto* p = value + subAt; send ((int) p[sub::route], [&] (float* l, float* r) { subOsc.render (*c.subTable, p, cycles (tuned + 12 * p[sub::oct]), n, l, r, mono[3]); }); }
        for (const auto o : c.order)
        {
            const auto kind = c.kinds[o]; const auto wave = kind == Kind::wavetable;
            if (! c.heard[o] || ! inZone[o] || (wave ? c.tables[o] == nullptr : c.materials[o] == nullptr || (kind == Kind::spectral && c.materials[o]->spectrum() == nullptr))) continue;
            const auto* p = value + oscParam (o, 0);
            if (! wave)
            {
                if (again) sampled[o].start ({ note, strike, (uint32_t) order + ++turns, random.bits() }, true);
                float from[chunk]; std::memcpy (from, mono[(int) p[osc::from]], sizeof from); const auto detuned = 12 * p[osc::oct] + p[osc::semi] + p[osc::coarse] + 0.01f * p[osc::fine];
                send ((int) p[osc::route], [&] (float* l, float* r)
                { sampled[o].render (*c.materials[o], kind, p, value + srcParam (o, 0), tuned, detuned, c.rate, from, n, l, r, mono[o], c.clouds[o] != nullptr ? c.clouds[o] + place : nullptr, c.weaves[o] != nullptr ? c.weaves[o] + place : nullptr, c.sieves[o]); });
                continue;
            }
            const auto inc = cycles (tuned + 12 * p[osc::oct] + p[osc::semi] + p[osc::coarse] + 0.01f * p[osc::fine]);
            float from[chunk]; std::memcpy (from, mono[(int) p[osc::from]], sizeof from); // copie : un oscillateur peut se moduler lui-même
            send ((int) p[osc::route], [&] (float* l, float* r) { oscs[o].render (*c.tables[o], p, inc, from, n, l, r, mono[o]); });
        }
        again = false;
    }

public:
    /** Valeur d'une source de modulation, entendue par cette voix. */
    float read (const Context& c, int s) const
    {
        using namespace source;
        if (s >= lfoY1) { const auto l = s - lfoY1; return c.lfoShared[l] ? c.lfoY[l] : lfos[l].y(); }
        if (s >= macro1 && s < velocity) return c.base[macroAt + s - macro1];
        if (s >= lfo1 && s < macro1) { const auto l = s - lfo1; return c.lfoShared[l] ? c.lfoX[l] : lfos[l].x(); }
        if (s >= env1 && s < lfo1) return envs[s - env1].level();
        switch (s)
        {
            case velocity: return strike;
            case source::note: return std::clamp (pitch / 127.0f, 0.0f, 1.0f);
            case wheel: return c.wheel;
            case bend: return 0.5f + 0.5f * c.bend;
            case pressure: return c.pressure;
            case source::random: return chance;
            case alternate: return swing;
            default: return 0;
        }
    }
    /** Réglage modulé : sa valeur de 0 à 1, plus ses liaisons. */
    float total (const Context& c, const Target& target) const
    {
        auto sum = c.norm[target.param];
        for (int i = target.first; i < target.first + target.count; ++i)
        {
            const auto& link = c.links[i];
            auto v = read (c, link.source);
            if (link.curve != 0) v = curved (v, link.curve);
            if (link.bipolar) v = 2 * v - 1;
            if (link.via != source::none) v *= read (c, link.via);
            sum += link.amount * v;
        }
        return sum;
    }

private:
    void modulate (const Context& c, float seconds)
    {
        // Les réglages modulés d'une enveloppe ou d'un LFO viennent du morceau précédent : 0,7 ms de retard au plus.
        for (int e = 0; e < envCount; ++e) if (e == 0 || c.envUsed[e]) envs[e].advance (value + envParam (e, 0), seconds);
        for (int l = 0; l < lfoCount; ++l) if (c.lfoUsed[l] && ! c.lfoShared[l]) { const auto* p = value + lfoParam (l, 0); lfos[l].advance (p, c.lfoTables[l], lfoHz (c, p), seconds, random); }

        std::memcpy (value, c.base, sizeof value);
        for (int t = 0; t < c.targetCount; ++t)
        {
            const auto& target = c.targets[t];
            value[target.param] = specs()[(size_t) target.param].toPlain (total (c, target));
        }
    }

    float value[soundCount] {}, mono[5][chunk] {};
    WavetableOscillator oscs[oscCount]; SampledOscillator sampled[oscCount]; bool again = false; uint32_t turns = 0; SubOscillator subOsc; NoiseSource noiseGen;
    VoiceFilter filters[filterCount]; Envelope envs[envCount]; LfoState lfos[lfoCount];
    Random random; bool feeds[5] {}, inZone[oscCount] { true, true, true }; float sent[pathCount][send::count] {};
    float strike = 1, chance = 0, swing = 0, gain = 0, fade = 1, glideLeft = 0, drift = 0, driftGoal = 0, driftAt = 0;
};

class Engine
{
public:
    static constexpr int voiceCount = 40; // 32 notes, plus la place pour éteindre en douceur celles qu'on vole

    /** Ce que l'interface affiche : la voix la plus récente. */
    struct Display
    {
        std::atomic<float> pos[oscCount] {}, cut[filterCount] {}, lfoPhase[lfoCount] {}, lfoX[lfoCount] {}, lfoY[lfoCount] {}, env[envCount] {};
        std::atomic<int> voices { 0 };
        std::atomic<float> head[oscCount] {}, grain[oscCount][Trace::most] {}; std::atomic<int> grains[oscCount] {};
    };

    Engine() { for (int i = 0; i < voiceCount; ++i) voices[i].place = i; }
    void prepare (double sampleRate) { context.rate = (float) sampleRate; for (auto& v : voices) v.prepare (context.rate); racks.prepare (context.rate); settled = false; reset(); }
    /** Hors du thread audio : crée les effets demandés et calcule leurs réponses. */
    void build (const float* plain)
    {
        racks.build (plain); const std::lock_guard<std::mutex> lock (making);
        for (int o = 0; o < oscCount; ++o)
        {
            const auto kind = (Kind) (int) plain[srcParam (o, src::kind)];
            if (kind == Kind::granular && ownClouds[o] == nullptr) { ownClouds[o] = std::make_unique<Cloud[]> (voiceCount); clouds[o].store (ownClouds[o].get(), std::memory_order_release); }
            if (kind == Kind::spectral && ownWeaves[o] == nullptr) { Spectrum::fft(); Spectrum::window(); ownWeaves[o] = std::make_unique<Weave[]> (voiceCount); weaves[o].store (ownWeaves[o].get(), std::memory_order_release); }
        }
    }
    void reset() { for (auto& v : voices) v.silence(); keyCount = 0; pedal = false; context.bend = context.wheel = context.pressure = 0; for (auto& l : shared) l.start (random); racks.reset(); }

    void setLfo (int l, const LfoTables& t) { context.lfoTables[l] = t; }
    void setTransport (double bpm, double ppq, bool playing) { context.bpm = (float) std::clamp (bpm, 20.0, 999.0); song = ppq; songRuns = playing; }

    /** Réglages du bloc, dans l'ordre des specs. */
    void setParameters (const float* plain)
    {
        const auto& all = specs();
        for (int i = 0; i < liveCount; ++i)
        {
            if (wanted[i] == plain[i] && settled) continue;
            wanted[i] = plain[i];
            goal[i] = all[(size_t) i].toNorm (plain[i]);
            if (! settled || all[(size_t) i].discrete() || all[(size_t) i].step > 0) { context.norm[i] = goal[i]; context.base[i] = plain[i]; }
            else moving = true;
        }
        settled = true;

        for (int o = 0; o < oscCount; ++o) for (int k = 0; k < 4; ++k) context.zones[o][k] = (int) plain[playAt + play::lowKey + k * oscCount + o];

        // Matrice : seules les liaisons actives, regroupées par réglage visé. Une source qui ne sert à rien n'est pas calculée.
        auto& c = context;
        for (auto& u : c.envUsed) u = false;
        for (auto& u : c.lfoUsed) u = false;
        const auto use = [&] (int s)
        {
            if (s >= source::env1 && s < source::lfo1) c.envUsed[s - source::env1] = true;
            if (s >= source::lfo1 && s < source::macro1) c.lfoUsed[s - source::lfo1] = true;
            if (s >= source::lfoY1) c.lfoUsed[s - source::lfoY1] = true;
        };
        int slotTarget[slotCount], links = 0; c.targetCount = c.afterCount = 0;
        for (int s = 0; s < slotCount; ++s)
        {
            const auto* p = plain + slotParam (s, 0);
            const auto linked = p[slot::on] > 0.5f && p[slot::source] > 0.5f && p[slot::amount] != 0;
            slotTarget[s] = linked ? paramAt ((int) p[slot::target]) : -1;
        }
        for (int s = 0; s < slotCount; ++s)
        {
            if (slotTarget[s] < 0) continue;
            const auto param = slotTarget[s];
            auto& t = param < soundCount ? c.targets[c.targetCount++] : c.after[c.afterCount++]; t = { param, links, 0 };
            for (int k = s; k < slotCount; ++k)
                if (slotTarget[k] == param)
                {
                    const auto* p = plain + slotParam (k, 0);
                    c.links[links++] = { (int) p[slot::source], (int) p[slot::via], p[slot::amount], std::abs (p[slot::curve]) < 0.01f ? 0.0f : p[slot::curve], p[slot::bipolar] > 0.5f };
                    use ((int) p[slot::source]); use ((int) p[slot::via]);
                    ++t.count; slotTarget[k] = -1;
                }
        }
        for (int o = 0; o < oscCount; ++o) { c.kinds[o] = (Kind) (int) c.base[srcParam (o, src::kind)]; c.clouds[o] = clouds[o].load (std::memory_order_acquire); c.weaves[o] = weaves[o].load (std::memory_order_acquire); }
        for (int l = 0; l < lfoCount; ++l) { const auto* p = c.base + lfoParam (l, 0); c.lfoShared[l] = p[lfo::mono] > 0.5f || (int) p[lfo::mode] == (int) LfoMode::free; }

        // Oscillateurs utiles : allumés, et entendus ou modulateurs d'un autre. Les modulateurs passent d'abord.
        const auto modulated = [&] (int param) { for (int t = 0; t < c.targetCount; ++t) if (c.targets[t].param == param) return true; return false; };
        const auto bends = [&] (int o) { const auto* p = c.base + oscParam (o, 0); const auto w = [] (float v) { return v >= (float) Warp::fm; }; return w (p[osc::warp1]) || w (p[osc::warp2]); };
        bool audible[5];
        for (int o = 0; o < oscCount; ++o) audible[o] = c.base[oscParam (o, osc::on)] > 0.5f && (goal[oscParam (o, osc::level)] > 0 || c.base[oscParam (o, osc::level)] > 0 || modulated (oscParam (o, osc::level)));
        audible[3] = c.base[subAt + sub::on] > 0.5f; audible[4] = c.base[noiseAt + noise::on] > 0.5f;
        for (int pass = 0; pass < oscCount; ++pass)
            for (int o = 0; o < oscCount; ++o)
                if (audible[o] && bends (o)) { const auto from = (int) c.base[oscParam (o, osc::from)]; if (from < 3 && c.base[oscParam (from, osc::on)] > 0.5f) audible[from] = true; }
        bool done[oscCount] {}; int at = 0;
        for (int pass = 0; pass < oscCount; ++pass)
            for (int o = 0; o < oscCount; ++o)
                if (! done[o]) { const auto from = (int) c.base[oscParam (o, osc::from)]; if (! audible[o] || ! bends (o) || from > 2 || from == o || done[from] || pass == oscCount - 1) { c.order[at++] = o; done[o] = true; } }
        for (int o = 0; o < oscCount; ++o) c.heard[o] = audible[o];
        c.subHeard = audible[3]; c.noiseHeard = audible[4];
    }

    /** Tables nécessaires au son en cours ; une table pas encore prête est simplement muette. */
    void setTable (int o, const Wavetable* t) { context.tables[o] = t; }
    void setMaterial (int o, const Material* m) { context.materials[o] = m; }
    void setSieve (int o, const float* curve) { std::memcpy (context.sieves[o], curve, sizeof context.sieves[o]); }
    void setSubTable (const Wavetable* t) { context.subTable = t; }

    //==============================================================================
    void noteOn (int note, float velocity)
    {
        const auto& c = context;
        const auto mode = (Play) (int) c.base[globalAt + global::mode];
        const auto legato = keyCount > 0;
        forgetKey (note); if (keyCount < 128) keys[keyCount++] = { note, velocity };
        const auto glide = c.base[globalAt + global::glide] > 0.0005f && lastNote >= 0 && (legato || c.base[globalAt + global::glideAlways] > 0.5f);
        if (! legato) for (int l = 0; l < lfoCount; ++l) if (c.lfoShared[l] && (int) c.base[lfoParam (l, lfo::mode)] != (int) LfoMode::free) shared[l].start (random);

        if (mode != Play::poly)
            for (auto& v : voices)
                if (v.active && ! v.dying && v.order == newest)
                {
                    if (! v.held && ! v.sustained) break; // en train de s'éteindre : une nouvelle voix, l'ancienne s'efface
                    if (glide) v.glideOver (c.base[globalAt + global::glide]); else v.pitch = (float) note;
                    v.move (c, note, velocity, mode == Play::mono); lastNote = note;
                    return;
                }
        begin (note, velocity, glide);
    }

    void noteOff (int note)
    {
        forgetKey (note);
        const auto mode = (Play) (int) context.base[globalAt + global::mode];
        if (mode != Play::poly && keyCount > 0)
        {
            // Retour à la touche encore tenue.
            const auto back = keys[keyCount - 1];
            for (auto& v : voices)
                if (v.active && ! v.dying && v.order == newest && v.note == note)
                {
                    const auto glide = context.base[globalAt + global::glide];
                    if (glide > 0.0005f) v.glideOver (glide); else v.pitch = (float) back.note;
                    v.move (context, back.note, back.velocity, mode == Play::mono); lastNote = back.note;
                }
            return;
        }
        for (auto& v : voices) if (v.active && v.held && v.note == note) { if (pedal) { v.held = false; v.sustained = true; } else v.release(); }
    }
    void setPedal (bool down) { pedal = down; if (! down) for (auto& v : voices) if (v.active && v.sustained) v.release(); }
    /** Une macro menée par un clip, entre deux blocs de réglages. */
    void setMacro (int m, float v) { const auto i = macroAt + m; if (wanted[i] != v) { wanted[i] = goal[i] = v; moving = true; } }
    void setBend (float v) { context.bend = v; }
    void setWheel (float v) { context.wheel = v; }
    void setPressure (float v) { context.pressure = v; }
    void releaseAll() { keyCount = 0; pedal = false; for (auto& v : voices) if (v.active) v.release(); }
    void killAll() { releaseAll(); for (auto& v : voices) if (v.active) v.kill(); }

    //==============================================================================
    /** Remplace left/right par le son du synthé. */
    void render (float* left, float* right, int count)
    {
        for (int done = 0; done < count;)
        {
            const auto n = std::min (chunk, count - done); auto& c = context;
            advanceShared (n);
            float out[3][2][chunk]; std::memset (out, 0, sizeof out);
            for (auto& v : voices) if (v.active) { v.render (c, n, out); if (v.order == newest) leader = &v; }

            // Effets : leurs modulations suivent la dernière note jouée.
            for (auto& o : out) for (auto& ch : o) for (int s = 0; s < n; ++s) ch[s] *= 0.5f;
            std::memcpy (live + fxAt, c.base + fxAt, sizeof (float) * (liveCount - fxAt));
            for (int t = 0; t < c.afterCount; ++t) { const auto k = c.after[t].param; live[k] = specs()[(size_t) k].toPlain (leader->total (c, c.after[t])); }
            const auto run = [&] (int rack) { return racks.process (rack, live, c.bpm, out[rack][0], out[rack][1], n); };
            for (int b = 0; b < busCount; ++b)
            {
                const auto to = live[busAt + bus::levelA + b], step = (to - returned[b]) / (float) n; auto* end = out[live[busAt + bus::insertA + b] > 0.5f ? 0 : 1 + b][0];
                if (run (1 + b)) for (int ch = 0; ch < 2; ++ch) { auto* o = out[1 + b][ch]; auto g = returned[b]; for (int s = 0; s < n; ++s) { g += step; o[s] *= g; } if (end == out[0][0]) for (int s = 0; s < n; ++s) { out[0][ch][s] += o[s]; o[s] = 0; } }
                returned[b] = to;
            }
            run (0);
            const auto next = std::pow (10.0f, c.base[globalAt + global::volume] / 20), step = (next - volume) / (float) n;
            for (int s = 0; s < n; ++s) { volume += step; left[done + s] = volume * (out[0][0][s] + out[1][0][s] + out[2][0][s]); right[done + s] = volume * (out[0][1][s] + out[1][1][s] + out[2][1][s]); }
            volume = next; done += n;
        }
        publish();
    }

    int activeVoices() const { auto n = 0; for (auto& v : voices) n += v.active; return n; }
    Display display;

private:
    struct Key { int note; float velocity; };
    void forgetKey (int note) { auto n = 0; for (int i = 0; i < keyCount; ++i) if (keys[i].note != note) keys[n++] = keys[i]; keyCount = n; }

    void begin (int note, float velocity, bool glide)
    {
        const auto mode = (Play) (int) context.base[globalAt + global::mode];
        const auto limit = mode == Play::poly ? std::clamp ((int) context.base[globalAt + global::voices], 1, 32) : 1;
        auto sounding = 0; for (auto& v : voices) sounding += v.active && ! v.dying;
        while (sounding-- >= limit)
        {
            // On vole d'abord une note relâchée, sinon la plus ancienne.
            Voice* victim = nullptr;
            for (auto& v : voices) if (v.active && ! v.dying && (victim == nullptr || std::pair (v.held || v.sustained, v.order) < std::pair (victim->held || victim->sustained, victim->order))) victim = &v;
            if (victim != nullptr) victim->kill();
        }
        Voice* place = nullptr;
        for (auto& v : voices) if (! v.active) { place = &v; break; }
        if (place == nullptr) { for (auto& v : voices) if (place == nullptr || std::pair (! v.dying, v.order) < std::pair (! place->dying, place->order)) place = &v; }
        swing = ! swing; newest = ++clock;
        place->start (context, note, velocity, glide ? (float) lastNote : (float) note, swing, random.bits(), newest);
        place->glideOver (glide ? context.base[globalAt + global::glide] : 0.0f);
        lastNote = note;
    }

    void advanceShared (int n)
    {
        auto& c = context;
        if (moving)
        {
            // Lissage des boutons, fait une fois pour toutes les voix.
            const auto k = std::min (1.0f, (float) n / (0.004f * c.rate)); moving = false;
            for (int i = 0; i < liveCount; ++i)
            {
                const auto gap = goal[i] - c.norm[i]; if (gap == 0) continue;
                if (std::abs (gap) < 1.0e-4f) { c.norm[i] = goal[i]; c.base[i] = wanted[i]; }
                else { c.norm[i] += gap * k; c.base[i] = specs()[(size_t) i].toPlain (c.norm[i]); moving = true; }
            }
        }
        const auto seconds = (float) n / c.rate;
        for (int l = 0; l < lfoCount; ++l)
            if (c.lfoUsed[l] && c.lfoShared[l])
            {
                const auto* p = c.base + lfoParam (l, 0);
                if (songRuns && (int) p[lfo::mode] == (int) LfoMode::free && p[lfo::sync] > 0.5f && (int) p[lfo::type] < (int) LfoType::chaos1)
                    shared[l].follow (song / divisions[std::clamp ((int) p[lfo::division], 0, 15)].beats);
                shared[l].advance (p, c.lfoTables[l], lfoHz (c, p), seconds, random);
                c.lfoX[l] = shared[l].x(); c.lfoY[l] = shared[l].y();
            }
        song += seconds * c.bpm / 60;
    }

    void publish()
    {
        const Voice* last = nullptr; auto count = 0;
        for (auto& v : voices) if (v.active) { ++count; if (last == nullptr || v.order > last->order) last = &v; }
        const auto set = [] (std::atomic<float>& a, float v) { a.store (v, std::memory_order_relaxed); };
        const auto* p = last != nullptr ? last->values() : context.base;
        for (int o = 0; o < oscCount; ++o) 
        {
            set (display.pos[o], p[oscParam (o, osc::pos)]); if (context.kinds[o] == Kind::wavetable) continue;
            const auto seen = last != nullptr ? last->trace (o) : Trace {}; set (display.head[o], seen.head); for (int k = 0; k < seen.count; ++k) set (display.grain[o][k], seen.grain[k]); display.grains[o].store (seen.count, std::memory_order_relaxed);
        }
        for (int f = 0; f < filterCount; ++f) set (display.cut[f], p[filterParam (f, filter::cut)]);
        for (int e = 0; e < envCount; ++e) set (display.env[e], last != nullptr ? last->envLevel (e) : 0.0f);
        for (int l = 0; l < lfoCount; ++l)
        {
            const auto alive = context.lfoUsed[l] && (context.lfoShared[l] || last != nullptr);
            const auto& s = context.lfoShared[l] || last == nullptr ? shared[l] : last->lfoState (l);
            set (display.lfoPhase[l], alive ? s.position() : -1.0f); set (display.lfoX[l], s.x()); set (display.lfoY[l], s.y());
        }
        display.voices.store (count, std::memory_order_relaxed);
    }

    Context context;
    Voice voices[voiceCount]; LfoState shared[lfoCount]; Random random;
    std::unique_ptr<Cloud[]> ownClouds[oscCount]; std::unique_ptr<Weave[]> ownWeaves[oscCount]; std::atomic<Cloud*> clouds[oscCount] {}; std::atomic<Weave*> weaves[oscCount] {}; std::mutex making;
    Racks racks; const Voice* leader = voices; float live[liveCount] {}, returned[busCount] {};
    float wanted[liveCount] {}, goal[liveCount] {}, volume = 0;
    Key keys[128] {}; int keyCount = 0, lastNote = -1; uint64_t clock = 0, newest = 0;
    double song = 0; bool songRuns = false, pedal = false, swing = false, settled = false, moving = false;
};
}
