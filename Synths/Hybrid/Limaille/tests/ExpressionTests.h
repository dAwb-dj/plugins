#pragma once
#include <complex>
#include <random>
// MPE et suréchantillonnage. Inclus par EngineTests.cpp, qui fournit Rig, check et les mesures.

/** Énergie hors des harmoniques de f0, rapportée au total : ce qui reste est surtout du repliement. */
static double residue (const std::vector<float>& v, double f0, double from)
{
    constexpr int n = 1 << 15; std::vector<double> w ((size_t) n); std::vector<double> c ((size_t) n);
    const auto a = (size_t) (from * sr); for (int i = 0; i < n; ++i) { const auto t = 2 * M_PI * i / n; w[(size_t) i] = 0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t); }
    std::vector<std::complex<double>> x ((size_t) n); for (int i = 0, j = 0; i < n; ++i) { x[(size_t) j] = v[a + (size_t) i] * w[(size_t) i]; auto bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; }
    for (int len = 2; len <= n; len <<= 1) { const auto step = std::polar (1.0, -2 * M_PI / len); for (int i = 0; i < n; i += len) { std::complex<double> k = 1; for (int j = 0; j < len / 2; ++j) { const auto u = x[(size_t) (i + j)], t = x[(size_t) (i + j + len / 2)] * k; x[(size_t) (i + j)] = u + t; x[(size_t) (i + j + len / 2)] = u - t; k *= step; } } }
    auto all = 0.0, off = 0.0; for (int i = 8; i < n / 2; ++i) { const auto hz = i * sr / n, e = std::norm (x[(size_t) i]), h = std::round (hz / f0) * f0; if (hz > 18000) break; all += e; if (std::abs (hz - h) > 6 * sr / n) off += e; }
    return 10 * std::log10 (off / all + 1e-20);
}

static void expressionTests()
{
    const auto on = [] (Rig& x) { x.set ("mpe", 1); x.set ("e1_release", 0.01f); x.push(); };
    {
        Rig x; on (x); x.e->noteOn (60, 1, 1); x.e->noteOn (67, 1, 2); x.e->touch (2).bend = 2.0f / 48; x.play (1.5);
        const auto still = tone (x.l, 261.6256, 0.3), moved = tone (x.l, 440, 0.3), left = tone (x.l, 391.9954, 0.3);
        check (still > -30 && moved > -30, "MPE : la note inclinee monte de deux demi-tons, l'autre ne bouge pas, " + num (still) + " et " + num (moved) + " dB"); check (moved - left > 40, "MPE : rien ne reste a l'ancienne hauteur");
    }
    {
        Rig x; on (x); x.link (0, source::pressure, "a_level", 1); x.set ("a_level", 0); x.push(); x.e->noteOn (60, 1, 1); x.e->noteOn (67, 1, 2); x.e->touch (1).pressure = 1; x.play (1.4);
        check (tone (x.l, 261.6256, 0.3) - tone (x.l, 391.9954, 0.3) > 30, "MPE : la pression n'ouvre que sa note");
    }
    {
        Rig x; on (x); x.link (0, source::slide, "a_level", 1); x.set ("a_level", 0); x.push(); x.e->noteOn (60, 1, 1); x.e->noteOn (67, 1, 2); x.e->touch (1).slide = 1; x.e->touch (2).slide = 0; x.play (1.4);
        check (tone (x.l, 261.6256, 0.3) - tone (x.l, 391.9954, 0.3) > 30, "MPE : Slide n'ouvre que sa note");
    }
    {   // Même touche sur deux canaux ; relâchement par canal ; note lâchée figée quand son canal repart.
        Rig x; on (x); x.e->noteOn (60, 1, 1); x.e->noteOn (60, 1, 2); x.play (0.1); x.e->noteOff (60, 1); x.play (0.3); const auto one = x.e->display.voices.load(); x.e->noteOff (60, 2); x.play (0.5);
        check (one == 1 && x.e->display.voices.load() == 0, "MPE : la meme touche sur deux canaux, chaque relachement libere la sienne");
    }
    {
        Rig x; on (x); x.set ("e1_release", 2); x.push(); x.e->noteOn (60, 1, 1); x.play (0.3); x.e->noteOff (60, 1); x.e->noteOn (72, 1, 1); x.e->touch (1).bend = 12.0f / 48; x.play (0.6);
        const auto tail = tone (x.l, 261.6256, 0.35, 0.4); check (tail > -40, "MPE : la queue d'une note garde sa hauteur quand son canal repart, " + num (tail) + " dB");
    }
    {   // Hasard : notes, canaux et changements de mode. Tout doit finir silencieux.
        for (const auto mode : { 0, 1, 2 })
        {
            Rig x; on (x); x.set ("mode", (float) mode); x.push(); std::minstd_rand r (5); std::vector<std::pair<int, int>> down; auto worst = 0.0;
            for (int i = 0; i < 1500; ++i)
            {
                const auto ch = 1 + (int) (r() % 15); if (r() % 2 == 0 && down.size() < 15) { const auto n = 40 + (int) (r() % 40); auto used = false; for (const auto& d : down) used |= d.second == ch; if (! used) { down.push_back ({ n, ch }); x.e->noteOn (n, 0.8f, ch); } }
                else if (! down.empty()) { const auto k = r() % down.size(); x.e->noteOff (down[k].first, down[k].second); down.erase (down.begin() + (long) k); }
                x.e->touch (ch).bend = (float) (r() % 200) / 100 - 1; x.l.clear(); x.r.clear(); x.play (0.004, 64); worst = std::max (worst, peak (x.l));
            }
            for (const auto& d : down) x.e->noteOff (d.first, d.second); x.play (1); check (x.e->display.voices.load() == 0 && worst < 8, "MPE : 1500 gestes au hasard, aucune note coincee, mode " + std::to_string (mode));
        }
        Rig x; on (x); x.e->noteOn (60, 1, 1); x.play (0.1); x.set ("mpe", 0); x.play (1); check (x.e->display.voices.load() == 0, "Eteindre MPE relache les notes tenues");
    }

    // Suréchantillonnage
    {
        const auto gain = [] (double hz) { Halver<8> h; std::vector<float> l (96000), r (96000), a (48000), b (48000); for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = (float) std::sin (2 * M_PI * hz * (double) i / 96000); for (int at = 0; at < 48000; at += 32) h.run (l.data() + 2 * at, r.data() + 2 * at, 32, a.data() + at, b.data() + at); return rms (a, 0.2, 1) + 3.0103; };
        check (std::abs (gain (1000)) < 0.01 && std::abs (gain (20000)) < 0.1 && gain (30000) < -80 && gain (40000) < -80, "Filtre de descente : 20 kHz " + num (gain (20000), 3) + " dB, 30 kHz " + num (gain (30000)) + " dB");
    }
    {
        const auto make = [] (int q, int warp) { Rig x; x.set ("quality", (float) q); x.set ("a_warp1", (float) warp); x.set ("a_amt1", 0.7f); x.push(); x.e->noteOn (90, 1); x.play (1.2); return residue (x.l, 440 * std::exp2 (21 / 12.0), 0.3); };
        for (const auto& [name, warp] : { std::pair { "Sync", 1 }, { "Fold", 9 } }) { const auto a = make (0, warp), b = make (1, warp), c = make (2, warp); check (b < a - 3 && c < b + 1, std::string ("Repliement, ") + name + " : " + num (a) + " dB, 2x " + num (b) + " dB, 4x " + num (c) + " dB"); }
    }
    {
        for (const auto q : { 1, 2 })
        {
            Rig a, b; b.set ("quality", (float) q); for (auto* x : { &a, &b }) { x->push(); x->e->noteOn (57, 1); x->play (1.2); }
            check (std::abs (rms (a.l, 0.2, 1) - rms (b.l, 0.2, 1)) < 0.3 && std::abs (pitchOf (b.l, 0.2, 1) - 220) < 0.05, "Son simple, " + std::to_string (1 << q) + "x : meme niveau et meme hauteur, " + num (rms (b.l, 0.2, 1) - rms (a.l, 0.2, 1), 2) + " dB");
        }
        // Tout allumé, réglage changé en route : borné, sans allocation, silence à la fin.
        Rig x; for (const auto* k : { "b_on", "c_on", "sub_on", "noise_on" }) x.set (k, 1); x.set ("b_from", 0); x.set ("a_warp1", 10); x.set ("a_amt1", 0.5f); x.set ("b_uni", 7); x.set ("e1_release", 0.05f); x.push(); for (const auto n : { 36, 60, 96, 120 }) x.e->noteOn (n, 1); x.play (0.2); x.l.reserve (400000); x.r.reserve (400000); const auto before = allocations.load();
        for (int i = 0; i < 12; ++i) { x.p[(size_t) indexOf ("quality")] = (float) (i % 3); for (int k = 0; k < 20; ++k) { const auto at = x.l.size(); x.l.resize (at + 97); x.r.resize (at + 97); x.e->setParameters (x.p.data()); x.e->render (x.l.data() + at, x.r.data() + at, 97); } }
        const auto made = allocations.load() - before; for (const auto n : { 36, 60, 96, 120 }) x.e->noteOff (n); x.play (1); check (made < 40 && peak (x.l) < 8 && x.e->display.voices.load() == 0, "Reglage change en route : crete " + num (peak (x.l), 2) + ", " + std::to_string (made) + " allocations");
    }
    for (const auto q : { 0, 1, 2 })
    {
        Rig x; x.set ("quality", (float) q); for (const auto* k : { "b_on", "c_on" }) x.set (k, 1); for (const auto* k : { "a_uni", "b_uni", "c_uni" }) x.set (k, 7); x.push(); for (int i = 0; i < 8; ++i) x.e->noteOn (40 + 4 * i, 1);
        x.play (0.5); const auto t = std::chrono::steady_clock::now(); x.play (4); std::printf ("CPU   8 notes x 3 osc x 7 unison, oversampling %dx : %.2f %%\n", 1 << q, std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() / 4 * 100);
    }
}
