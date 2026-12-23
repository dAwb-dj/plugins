#pragma once
#include <atomic>
#include "Random.h"
#include "Score.h"

namespace limaille
{
enum class PlayMode { keys, arp, clip };

/** Entre le clavier et les voix : jeu direct, arpégiateur ou clip. Sans JUCE.

    L'horloge compte en temps. L'hôte la cale à chaque bloc ; à l'arrêt elle avance seule. Tout ce qui est joué par la machine a une fin
    datée, et la moindre rupture (arrêt, départ, saut de boucle, changement de mode) relâche ces notes : aucune ne peut rester bloquée.
    Un pas ne dépend que de son rang : le même morceau rend toujours les mêmes notes, hasard compris.

    Emploi : « follow » au début du bloc, « keyDown / keyUp » pour chaque note reçue, et entre deux notes reçues la boucle
    n = until (reste) ; rendre n échantillons ; advance (n) ; si n < reste, fire. */
class Player
{
public:
    struct Setup { PlayMode mode = PlayMode::keys; int arp = 0, clip = 0, transpose = 0, root = 0, scale = 0; bool operator== (const Setup& o) const { return mode == o.mode && arp == o.arp && clip == o.clip; } };
    struct Take { bool on; int note; float velocity; float at; }; // une note jouée pendant l'enregistrement, position dans le clip

    // Pour l'interface
    std::atomic<int> step { -1 }; std::atomic<float> position { -1 }; std::atomic<bool> recording { false };

    void prepare (double sampleRate) { rate = sampleRate; clear(); beat = 0; playing = false; score = nullptr; arp = nullptr; clip = nullptr; } // la banque précédente peut avoir été libérée
    /** Oublie tout sans rien envoyer : le moteur vient d'être coupé. */
    void clear() { heldCount = soundingCount = 0; for (auto& d : direct) d = -1; pedal = active = false; step = -1; position = -1; }

    template <typename Out> void follow (const Setup& next, const Score* s, double bpm, double ppq, bool hostPlays, Out&& out)
    {
        const auto swapped = ! (next == setup), edited = s != score; const auto wasDirect = through; // retenu : l'ancien clip n'existe peut-être plus
        setup = next; score = s; arp = s != nullptr ? s->arps[(size_t) std::clamp (next.arp, 0, slotsPerBank - 1)].get() : nullptr; clip = s != nullptr ? s->clips[(size_t) std::clamp (next.clip, 0, slotsPerBank - 1)].get() : nullptr;
        perSample = std::clamp (bpm, 20.0, 999.0) / 60 / rate;
        const auto recordNow = recording.load(); const auto turned = recordNow != records; records = recordNow; if (turned) recordStarted = false; through = passes();
        const auto stopped = playing && ! hostPlays, started = ! playing && hostPlays, jumped = playing && hostPlays && std::abs (ppq - beat) > 0.1;
        const auto shift = hostPlays ? ppq - beat : 0.0; if (hostPlays) beat = ppq; playing = hostPlays;
        if (stopped || started || jumped || swapped || turned) silence (out);
        if (stopped && setup.mode != PlayMode::keys) { releaseDirect (out); heldCount = 0; active = false; }
        if (wasDirect && ! passes()) releaseDirect (out);
        if (swapped && passes()) prune (out); // un accord retenu par « Hold » ne ressort pas plus tard
        if (started || jumped) { origin += shift; restart(); }
        else if (swapped || turned) restart();
        else if (edited) { prune (out); seek (std::max (fired, beat - 0.5 * perSample)); }
    }

    template <typename Out> void keyDown (int note, float velocity, Out&& out)
    {
        if (records && setup.mode == PlayMode::clip) { if (! recordStarted) { recordStarted = true; if (! playing) origin = beat; restart(); } take (true, note, velocity); }
        auto any = false; for (int i = 0; i < heldCount; ++i) any |= held[i].down;
        if (! any && ! pedal) heldCount = 0; // le verrou lâche l'ancien accord quand un nouveau commence
        const auto first = heldCount == 0; forget (note); if (heldCount < 64) held[heldCount++] = { note, velocity, true };
        if (passes()) { const auto m = place (note), before = direct[note]; direct[note] = m; if (before >= 0 && before != m && ! used (before)) out (false, before, 0.0f); out (true, m, velocity); return; }
        if (setup.mode == PlayMode::arp && first && arp != nullptr) { if (! gridded()) origin = beat; restart(); }
        if (setup.mode == PlayMode::clip && clip != nullptr)
        {
            if (first) { origin = beat; if (playing && clip->launch > 0) { const auto grid = clip->launch == 1 ? 1.0 : 4.0; origin = grid * std::ceil ((beat - 0.03) / grid); } restart(); }
        }
    }
    template <typename Out> void keyUp (int note, Out&& out)
    {
        if (records && setup.mode == PlayMode::clip) take (false, note, 0);
        if (direct[note] >= 0) { const auto m = direct[note]; direct[note] = -1; if (! used (m)) out (false, m, 0.0f); }
        for (int i = 0; i < heldCount; ++i) if (held[i].note == note) held[i].down = false;
        prune (out);
    }
    /** Pédale : en jeu direct le moteur s'en charge ; ailleurs elle retient les touches. */
    template <typename Out> void setPedal (bool down, Out&& out) { pedal = down; prune (out); }
    template <typename Out> void releaseAll (Out&& out) { silence (out); releaseDirect (out); heldCount = 0; pedal = active = false; }

    /** Échantillons avant le prochain événement, « most » au plus. */
    int until (int most) const
    {
        auto next = 1.0e18; for (int i = 0; i < soundingCount; ++i) next = std::min (next, sounding[i].end); if (runs()) next = std::min (next, onset);
        const auto n = std::ceil ((next - beat) / perSample - 0.5); return n >= most ? most : std::max (0, (int) n);
    }
    void advance (int n) { beat += n * perSample; }
    template <typename Out> void fire (Out&& out)
    {
        const auto now = beat + 0.5 * perSample + 1.0e-9;
        for (int guard = 0; guard < 4096; ++guard)
        {
            // À la même date, une fin passe avant un départ.
            auto first = -1; for (int i = 0; i < soundingCount; ++i) if (sounding[i].end <= now && (first < 0 || sounding[i].end < sounding[first].end)) first = i;
            const auto starts = runs() && onset <= now;
            if (first >= 0 && (! starts || sounding[first].end <= onset + 1.0e-6)) { finish (first, out); continue; }
            if (! starts) break;
            fired = onset + 1.0e-7; if (setup.mode == PlayMode::arp) playStep (out); else playNote (out);
        }
        show();
    }

    /** Valeur imposée à une macro par le clip, ou -1. */
    float macro (int m) const
    {
        if (setup.mode != PlayMode::clip || clip == nullptr || clip->lanes[(size_t) m].empty() || ! runsClip()) return -1;
        const auto x = where(); return x < 0 ? -1.0f : Phrase::at (clip->lanes[(size_t) m], (float) x);
    }
    bool automates() const { return setup.mode == PlayMode::clip && clip != nullptr && runsClip() && clip->moves(); }

    /** Notes enregistrées, lues par l'interface. */
    bool pull (Take& t) { const auto r = readAt.load(); if (r == writeAt.load (std::memory_order_acquire)) return false; t = takes[r % takes.size()]; readAt.store (r + 1, std::memory_order_release); return true; }
    /** Vrai si le clavier va droit aux voix. */
    bool straight() const { return passes(); }
    /** Note jouée en direct par cette touche, transposée et ramenée dans la gamme, ou -1. */
    int placed (int note) const { return direct[note]; }
    int soundingNotes() const { return soundingCount; }

private:
    struct Held { int note; float velocity; bool down; };
    struct Sounding { int note; double end; };

    bool passes() const { return setup.mode == PlayMode::keys || (setup.mode == PlayMode::clip && (records || clip == nullptr || clip->song)); }
    bool gridded() const { return playing && arp != nullptr && arp->grid; }
    bool runsClip() const { return clip != nullptr && (records ? playing || recordStarted : clip->song ? playing : heldCount > 0); }
    bool runs() const { return active && (setup.mode == PlayMode::arp ? heldCount > 0 && arp != nullptr : setup.mode == PlayMode::clip && runsClip()); }
    double start() const { return setup.mode == PlayMode::arp ? gridded() ? 0.0 : origin : onSong() ? 0.0 : origin; }
    /** Vrai si le clip suit la position du morceau, et non le moment où une touche l'a lancé. */
    bool onSong() const { return playing && clip != nullptr && (records || clip->song); }
    int place (int note) const { return std::clamp (inScale (std::clamp (note + setup.transpose, 0, 127), setup.root, setup.scale), 0, 127); }
    bool used (int m) const { for (const auto d : direct) if (d == m) return true; for (int i = 0; i < soundingCount; ++i) if (sounding[i].note == m) return true; return false; }
    void forget (int note) { auto n = 0; for (int i = 0; i < heldCount; ++i) if (held[i].note != note) held[n++] = held[i]; heldCount = n; }
    bool latched() const { return pedal || (setup.mode == PlayMode::arp ? arp != nullptr && arp->latch : setup.mode == PlayMode::clip && clip != nullptr && ! clip->song && clip->latch); }
    template <typename Out> void prune (Out&& out)
    {
        if (latched()) return;
        auto n = 0; for (int i = 0; i < heldCount; ++i) if (held[i].down) held[n++] = held[i];
        const auto ended = n == 0 && heldCount > 0; heldCount = n; if (ended && ! passes()) { silence (out); show(); }
    }
    template <typename Out> void finish (int i, Out&& out) { const auto m = sounding[i].note; sounding[i] = sounding[--soundingCount]; if (! used (m)) out (false, m, 0.0f); }
    template <typename Out> void silence (Out&& out) { while (soundingCount > 0) finish (soundingCount - 1, out); }
    template <typename Out> void releaseDirect (Out&& out) { for (auto& d : direct) if (d >= 0) { const auto m = d; d = -1; if (! used (m)) out (false, m, 0.0f); } }
    template <typename Out> void sound (int note, float velocity, double end, Out&& out, bool tie = false)
    {
        const auto m = place (note); for (int i = 0; i < soundingCount; ++i) if (sounding[i].note == m) { if (tie) { sounding[i].end = end; return; } finish (i, out); break; }
        if (soundingCount == (int) std::size (sounding)) return;
        sounding[soundingCount++] = { m, end }; out (true, m, std::clamp (velocity, 0.01f, 1.0f));
    }

    //==============================================================================
    /** Reprend à la date présente. Une touche posée un peu après un pas le joue encore. */
    void restart() { active = true; const auto late = setup.mode == PlayMode::arp && arp != nullptr ? 0.12 * arp->stepBeats() : 0.03; seek (beat - late); }
    void seek (double from)
    {
        fired = from; const auto base = start();
        if (setup.mode == PlayMode::arp && arp != nullptr)
        {
            const auto length = (double) arp->stepBeats(); rank = (int64_t) std::floor ((from - base) / length) - 1; if (! gridded() && rank < 0) rank = 0; part = 0;
            while (onsetOf (rank) < from - 1.0e-9) { if (++part >= stepOf (rank).ratchet) { part = 0; ++rank; } }
            skipSilent();
        }
        else if (setup.mode == PlayMode::clip && clip != nullptr)
        {
            const auto length = (double) clip->length; const auto x = from - base; rank = clip->loop ? (int64_t) std::floor (x / length) : 0; if (rank < 0 && ! onSong()) rank = 0;
            part = 0; const auto local = x - (double) rank * length; while (part < (int) clip->notes.size() && clip->notes[(size_t) part].start < local - 1.0e-6) ++part;
            wrap();
        }
    }
    const ArpStep& stepOf (int64_t k) const { return arp->steps[(size_t) spot (k)]; }
    int spot (int64_t k) const { const auto n = (int64_t) arp->length; return (int) (((k + arp->offset) % n + n) % n); }
    double onsetOf (int64_t k) const
    { const auto length = (double) arp->stepBeats(), late = (k & 1) != 0 ? arp->swing * 0.5 * length : 0.0; return start() + (double) k * length + late + (double) part * width (k) / stepOf (k).ratchet; }
    /** Durée d'un pas : avec le swing, le pas pair s'allonge et l'impair raccourcit. */
    double width (int64_t k) const { return arp->stepBeats() * ((k & 1) != 0 ? 1 - 0.5 * arp->swing : 1 + 0.5 * arp->swing); }
    void skipSilent() { onset = onsetOf (rank); for (int i = 0; i < stepCount && ! stepOf (rank).on; ++i) { ++rank; part = 0; onset = onsetOf (rank); } }

    static uint32_t dice (int64_t k, uint32_t salt) { auto x = (uint32_t) k * 2654435761u ^ (uint32_t) (k >> 32) * 40503u ^ salt * 668265263u; x ^= x >> 15; x *= 2246822519u; x ^= x >> 13; x *= 3266489917u; return x ^ (x >> 16); }
    static float chanceOf (int64_t k, uint32_t salt) { return (float) (dice (k, salt) >> 8) / 16777216.0f; }

    template <typename Out> void playStep (Out&& out)
    {
        const auto k = rank; const auto& p = stepOf (k); const auto piece = part; const auto span = width (k) / p.ratchet, end = onset + span * std::max (0.03, (double) (arp->gate * p.gate));
        if (++part >= p.ratchet) { part = 0; ++rank; } const auto now = onset; onset = onsetOf (rank); if (! stepOf (rank).on) skipSilent(); pushOn (now);
        step.store (spot (k), std::memory_order_relaxed);
        const auto tie = span < 0.07 && arp->gate * p.gate >= 1; // au triple croche et plus vite, relancer la même note fabriquerait une seconde hauteur, étrangère : on la tient
        if (! p.on || (arp->chance * p.chance < 1 && chanceOf (k, 1) >= arp->chance * p.chance)) return;

        Held low[64]; const auto n = heldCount; std::copy (held, held + n, low); std::sort (low, low + n, [] (const Held& a, const Held& b) { return a.note < b.note; });
        const auto fade = 1 - 0.12f * (float) piece; const auto strength = [&] (const Held& h) { return p.velocity * fade * ((1 - arp->velocity) * 0.8f + arp->velocity * h.velocity); };
        if (p.key > 0) { const auto i = p.key - 1; const auto& h = low[i % n]; sound (h.note + 12 * (i / n) + p.shift, strength (h), end, out, tie); return; }

        // Rang de ce pas parmi ceux qui jouent, compté depuis le début du morceau : aucun état à perdre lors d'un saut.
        const auto size = (int64_t) arp->length, at = k + arp->offset, lap = at >= 0 ? at / size : -((-at + size - 1) / size); auto played = 0, before = 0; for (int i = 0; i < arp->length; ++i) if (const auto& s = arp->steps[(size_t) i]; s.on && s.key == 0) { ++played; before += i < spot (k); }
        auto turn = lap * played + before; turn = turn >= 0 ? turn / arp->repeat : -((-turn + arp->repeat - 1) / arp->repeat);
        const auto total = (int64_t) n * arp->octaves; const auto mod = [] (int64_t a, int64_t b) { return (int) ((a % b + b) % b); };
        const auto note = [&] (int i, const Held* from) { const auto& h = from[i % n]; sound (h.note + 12 * (i / n) + p.shift, strength (h), end, out, tie); };
        const auto bounce = [&] { const auto lap2 = std::max<int64_t> (1, 2 * total - 2); const auto i = mod (turn, lap2); return i < total ? i : (int) lap2 - i; };
        switch (arp->shape)
        {
            case ArpShape::down: note ((int) total - 1 - mod (turn, total), low); break;
            case ArpShape::upDown: note (bounce(), low); break;
            case ArpShape::downUp: note ((int) total - 1 - bounce(), low); break;
            case ArpShape::inward: { const auto i = mod (turn, total); note (i % 2 == 0 ? i / 2 : (int) total - 1 - i / 2, low); break; }
            case ArpShape::outward: { const auto i = (int) total - 1 - mod (turn, total); note (i % 2 == 0 ? i / 2 : (int) total - 1 - i / 2, low); break; }
            case ArpShape::played: note (mod (turn, total), held); break;
            case ArpShape::random: note ((int) (dice (turn, 2u) % (uint32_t) total), low); break;
            case ArpShape::chord: { const auto o = mod (turn, arp->octaves); for (int i = 0; i < n; ++i) note (o * n + i, low); break; }
            case ArpShape::up: case ArpShape::count: note (mod (turn, total), low); break;
        }
    }
    /** Le temps d'un départ avance toujours, même si un motif modifié en route donnait une date passée. */
    void pushOn (double now) { if (onset <= now) onset = now + 1.0e-4; }

    void wrap()
    {
        // Saute les notes placées après la fin du clip, et passe au tour suivant.
        const auto& v = clip->notes; while (part < (int) v.size() && v[(size_t) part].start >= clip->length - 1.0e-6f) ++part;
        if (part >= (int) v.size()) { if (v.empty() || v.front().start >= clip->length - 1.0e-6f || ! clip->loop) { onset = 1.0e18; return; } ++rank; part = 0; }
        onset = start() + (double) rank * clip->length + v[(size_t) part].start;
    }
    template <typename Out> void playNote (Out&& out)
    {
        const auto n = clip->notes[(size_t) part]; const auto from = start() + (double) rank * clip->length; const auto end = from + std::min (n.start + n.length, clip->length); const auto launched = ! records && ! clip->song && heldCount > 0;
        ++part; wrap(); const auto& key = held[std::max (0, heldCount - 1)];
        sound (n.note + (launched ? key.note - 60 : 0), launched ? n.velocity * std::min (1.0f, 0.25f + key.velocity) : n.velocity, std::max (end, beat + 2 * perSample), out);
    }
    /** Position dans le clip, -1 hors de lui. */
    double where() const { const auto x = beat - start(); if (! runsClip() || (x < 0 && ! onSong())) return -1; if (clip->loop) return x - clip->length * std::floor (x / clip->length); return x < 0 || x > clip->length ? -1.0 : x; }
    void take (bool on, int note, float velocity)
    { const auto x = where(); if (x < 0) return; const auto w = writeAt.load(); if (w - readAt.load (std::memory_order_acquire) >= takes.size()) return; takes[w % takes.size()] = { on, note, velocity, (float) x }; writeAt.store (w + 1, std::memory_order_release); }

public:
    /** Rafraîchit ce que l'interface affiche ; une fois par bloc suffit. */
    void show() { if (! (setup.mode == PlayMode::arp && runs())) step.store (-1, std::memory_order_relaxed); position.store (setup.mode == PlayMode::clip && clip != nullptr ? (float) where() : -1.0f, std::memory_order_relaxed); }

private:
    Setup setup; const Score* score = nullptr; const Arp* arp = nullptr; const Phrase* clip = nullptr;
    double rate = 48000, beat = 0, perSample = 2.0 / 48000, origin = 0, onset = 1.0e18, fired = 0; int64_t rank = 0; int part = 0;
    Held held[64] {}; int heldCount = 0; Sounding sounding[64] {}; int soundingCount = 0; int direct[128];
    bool playing = false, active = false, pedal = false, records = false, recordStarted = false, through = true;
    std::array<Take, 512> takes {}; std::atomic<uint32_t> writeAt { 0 }, readAt { 0 };
};
}
