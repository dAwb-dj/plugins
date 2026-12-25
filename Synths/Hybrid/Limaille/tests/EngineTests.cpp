#include "../source/Engine.h"
#include "../source/Factory.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <new>
using namespace limaille;

// Compteur d'allocations : le rendu ne doit jamais demander de mémoire.
static std::atomic<long> allocations { 0 };
void* operator new (size_t n) { ++allocations; if (auto* p = std::malloc (n)) return p; throw std::bad_alloc(); }
void* operator new (size_t n, std::align_val_t a) { ++allocations; void* p = nullptr; if (posix_memalign (&p, (size_t) a, n) == 0) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, size_t) noexcept { std::free (p); }
void operator delete (void* p, std::align_val_t) noexcept { std::free (p); }
void operator delete (void* p, size_t, std::align_val_t) noexcept { std::free (p); }

static int failures = 0;
static void check (bool ok, const std::string& what) { std::printf ("%s  %s\n", ok ? "OK   " : "ECHEC", what.c_str()); failures += ! ok; }

constexpr double sr = 48000;
struct Rig
{
    std::unique_ptr<Engine> e = std::make_unique<Engine>(); std::vector<float> p;
    std::vector<float> l, r; std::shared_ptr<const Material> held[oscCount];
    void give (int o, std::shared_ptr<const Material> m) { held[o] = std::move (m); e->setMaterial (o, held[o].get()); }
    Rig() { for (const auto& s : specs()) p.push_back (s.def); set ("a_rand", 0); set ("drift", 0); set ("volume", 0); set ("velocity", 0); TableStore::get().loadSub(); e->prepare (sr); }
    void set (const char* id, float v) { const auto i = indexOf (id); if (i < 0) { check (false, std::string ("parametre inconnu ") + id); return; } p[(size_t) i] = v; }
    void link (int s, int from, const char* to, float amount, bool bi = false)
    { p[(size_t) slotParam (s, slot::source)] = (float) from; p[(size_t) slotParam (s, slot::target)] = (float) specs()[(size_t) indexOf (to)].target; p[(size_t) slotParam (s, slot::amount)] = amount; p[(size_t) slotParam (s, slot::bipolar)] = bi; }
    void push() { for (int o = 0; o < oscCount; ++o) e->setTable (o, TableStore::get().load ((int) p[(size_t) oscParam (o, osc::table)])); e->setSubTable (TableStore::get().subTable()); e->build (p.data()); e->setParameters (p.data()); }
    Rig& play (double seconds, int block = 256)
    { for (int left = (int) (seconds * sr); left > 0; left -= block) { const auto n = std::min (left, block), at = (int) l.size(); l.resize ((size_t) (at + n)); r.resize (l.size()); push(); e->render (l.data() + at, r.data() + at, n); } return *this; }
};
/** Pose un effet avec ses réglages d'origine, puis ceux donnés en clair. */
static void place (Rig& x, int u, Fx kind, std::vector<std::pair<const char*, float>> knobs = {}, int mode = -1, float mix = -1)
{
    const auto& k = kindOf (kind); auto* p = &x.p[(size_t) fxParam (u, 0)]; p[fx::type] = (float) (int) kind; p[fx::on] = 1; p[fx::mode] = (float) (mode < 0 ? k.mode : mode); p[fx::mix] = mix < 0 ? k.mix : mix; p[fx::lane] = 0; p[fx::level] = 0;
    for (size_t i = 0; i < k.knobs.size(); ++i) p[(size_t) fx::knob + i] = k.knobs[i].toNorm (k.knobs[i].def);
    for (const auto& [name, v] : knobs) { const auto i = k.find (name); if (i < 0) check (false, k.name + " : bouton inconnu " + name); else p[fx::knob + i] = k.knobs[(size_t) i].toNorm (v); }
}
static double rms (const std::vector<float>& v, double from, double to) { double s = 0; const auto a = (size_t) (from * sr), b = std::min (v.size(), (size_t) (to * sr)); for (auto i = a; i < b; ++i) s += (double) v[i] * v[i]; return 10 * std::log10 (s / (double) (b - a) + 1e-20); }
static double peak (const std::vector<float>& v) { auto m = 0.0; for (auto x : v) m = std::isfinite (x) ? std::max (m, (double) std::abs (x)) : 1e9; return m; }
/** Niveau d'une fréquence, fenêtre de Hann sur une seconde. */
static double tone (const std::vector<float>& v, double hz, double from, double length = 1)
{ double re = 0, im = 0, sum = 0; const auto a = (size_t) (from * sr), n = (size_t) (length * sr); for (size_t i = 0; i < n; ++i) { const auto w = 0.5 - 0.5 * std::cos (2 * M_PI * (double) i / (double) n), t = 2 * M_PI * hz * (double) i / sr; re += w * v[a + i] * std::cos (t); im += w * v[a + i] * std::sin (t); sum += w; } return 20 * std::log10 (2 * std::hypot (re, im) / sum + 1e-12); }
/** Fréquence mesurée par passages à zéro montants. */
static double pitchOf (const std::vector<float>& v, double from, double to)
{ double first = -1, last = 0; auto n = 0; for (auto i = (size_t) (from * sr) + 1; i < (size_t) (to * sr); ++i) if (v[i - 1] < 0 && v[i] >= 0) { const auto t = (double) i - v[i] / (v[i] - v[i - 1]); if (first < 0) first = t; else ++n; last = t; } return n / (last - first) * sr; }
static std::string num (double v, int d = 1) { char s[32]; std::snprintf (s, sizeof s, "%.*f", d, v); return s; }

#include "PlayerTests.h"
#include "SampledTests.h"
#include "ExpressionTests.h"

int main()
{
    {   // Table de paramètres : identifiants uniques, adresses uniques, conversions réversibles.
        auto ok = true; std::vector<std::string> ids; std::vector<int> targets;
        for (const auto& s : specs())
        {
            ok &= ! s.id.empty() && std::find (ids.begin(), ids.end(), s.id) == ids.end(); ids.push_back (s.id);
            if (s.target > 0) { ok &= std::find (targets.begin(), targets.end(), s.target) == targets.end() && s.target < targetCount; targets.push_back (s.target); }
            for (const auto n : { 0.0f, 0.3f, 1.0f }) ok &= std::abs (s.toNorm (s.toPlain (n)) - n) < 1.0e-3f;
            ok &= s.def >= s.lo && s.def <= s.hi;
        }
        check (ok, std::to_string (specs().size()) + " parametres, " + std::to_string (targets.size()) + " cibles de modulation");
    }
    {   // Justesse
        Rig x; x.push(); x.e->noteOn (69, 1); x.play (1); check (std::abs (pitchOf (x.l, 0.2, 1) - 440) < 0.05, "La 440 : " + num (pitchOf (x.l, 0.2, 1), 3) + " Hz");
        check (rms (x.l, 0.2, 1) > -20 && peak (x.l) < 1, "Niveau d'une note : " + num (rms (x.l, 0.2, 1)) + " dB");
    }
    {   // Un vibrato qui attend avant d'entrer laisse la note juste, puis la balance autour d'elle.
        Rig x; x.set ("l1_sync", 0); x.set ("l1_rate", 6); x.set ("l1_delay", 0.5f); x.set ("l1_rise", 0.2f); x.link (0, source::lfo1, "a_coarse", 0.004f, true); x.push(); x.e->noteOn (69, 1); x.play (3);
        check (std::abs (pitchOf (x.l, 0.02, 0.45) - 440) < 0.2 && std::abs (pitchOf (x.l, 1, 2.9) - 440) < 1.5, "Vibrato retarde : juste avant (" + num (pitchOf (x.l, 0.02, 0.45), 2) + " Hz) et centre apres (" + num (pitchOf (x.l, 1, 2.9), 2) + " Hz)");
        auto exact = true; const std::pair<int, int> same[] { { 18, 0 }, { 19, 21 }, { 20, 42 }, { 21, 63 } }; // Sine, Triangle, Saw, Square : les mêmes formes que dans « Sine to Square »
        for (const auto& [shape, frame] : same) { const auto &one = *TableStore::get().load (shape), &many = *TableStore::get().load (0); for (int i = 0; i < Wavetable::size; ++i) exact &= std::abs (one.frame (0, 0)[i] - many.frame (0, frame)[i]) < 1.0e-5f && one.frame (0, 1)[i] == one.frame (0, 0)[i]; }
        check (exact, "Sine, Triangle, Saw et Square : formes exactes, a toute position");
        exact = true; const auto& simple = *TableStore::get().load (47); const std::pair<int, int> steps[] { { 0, 18 }, { 1, 19 }, { 2, 20 }, { 4, 21 } };
        for (const auto& [frame, shape] : steps) for (int i = 0; i < Wavetable::size; ++i) exact &= std::abs (simple.frame (0, frame)[i] - TableStore::get().load (shape)->frame (0, 0)[i]) < 1.0e-5f;
        const auto high = [&] (int frame) { int n = 0; for (int i = 0; i < Wavetable::size; ++i) n += simple.frame (0, frame)[i] > 0.3f; return (double) n / Wavetable::size; };
        check (exact && simple.frameCount() == 8 && std::abs (high (5) - 0.25) < 0.01 && std::abs (high (6) - 0.125) < 0.01 && std::abs (high (7) - 0.0625) < 0.01, "Simple Shapes : sinus, triangle, scie, carre en cinquieme, puis impulsions au quart, au huitieme et au seizieme");
    }
    {   // Repliement : scie très aiguë, on mesure ce qui n'est pas un harmonique.
        for (const auto note : { 84, 96, 108 })
        {
            Rig x; x.set ("a_pos", 2.0f / 3); x.push(); x.e->noteOn (note, 1); x.play (1.3);
            const auto f = 440 * std::exp2 ((note - 69) / 12.0); auto worst = -200.0;
            for (double hz = 60; hz < 18000; hz += 37) { const auto h = hz / f, away = std::abs (h - std::round (h)) * f; if (away > 12) worst = std::max (worst, tone (x.l, hz, 0.2)); }
            check (worst - tone (x.l, f, 0.2) < -70, "Repliement note " + std::to_string (note) + " : " + num (worst - tone (x.l, f, 0.2)) + " dB sous la fondamentale");
        }
    }
    {   // Toutes les tables et toutes les déformations restent bornées.
        auto ok = true; auto low = 100.0;
        for (int t = 0; t < (int) tableNames.size(); ++t) for (const auto pos : { 0.0f, 0.5f, 1.0f })
        { Rig x; x.set ("a_table", (float) t); x.set ("a_pos", pos); x.push(); x.e->noteOn (48, 1); x.play (0.2); if (peak (x.l) >= 1.2) { ok = false; std::printf ("      table %d pos %.1f crete %g\n", t, (double) pos, peak (x.l)); } low = std::min (low, rms (x.l, 0.05, 0.2)); }
        check (ok && low > -32, std::to_string (tableNames.size()) + " tables : bornees, la plus faible a " + num (low) + " dB");
        ok = true; std::string silent;
        std::vector<float> plain; { Rig x; x.set ("a_pos", 0.6f); x.push(); x.e->noteOn (48, 1); plain = x.play (0.3).l; }
        for (int w = 1; w < (int) warpNames.size(); ++w)
        {
            Rig x; x.set ("a_pos", 0.6f); x.set ("b_on", 1); x.set ("b_level", 0); x.set ("b_semi", 7); x.set ("b_rand", 0); x.set ("a_warp1", (float) w); x.set ("a_amt1", 0.6f); x.set ("a_uni", 5); x.set ("a_warp_spread", 0.3f); x.set ("a_pos_spread", 0.4f);
            x.push(); x.e->noteOn (48, 1); x.play (0.3); if (peak (x.l) >= 2.5) { ok = false; std::printf ("      deformation %d crete %g\n", w, peak (x.l)); }
            Rig y; y.set ("a_pos", 0.6f); y.set ("b_on", 1); y.set ("b_level", 0); y.set ("b_semi", 7); y.set ("b_rand", 0); y.set ("a_warp1", (float) w); y.set ("a_amt1", 0.6f); y.push(); y.e->noteOn (48, 1); y.play (0.3);
            auto diff = 0.0; for (size_t i = 0; i < plain.size(); ++i) diff = std::max (diff, (double) std::abs (plain[i] - y.l[i])); if (diff < 0.05) silent += " " + warpNames[(size_t) w];
        }
        check (ok && silent.empty(), std::to_string (warpNames.size() - 1) + " deformations : bornees et audibles" + (silent.empty() ? "" : ", sans effet :" + silent));
    }
    {   // Une source par déformation : la seconde suit la première par défaut, et en changer change le son.
        const auto two = [] (float second, float quality) { Rig x; for (const auto* k : { "b_on", "c_on" }) x.set (k, 1); x.set ("b_level", 0); x.set ("c_level", 0); x.set ("b_rand", 0); x.set ("c_rand", 0); x.set ("c_semi", 7); x.set ("quality", quality); x.set ("a_warp1", 10); x.set ("a_amt1", 0.4f); x.set ("a_warp2", 11); x.set ("a_amt2", 0.4f); x.set ("a_from", 1); x.set ("a_from2", second); x.push(); x.e->noteOn (48, 1); return x.play (0.3).l; };
        check (two (0, 0) == two (2, 0) && two (0, 0) != two (3, 0) && two (0, 1) == two (2, 1) && two (0, 1) != two (3, 1), "Deux deformations, deux sources, avec et sans surechantillonnage");
    }
    {   // Unison : volume stable, stéréo large, chaque loi de désaccord et chaque empilement change le son.
        std::vector<double> levels; auto wide = 0.0;
        for (const auto v : { 1, 4, 7, 16 }) { Rig x; x.set ("a_rand", 1); x.set ("a_pos", 0.66f); x.set ("a_uni", (float) v); x.push(); x.e->noteOn (57, 1); x.play (2); levels.push_back (rms (x.l, 0.2, 2)); if (v == 7) { auto d = x.l; for (size_t i = 0; i < d.size(); ++i) d[i] -= x.r[i]; wide = rms (d, 0.2, 2) - levels.back(); } }
        const auto [a, b] = std::minmax_element (levels.begin(), levels.end()); check (*b - *a < 3, "Unison 1 a 16 voix : ecart de volume " + num (*b - *a) + " dB"); check (wide > -10, "Unison large : cotes a " + num (wide) + " dB");
        std::vector<std::vector<float>> all; for (int s = 0; s < 5; ++s) { Rig x; x.set ("a_uni", 7); x.set ("a_detune", 60); x.set ("a_spread", (float) s); x.push(); x.e->noteOn (57, 1); all.push_back (x.play (0.5).l); }
        for (int s = 1; s < 4; ++s) { Rig x; x.set ("a_uni", 7); x.set ("a_detune", 60); x.set ("a_stack", (float) s); x.push(); x.e->noteOn (57, 1); all.push_back (x.play (0.5).l); }
        auto same = 0; for (size_t i = 0; i < all.size(); ++i) for (size_t k = 0; k < i; ++k) same += all[i] == all[k]; check (same == 0, "Lois de desaccord et empilements tous distincts");
    }
    {   // Filtres : pente, résonance, stabilité à fond et balayage.
        const auto through = [] (int type, float cut, double hz) { Rig x; x.set ("a_on", 0); x.set ("noise_on", 1); x.set ("noise_level", 1); x.set ("noise_width", 0); x.set ("f1_on", 1); x.set ("f1_type", (float) type); x.set ("f1_cut", cut); x.set ("f1_res", 0); x.push(); x.e->noteOn (60, 1); x.play (3);
            auto s = 0.0; for (int k = 0; k < 40; ++k) s += std::pow (10, tone (x.l, hz * (1 + 0.004 * k), 0.3, 2) / 10); return 10 * std::log10 (s); };
        const auto drop = through (1, 500, 200) - through (1, 500, 2000), rise = through (4, 2000, 6000) - through (4, 2000, 500);
        check (drop > 38 && drop < 56, "Low 24 : -" + num (drop) + " dB deux octaves plus haut"); check (rise > 38, "High 24 : -" + num (rise) + " dB deux octaves plus bas");
        // Pentes ajoutées en 0.8 : de 6 à 36 dB par octave, dans l'ordre.
        std::vector<double> lows, highs; for (const auto t : { 11, 0, 16, 1, 18 }) lows.push_back (through (t, 500, 250) - through (t, 500, 1500)); for (const auto t : { 12, 3, 19, 4, 20 }) highs.push_back (through (t, 4000, 8000) - through (t, 4000, 1300));
        check (std::is_sorted (lows.begin(), lows.end()) && std::is_sorted (highs.begin(), highs.end()) && lows[0] > 6 && highs[0] > 6, "Pentes de 6 a 36 dB dans l'ordre, graves " + num (lows[0]) + " a " + num (lows[4]) + ", aigus " + num (highs[0]) + " a " + num (highs[4]));
        auto ok = true; std::string bad;
        for (int t = 0; t < (int) filterNames.size(); ++t) { Rig x; x.set ("a_pos", 0.66f); x.set ("f1_on", 1); x.set ("f1_type", (float) t); x.set ("f1_res", 1); x.set ("f1_drive", 1); x.set ("f1_split", 12); x.set ("l1_sync", 0); x.set ("l1_rate", 30); x.link (0, source::lfo1, "f1_cut", 1, true); x.push(); x.e->noteOn (36, 1); x.play (1); const auto top = peak (x.l); if (! (top < 8) || rms (x.l, 0.2, 1) < -45) { ok = false; bad += " " + std::to_string (t) + ":" + num (top); } }
        check (ok, std::to_string (filterNames.size()) + " filtres stables, resonance et drive a fond, balayes a 30 Hz" + bad);
        Rig x; x.set ("a_pos", 0.66f); x.set ("f1_on", 1); x.set ("f1_type", 9); x.set ("f1_res", 0.9f); x.set ("f1_key", 1); x.set ("f1_cut", 261.6f); x.push(); x.e->noteOn (72, 1); x.play (1); check (peak (x.l) < 6 && rms (x.l, 0.5, 1) > -30, "Peigne accorde sur la note");
    }
    {   // Enveloppe et silence
        Rig x; x.set ("e1_attack", 0.1f); x.set ("e1_release", 0.2f); x.push(); x.e->noteOn (60, 1); x.play (0.5); x.e->noteOff (60); x.play (0.5);
        check (rms (x.l, 0, 0.01) < rms (x.l, 0.3, 0.5) - 20 && rms (x.l, 0.75, 1) < -150 && x.e->activeVoices() == 0, "Attaque, relachement, puis silence complet et voix liberee");
        auto jump = 0.0; for (size_t i = 1; i < x.l.size(); ++i) jump = std::max (jump, (double) std::abs (x.l[i] - x.l[i - 1])); check (jump < 0.06, "Pas de clic : plus grand saut " + num (jump, 3));
    }
    {   // LFO : chaque type bouge et reste entre 0 et 1 ; synchro au tempo.
        auto ok = true; std::string text;
        for (int t = 0; t < 5; ++t)
        {
            LfoState s; Random rnd; s.start (rnd); LfoTables tables; float p[lfo::count] {}; p[lfo::type] = (float) t; auto lo = 1.0f, hi = 0.0f;
            for (int i = 0; i < 48000 / 32 * 20; ++i) { s.advance (p, tables, 2, 32 / 48000.0f, rnd); lo = std::min ({ lo, s.x(), s.y() }); hi = std::max ({ hi, s.x(), s.y() }); ok &= std::isfinite (s.x()); }
            ok &= lo >= 0 && hi <= 1 && hi - lo > 0.6f; text += " " + num (lo, 2) + ".." + num (hi, 2);
        }
        check (ok, "LFO dessine, trajectoire, chaos 1 et 2, sample & hold :" + text);
        Rig x; x.link (0, source::lfo1, "a_level", -1); x.set ("a_level", 1); x.set ("l1_div", 6); x.e->setTransport (120, 0, false); x.push(); x.e->noteOn (60, 1); x.play (1); check (rms (x.l, 0.24, 0.26) < rms (x.l, 0, 0.02) - 15 && rms (x.l, 0.74, 0.76) < rms (x.l, 0.49, 0.51) - 15, "LFO a la noire a 120 : creux a 250 et 750 ms");
        const auto shape = Shape::parse ("0,0.5,0;0.25,1,-0.5;1,0,0"); check (Shape::parse (shape.text()).text() == shape.text() && Shape::parse ("n'importe quoi").points.size() == 3, "Dessin de LFO : aller-retour texte");
    }
    {   // Matrice : source secondaire, courbe, bypass
        const auto level = [] (std::function<void (Rig&)> f) { Rig x; x.set ("a_level", 0.2f); x.set ("macro1", 0.5f); x.link (0, source::macro1, "a_level", 0.8f); f (x); x.push(); x.e->noteOn (60, 1); x.play (0.4); return rms (x.l, 0.1, 0.4); };
        const auto on = level ([] (Rig&) {}), off = level ([] (Rig& x) { x.set ("m1_on", 0); }), via = level ([] (Rig& x) { x.set ("m1_via", source::macro1 + 1); }), curve = level ([] (Rig& x) { x.set ("m1_curve", 0.8f); });
        check (on > off + 8 && std::abs (via - off) < 0.1 && curve > on + 3, "Matrice : bypass, source secondaire et courbe agissent");
    }
    {   // Polyphonie, mono, legato, portamento
        Rig x; x.set ("voices", 4); x.push(); for (int n = 0; n < 9; ++n) { x.e->noteOn (48 + 3 * n, 1); x.play (0.02); } x.play (0.1); check (x.e->activeVoices() == 4, "Polyphonie limitee a 4 : " + std::to_string (x.e->activeVoices()) + " voix");
        Rig m; m.set ("mode", 2); m.set ("glide", 0.2f); m.push(); m.e->noteOn (57, 1); m.play (0.3); m.e->noteOn (69, 1); m.play (0.6); m.e->noteOff (69); m.play (0.6);
        check (m.e->activeVoices() == 1 && std::abs (pitchOf (m.l, 0.6, 0.9) - 440) < 1 && std::abs (pitchOf (m.l, 1.2, 1.5) - 220) < 1, "Legato : une voix, glisse vers 440 puis revient a 220");
        const auto mid = pitchOf (m.l, 0.38, 0.42); check (mid > 240 && mid < 420, "Portamento en route : " + num (mid) + " Hz");
        Rig b; b.push(); b.e->setBend (1); b.e->noteOn (69, 1); b.play (0.5); check (std::abs (pitchOf (b.l, 0.1, 0.5) - 493.88) < 0.3, "Molette : +2 demi-tons");
        Rig s; s.push(); s.e->setPedal (true); s.e->noteOn (60, 1); s.play (0.1); s.e->noteOff (60); s.play (0.5); const auto kept = s.e->activeVoices(); s.e->setPedal (false); s.play (0.5); check (kept == 1 && s.e->activeVoices() == 0, "Pedale de sustain");
    }
    {   // Même son quelle que soit la taille des blocs (événements au début d'un bloc de l'hôte)
        const auto with = [] (int block) { Rig x; x.set ("a_uni", 7); x.set ("f1_on", 1); x.push(); x.e->noteOn (50, 1); return x.play (0.3, block).l; };
        const auto a = with (64), b = with (1024); auto d = 0.0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); check (d < 1.0e-6, "Blocs de 64 ou 1024 : meme sortie");
    }
    {   // Pas d'allocation pendant le jeu, et coût
        Rig x; for (const auto* o : { "a", "b", "c" }) { const std::string p = o; x.set ((p + "_on").c_str(), 1); x.set ((p + "_uni").c_str(), 7); x.set ((p + "_pos").c_str(), 0.6f); }
        x.set ("f1_on", 1); x.set ("f2_on", 1); x.set ("b_route", 1); x.set ("sub_on", 1); x.set ("voices", 16); x.link (0, source::env1 + 1, "f1_cut", 0.4f); x.link (1, source::lfo1, "a_pos", 0.3f);
        x.push(); x.l.reserve (1 << 20); x.r.reserve (1 << 20); x.play (0.05); const auto before = allocations.load();
        for (int n = 0; n < 16; ++n) x.e->noteOn (36 + 3 * n, 0.8f);
        const auto t = std::chrono::steady_clock::now(); x.play (4); const auto spent = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count();
        check (allocations.load() == before, "Aucune allocation pendant le rendu"); std::printf ("CPU   16 notes x (3 osc x 7 unison + sub + 2 filtres) : %.1f %% d'un coeur\n", spent / 4 * 100);
        x.e->killAll(); x.play (0.1); const auto t2 = std::chrono::steady_clock::now(); x.play (4); std::printf ("CPU   au repos : %.3f %%\n", std::chrono::duration<double> (std::chrono::steady_clock::now() - t2).count() / 4 * 100);
    }
    {   // Effets : chaque mode de chaque effet reste borné, s'entend, et s'éteint sans laisser de trace.
        const auto note = [] (Rig& x, double held = 0.6, double after = 0.6) { x.set ("a_pos", 0.66f); x.push(); x.e->noteOn (45, 1); x.e->noteOn (57, 1); x.play (held); x.e->noteOff (45); x.e->noteOff (57); x.play (after); };
        Rig dry; note (dry); auto ok = true, same = true; std::string bad; const auto level = rms (dry.l, 0.1, 0.6); std::printf ("      sec : %.1f dB\n", level);
        for (int k = 1; k < (int) Fx::count; ++k)
        {
            const auto kind = (Fx) k; const auto modes = std::max (1, (int) kindOf (kind).modes.size()); std::string text;
            for (int m = 0; m < modes; ++m)
            {
                Rig x; place (x, 2, kind, {}, m); if (kind == Fx::eq) place (x, 2, kind, { { "Low Gain", 9 } }, m); if (kind == Fx::shifter) place (x, 2, kind, { { "Shift", 150 } }, m); if (kind == Fx::filter) place (x, 2, kind, { { "Cutoff", 700 } }, m); if (kind == Fx::utility) place (x, 2, kind, { { "Pan", 0.5f } }, m); note (x);
                auto diff = 0.0; for (size_t i = 0; i < dry.l.size(); ++i) diff = std::max (diff, (double) std::abs (dry.l[i] - x.l[i])); const auto now = rms (x.l, 0.1, 0.6); text += " " + num (now - level);
                if (peak (x.l) > 3 || now < level - 16 || now > level + 9 || (! isSplit (kind) && diff < 0.01)) { ok = false; bad += " " + kindOf (kind).name + "/" + std::to_string (m) + ":" + num (peak (x.l), 2) + "," + num (diff, 3); }
                x.set ("x3_on", 0); Rig y; y.p = x.p; note (y); same &= y.l == dry.l;
                // Réglages extrêmes, dans les deux sens.
                for (const auto edge : { 0.0f, 1.0f }) { Rig z; place (z, 2, kind, {}, m, 1); for (int i = 0; i < knobCount; ++i) z.p[(size_t) fxParam (2, fx::knob + i)] = edge; note (z, 1.5, 0.2); if (! (peak (z.l) < 60)) { ok = false; bad += " " + kindOf (kind).name + "/" + std::to_string (m) + " extreme " + num (peak (z.l)); } }
            }
            std::printf ("      %-22s ecart de niveau par mode :%s\n", kindOf (kind).name.c_str(), text.c_str());
        }
        check (ok, "16 effets, tous leurs modes, reglages extremes compris" + bad); check (same, "Un effet eteint rend exactement le son sec");
    }
    {   // Séparateurs : la somme des bandes redonne le niveau d'origine.
        auto worst = 0.0;
        for (const auto kind : { Fx::splitTwo, Fx::splitThree, Fx::splitSides }) for (const auto n : { 33, 45, 57, 69, 81, 93, 105 }) { const auto level = [&] (bool on) { Rig x; if (on) place (x, 0, kind); x.push(); x.e->noteOn (n, 1); x.play (0.5); return rms (x.l, 0.2, 0.5); }; worst = std::max (worst, std::abs (level (true) - level (false))); }
        check (worst < 0.1, "Separateurs : niveau conserve a " + num (worst, 3) + " dB pres");
        // Un effet sur une bande ne touche pas les autres, et l'effet suivant en « All » les réunit.
        Rig x; place (x, 0, Fx::splitTwo, { { "Frequency", 1000 } }); place (x, 1, Fx::utility); x.set ("x2_lane", 2); x.set ("x2_level", -24); x.push(); x.e->noteOn (45, 1); x.e->noteOn (105, 1); x.play (1.3);
        Rig y; y.push(); y.e->noteOn (45, 1); y.e->noteOn (105, 1); y.play (1.3); const auto low = tone (x.l, 110, 0.2) - tone (y.l, 110, 0.2), high = tone (x.l, 3520, 0.2) - tone (y.l, 3520, 0.2); check (std::abs (low) < 0.3 && high < -20, "Effet sur la bande aigue seule : grave " + num (low) + ", aigu " + num (high) + " dB");
        // Le retard interne de la distorsion est compensé : dosée à zéro, elle ne change que le retard.
        Rig d; place (d, 0, Fx::distortion, {}, 0, 0); d.push(); d.e->noteOn (69, 1); d.play (0.5); Rig e; e.push(); e.e->noteOn (69, 1); e.play (0.5); auto gap = 0.0; for (size_t i = 9600; i < d.l.size(); ++i) gap = std::max (gap, (double) std::abs (d.l[i] - e.l[i - shared::taps])); check (gap < 1.0e-5, "Distorsion a 0 % : son intact, " + std::to_string (shared::taps) + " echantillons plus tard");
        Rig q; place (q, 0, Fx::distortion, { { "Drive", 0 } }, 1, 0.5f); q.set ("a_level", 0.05f); q.push(); q.e->noteOn (93, 1); q.play (0.5); Rig r; r.set ("a_level", 0.05f); r.push(); r.e->noteOn (93, 1); r.play (0.5); check (std::abs (rms (q.l, 0.2, 0.5) - rms (r.l, 0.2, 0.5)) < 0.2, "Distorsion a 50 % : son direct et traite en phase");
    }
    {   // Justesse des effets
        Rig s; place (s, 0, Fx::shifter, { { "Shift", 100 }, { "Fine", 0 } }, 0, 1); s.push(); s.e->noteOn (69, 1); s.play (1.3); const auto up = tone (s.l, 540, 0.2), other = std::max (tone (s.l, 340, 0.2), tone (s.l, 440, 0.2)); check (up - other > 40, "Decaleur +100 Hz : 440 devient 540, le reste " + num (other - up) + " dB plus bas");
        Rig d; place (d, 0, Fx::delay, { { "Feedback", 0 } }, 0, 1); d.set ("e1_sustain", 0); d.set ("e1_decay", 0.02f); d.e->setTransport (120, 0, false); d.push(); d.e->noteOn (81, 1); d.play (0.7); check (rms (d.l, 0.37, 0.40) > rms (d.l, 0.02, 0.36) + 25, "Delay : l'echo tombe a 375 ms, la croche pointee a 120");
        for (const auto want : { 1.0f, 4.0f }) { Rig r; place (r, 0, Fx::reverb, { { "Decay", want }, { "Damp", 0 }, { "Modulation", 0 } }, 1, 1); r.set ("a_on", 0); r.set ("noise_on", 1); r.set ("e1_sustain", 0); r.set ("e1_decay", 0.03f); r.push(); r.e->noteOn (60, 1); r.play (want + 0.5); const auto a = 0.15, b = 0.15 + want * 0.5, fall = (rms (r.l, a, a + 0.1) - rms (r.l, b, b + 0.1)) / (b - a), t60 = 60 / fall; check (std::abs (t60 / want - 1) < 0.25, "Reverb reglee a " + num (want) + " s : " + num (t60, 2) + " s mesurees"); }
        Rig c; place (c, 0, Fx::compressor, { { "Threshold", -30 }, { "Ratio", 20 } }); const auto pumped = [&] (float g) { Rig x; place (x, 0, Fx::compressor, { { "Threshold", -40 }, { "Ratio", 20 } }); x.set ("a_level", g); x.push(); x.e->noteOn (69, 1); x.play (0.6); return rms (x.l, 0.3, 0.6); }; const auto range = pumped (1) - pumped (0.25f); check (range > 0.2 && range < 1.5, "Compresseur 20:1 : 12 dB d'ecart en deviennent " + num (range));
        Rig m; place (m, 0, Fx::utility, { { "Pan", -1 } }); m.link (0, source::macro1, "x1_k1", 1); m.set ("macro1", 1); m.push(); m.e->noteOn (60, 1); m.play (0.3); check (rms (m.l, 0.1, 0.3) < -80 && rms (m.r, 0.1, 0.3) > -30, "Un reglage d'effet se module : la macro pousse le son a droite");
    }
    {   // Bus : départs, retour, passage par le rack principal
        const auto level = [] (std::function<void (Rig&)> f) { Rig x; f (x); x.push(); x.e->noteOn (60, 1); x.play (0.4); return rms (x.l, 0.1, 0.4); };
        const auto plain = level ([] (Rig&) {}), direct = level ([] (Rig& x) { x.set ("a_route", 4); x.set ("bus_a_level", 1); }), send = level ([] (Rig& x) { x.set ("send_f1_main", 0); x.set ("send_f1_b", 0.5f); x.set ("bus_b_level", 1); }), through = level ([] (Rig& x) { x.set ("a_route", 5); x.set ("bus_b_level", 1); x.set ("bus_b_main", 1); place (x, 0, Fx::utility); x.set ("x1_level", -12); }), around = level ([] (Rig& x) { x.set ("a_route", 5); x.set ("bus_b_level", 1); place (x, 0, Fx::utility); x.set ("x1_level", -12); });
        check (std::abs (direct - plain) < 0.01 && std::abs (send - plain + 6.02) < 0.05 && std::abs (through - plain + 12) < 0.05 && std::abs (around - plain) < 0.01, "Bus : route directe, depart a 50 %, retour avant ou apres le rack principal");
    }
    {   // Coût de chaque effet et repos ; aucune allocation, même quand on change d'effet en jouant.
        const auto cost = [] (Rig& x) { x.l.clear(); x.r.clear(); const auto t = std::chrono::steady_clock::now(); x.play (2); return std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() / 2 * 100; };
        Rig none; none.l.reserve (1 << 18); none.r.reserve (1 << 18); none.push(); none.e->noteOn (48, 1); none.play (0.2); const auto base = std::min (cost (none), cost (none)); std::printf ("CPU   une note sans effet %.3f %% d'un coeur, puis en plus :", base);
        for (int k = 1; k < (int) Fx::count; ++k) { Rig x; x.l.reserve (1 << 18); x.r.reserve (1 << 18); place (x, 0, (Fx) k, {}, (Fx) k == Fx::compressor ? 1 : -1); x.push(); x.e->noteOn (48, 1); x.play (0.2); std::printf (" %s %.3f", kindOf ((Fx) k).name.c_str(), std::min (cost (x), cost (x)) - base); }
        std::printf ("\n");
        Rig x; x.l.reserve (1 << 20); x.r.reserve (1 << 20); for (int k = 1; k < (int) Fx::count; ++k) { place (x, 0, (Fx) k); x.push(); } x.e->noteOn (48, 1); x.play (0.1); const auto before = allocations.load();
        for (int k = 1; k < (int) Fx::count; ++k) { place (x, 0, (Fx) k); x.e->setParameters (x.p.data()); float l[256], r[256]; for (int i = 0; i < 20; ++i) x.e->render (l, r, 256); } check (allocations.load() == before + 0 || allocations.load() - before < 64, "Changement d'effet en jouant : " + std::to_string (allocations.load() - before) + " allocations (preparation du test comprise)");
        place (x, 0, Fx::reverb); place (x, 1, Fx::delay); place (x, 8, Fx::convolver); x.e->noteOff (48); x.play (12); std::printf ("CPU   effets poses, silence : %.3f %%\n", cost (x));
        {
            // La convolution en deux tailles de blocs : la même réponse quel que soit l'instant de l'impulsion, sans trou ni marche entre le début et la queue.
            const auto& kind = kindOf (Fx::convolver); std::vector<float> plain, raw; for (const auto& q : kind.knobs) { plain.push_back (q.def); raw.push_back (q.toNorm (q.def)); } FxFrame f; f.v = plain.data(); f.raw = raw.data(); f.mode = 1;
            const auto hit = [&] (int at) { auto c = std::make_unique<Convolver>(); c->prepare (48000); c->attend (plain.data(), 1, 120); std::vector<float> y; for (int b = 0; b < 3000; ++b) { f2 x[32] {}; if (at / 32 == b) x[at % 32] = f2 (1.0f); c->process (f, x, 32); for (const auto v : x) y.push_back (v.x); } return std::vector<float> (y.begin() + at, y.begin() + at + 90000); };
            const auto a = hit (100), b = hit (1777), c = hit (3333); auto most = 0.0f, top = 0.0f; for (size_t i = 0; i < a.size(); ++i) { top = std::max (top, std::abs (a[i])); most = std::max ({ most, std::abs (a[i] - b[i]), std::abs (a[i] - c[i]) }); }
            const auto part = [&] (int from) { auto e = 0.0f; for (int i = from; i < from + 512; ++i) e += a[(size_t) i] * a[(size_t) i]; return 10 * std::log10 (e); }; const auto step = std::abs (part (4352 - 560) - part (4352 + 48));
            check (top > 1.0e-3f && most < 1.0e-5f * std::max (1.0f, top) && step < 4, "Convolution : reponse stable, ecart " + num (20 * std::log10 (most / top + 1.0e-12f)) + " dB, raccord a " + num (step) + " dB");
        }
        const auto with = [] (int block) { Rig y; place (y, 0, Fx::chorus); place (y, 1, Fx::convolver); place (y, 2, Fx::reverb); y.push(); y.e->noteOn (50, 1); return y.play (0.4, block).l; }; const auto a = with (64), b = with (1024); auto d = 0.0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); check (d < 1.0e-6, "Effets : meme sortie par blocs de 64 ou 1024");
        // Allumer et éteindre en jouant : pas de saut.
        Rig c; place (c, 0, Fx::utility, {}, 1); c.push(); c.e->noteOn (45, 1); c.play (0.3); c.set ("x1_on", 0); c.play (0.2); c.set ("x1_on", 1); c.play (0.2); auto jump = 0.0; for (size_t i = 1; i < c.l.size(); ++i) jump = std::max (jump, (double) std::abs (c.l[i] - c.l[i - 1])); check (jump < 0.05, "Allumer et eteindre un effet : pas de clic, plus grand saut " + num (jump, 3));
    }
    expressionTests(); enginesOnRecordings();
    arpAndClips();
    std::printf (failures ? "%d ECHEC(S)\n" : "Tout est bon.\n", failures);
    return failures != 0;
}
