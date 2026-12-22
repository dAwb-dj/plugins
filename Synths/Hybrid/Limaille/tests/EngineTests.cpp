#include "../source/Engine.h"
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
    std::vector<float> l, r;
    Rig() { for (const auto& s : specs()) p.push_back (s.def); set ("a_rand", 0); set ("drift", 0); set ("volume", 0); set ("velocity", 0); TableStore::get().loadSub(); e->prepare (sr); }
    void set (const char* id, float v) { const auto i = indexOf (id); if (i < 0) { check (false, std::string ("parametre inconnu ") + id); return; } p[(size_t) i] = v; }
    void link (int s, int from, const char* to, float amount, bool bi = false)
    { p[(size_t) slotParam (s, slot::source)] = (float) from; p[(size_t) slotParam (s, slot::target)] = (float) specs()[(size_t) indexOf (to)].target; p[(size_t) slotParam (s, slot::amount)] = amount; p[(size_t) slotParam (s, slot::bipolar)] = bi; }
    void push() { for (int o = 0; o < oscCount; ++o) e->setTable (o, TableStore::get().load ((int) p[(size_t) oscParam (o, osc::table)])); e->setSubTable (TableStore::get().subTable()); e->setParameters (p.data()); }
    Rig& play (double seconds, int block = 256)
    { for (int left = (int) (seconds * sr); left > 0; left -= block) { const auto n = std::min (left, block), at = (int) l.size(); l.resize ((size_t) (at + n)); r.resize (l.size()); push(); e->render (l.data() + at, r.data() + at, n); } return *this; }
};
static double rms (const std::vector<float>& v, double from, double to) { double s = 0; const auto a = (size_t) (from * sr), b = std::min (v.size(), (size_t) (to * sr)); for (auto i = a; i < b; ++i) s += (double) v[i] * v[i]; return 10 * std::log10 (s / (double) (b - a) + 1e-20); }
static double peak (const std::vector<float>& v) { auto m = 0.0; for (auto x : v) m = std::isfinite (x) ? std::max (m, (double) std::abs (x)) : 1e9; return m; }
/** Niveau d'une fréquence, fenêtre de Hann sur une seconde. */
static double tone (const std::vector<float>& v, double hz, double from, double length = 1)
{ double re = 0, im = 0, sum = 0; const auto a = (size_t) (from * sr), n = (size_t) (length * sr); for (size_t i = 0; i < n; ++i) { const auto w = 0.5 - 0.5 * std::cos (2 * M_PI * (double) i / (double) n), t = 2 * M_PI * hz * (double) i / sr; re += w * v[a + i] * std::cos (t); im += w * v[a + i] * std::sin (t); sum += w; } return 20 * std::log10 (2 * std::hypot (re, im) / sum + 1e-12); }
/** Fréquence mesurée par passages à zéro montants. */
static double pitchOf (const std::vector<float>& v, double from, double to)
{ double first = -1, last = 0; auto n = 0; for (auto i = (size_t) (from * sr) + 1; i < (size_t) (to * sr); ++i) if (v[i - 1] < 0 && v[i] >= 0) { const auto t = (double) i - v[i] / (v[i] - v[i - 1]); if (first < 0) first = t; else ++n; last = t; } return n / (last - first) * sr; }
static std::string num (double v, int d = 1) { char s[32]; std::snprintf (s, sizeof s, "%.*f", d, v); return s; }

int main()
{
    {   // Table de paramètres : identifiants uniques, adresses uniques, conversions réversibles.
        auto ok = true; std::vector<std::string> ids; std::vector<int> targets;
        for (const auto& s : specs())
        {
            ok &= ! s.id.empty() && std::find (ids.begin(), ids.end(), s.id) == ids.end(); ids.push_back (s.id);
            if (s.target > 0) { ok &= std::find (targets.begin(), targets.end(), s.target) == targets.end() && s.target < 512; targets.push_back (s.target); }
            for (const auto n : { 0.0f, 0.3f, 1.0f }) ok &= std::abs (s.toNorm (s.toPlain (n)) - n) < 1.0e-3f;
            ok &= s.def >= s.lo && s.def <= s.hi;
        }
        check (ok, std::to_string (specs().size()) + " parametres, " + std::to_string (targets.size()) + " cibles de modulation");
    }
    {   // Justesse
        Rig x; x.push(); x.e->noteOn (69, 1); x.play (1); check (std::abs (pitchOf (x.l, 0.2, 1) - 440) < 0.05, "La 440 : " + num (pitchOf (x.l, 0.2, 1), 3) + " Hz");
        check (rms (x.l, 0.2, 1) > -20 && peak (x.l) < 1, "Niveau d'une note : " + num (rms (x.l, 0.2, 1)) + " dB");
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
        check (ok && low > -32, "16 tables : bornees, la plus faible a " + num (low) + " dB");
        ok = true; std::string silent;
        std::vector<float> plain; { Rig x; x.set ("a_pos", 0.6f); x.push(); x.e->noteOn (48, 1); plain = x.play (0.3).l; }
        for (int w = 1; w < (int) warpNames.size(); ++w)
        {
            Rig x; x.set ("a_pos", 0.6f); x.set ("b_on", 1); x.set ("b_level", 0); x.set ("b_semi", 7); x.set ("b_rand", 0); x.set ("a_warp1", (float) w); x.set ("a_amt1", 0.6f); x.set ("a_uni", 5); x.set ("a_warp_spread", 0.3f); x.set ("a_pos_spread", 0.4f);
            x.push(); x.e->noteOn (48, 1); x.play (0.3); if (peak (x.l) >= 2.5) { ok = false; std::printf ("      deformation %d crete %g\n", w, peak (x.l)); }
            Rig y; y.set ("a_pos", 0.6f); y.set ("b_on", 1); y.set ("b_level", 0); y.set ("b_semi", 7); y.set ("b_rand", 0); y.set ("a_warp1", (float) w); y.set ("a_amt1", 0.6f); y.push(); y.e->noteOn (48, 1); y.play (0.3);
            auto diff = 0.0; for (size_t i = 0; i < plain.size(); ++i) diff = std::max (diff, (double) std::abs (plain[i] - y.l[i])); if (diff < 0.05) silent += " " + warpNames[(size_t) w];
        }
        check (ok && silent.empty(), "13 deformations : bornees et audibles" + (silent.empty() ? "" : ", sans effet :" + silent));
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
        auto ok = true; std::string bad;
        for (int t = 0; t < 11; ++t) { Rig x; x.set ("a_pos", 0.66f); x.set ("f1_on", 1); x.set ("f1_type", (float) t); x.set ("f1_res", 1); x.set ("f1_drive", 1); x.set ("f1_split", 12); x.set ("l1_sync", 0); x.set ("l1_rate", 30); x.link (0, source::lfo1, "f1_cut", 1, true); x.push(); x.e->noteOn (36, 1); x.play (1); const auto top = peak (x.l); if (! (top < 8) || rms (x.l, 0.2, 1) < -45) { ok = false; bad += " " + std::to_string (t) + ":" + num (top); } }
        check (ok, "11 filtres stables, resonance et drive a fond, balayes a 30 Hz" + bad);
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
    std::printf (failures ? "%d ECHEC(S)\n" : "Tout est bon.\n", failures);
    return failures != 0;
}
