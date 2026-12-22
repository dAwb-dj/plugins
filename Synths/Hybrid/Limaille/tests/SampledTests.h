// Essais des moteurs Sample, Multisample, Granular et Spectral. Inclus par EngineTests.cpp, qui fournit Rig et les mesures.
#pragma once

static std::shared_ptr<Material> recording (const std::vector<float>& v, double rate = sr)
{ std::vector<f2> t; for (const auto x : v) t.push_back (f2 (x)); auto m = std::make_shared<Material>(); Zone z; z.clip = Clip::make (t, rate); m->zones.push_back (std::move (z)); m->finish(); return m; }
static std::vector<float> note (double hz, double seconds, double rate = sr, int harmonics = 1)
{ std::vector<float> v; for (int i = 0; i < (int) (seconds * rate); ++i) { auto x = 0.0; for (int h = 1; h <= harmonics; ++h) x += std::sin (2 * M_PI * hz * h * i / rate) / h; v.push_back ((float) (0.5 * x)); } return v; }
static double jump (const std::vector<float>& v, double from, double to) { auto m = 0.0; for (auto i = (size_t) (from * sr) + 1; i < (size_t) (to * sr) && i < v.size(); ++i) m = std::max (m, (double) std::abs (v[i] - v[i - 1])); return m; }
/** Ce qui reste quand on retire l'original, au meilleur niveau. */
static double residue (const std::vector<float>& heard, const std::vector<float>& v)
{ auto a = 0.0, b = 0.0, c = 0.0; for (size_t i = 9600; i < 60000; ++i) { a += (double) heard[i] * v[i]; b += (double) v[i] * v[i]; } const auto g = a / b; for (size_t i = 9600; i < 60000; ++i) c += std::pow (heard[i] - g * v[i], 2); return 10 * std::log10 (c / b / g / g + 1e-20); }

static void enginesOnRecordings()
{
    const auto base = [] (Kind k, std::shared_ptr<Material> m, float root)
    { auto x = std::make_unique<Rig>(); x->set ("a_kind", (float) (int) k); x->set ("a_level", 1); x->set ("a_root", root); if (k == Kind::spectral) m->analyse(); x->give (0, m); x->push(); return x; };
    {   // Justesse : enregistrement à 44,1 kHz, joué une quinte plus haut.
        const auto want = 440 * std::exp2 (-5 / 12.0);
        for (const auto k : { Kind::sample, Kind::spectral })
        { auto x = base (k, recording (note (220, 3, 44100), 44100), 57); x->e->noteOn (64, 1); x->play (1.2); const auto off = 1200 * std::log2 (pitchOf (x->l, 0.3, 1.1) / want); check (std::abs (off) < 3, std::string (k == Kind::sample ? "Sample" : "Spectral") + " : enregistrement a 44,1 kHz, une quinte plus haut, " + num (off, 2) + " cent"); }
        auto x = base (Kind::granular, recording (note (220, 3)), 57); x->set ("a_spray", 0.02f); x->push(); x->e->noteOn (64, 1); x->play (1.4);
        check (tone (x->l, want, 0.2) > tone (x->l, 220, 0.2) + 30 && tone (x->l, want, 0.2) > -36, "Granular : la hauteur suit la note, " + num (tone (x->l, want, 0.2)) + " dB");
    }
    {   // Lecture neutre : le son ressort tel quel.
        const auto v = note (200, 2, sr, 6); auto x = base (Kind::sample, recording (v), 60); x->e->noteOn (60, 1); x->play (1.5); check (residue (x->l, v) < -90, "Sample a sa hauteur : identique, ecart " + num (residue (x->l, v)) + " dB");
        auto y = base (Kind::spectral, recording (v), 60); y->e->noteOn (60, 1); y->play (1.5); check (residue (y->l, v) < -40, "Spectral sans rien demander : ecart " + num (residue (y->l, v)) + " dB");
    }
    {   // Temps et hauteur indépendants : un son qui change de note à mi-parcours.
        auto v = note (300, 1); const auto w = note (500, 1); v.insert (v.end(), w.begin(), w.end()); auto x = base (Kind::spectral, recording (v), 60); x->set ("a_speed", 0.5f); x->push(); x->e->noteOn (72, 1); x->play (3.5);
        check (tone (x->l, 600, 0.5) > tone (x->l, 1000, 0.5) + 40 && tone (x->l, 1000, 2.3) > tone (x->l, 600, 2.3) + 40, "Spectral : deux fois plus lent et une octave plus haut a la fois");
        const auto rich = [&] { return base (Kind::spectral, recording (note (110, 2, sr, 40)), 45); }; const auto dark = [] (Rig& r) { return tone (r.l, 110, 0.2) - tone (r.l, 1100, 0.2); };
        auto y = rich(); y->e->noteOn (45, 1); y->play (1.4); auto z = rich(); z->set ("a_timbre", 12); z->push(); z->e->noteOn (45, 1); z->play (1.4);
        check (tone (z->l, 110, 0.2) > tone (z->l, 117, 0.2) + 40 && tone (z->l, 220, 0.2) > tone (z->l, 233, 0.2) + 40 && dark (*y) - dark (*z) > 4, "Timbre monte d'une octave : meme note, aigu releve de " + num (dark (*y) - dark (*z)) + " dB");
        auto s = rich(); s->set ("a_sieve", 1); float curve[257]; for (int i = 0; i <= 256; ++i) curve[i] = 20 * std::exp2 (9.965784f * (float) i / 256) < 500 ? 1.0f : 0.0f; s->e->setSieve (0, curve); s->push(); s->e->noteOn (45, 1); s->play (1.4);
        check (tone (s->l, 110, 0.2) > -20 && tone (s->l, 1100, 0.2) < -70, "Filtre spectral dessine : rien au-dessus de 500 Hz, " + num (tone (s->l, 1100, 0.2)) + " dB");
    }
    {   // Repliement : une scie lue trois octaves plus haut.
        auto x = base (Kind::sample, recording (note (220, 6, sr, 90)), 57); x->e->noteOn (93, 1); x->play (0.7); const auto f = 1760.0; auto worst = -200.0;
        for (double hz = 500; hz < 16000; hz += 41) { const auto h = hz / f; if (std::abs (h - std::round (h)) * f > 40) worst = std::max (worst, tone (x->l, hz, 0.1, 0.5)); }
        worst -= tone (x->l, f, 0.1, 0.5); check (worst < -55, "Sample trois octaves plus haut : repliement a " + num (worst) + " dB");
    }
    {   // Boucles : le son tient, sans claquement, dans les deux sens.
        const auto v = note (217.3, 1.0); const auto natural = jump (v, 0.1, 0.9); auto worst = 0.0, held = 0.0;
        for (const auto mode : { 1, 2 }) for (const auto speed : { 1.0f, -1.0f, 0.4f, 2.0f })
        {
            auto x = base (Kind::sample, recording (v), 60); x->set ("a_loop", (float) mode); x->set ("a_loop_in", 0.3f); x->set ("a_loop_out", 0.71f); x->set ("a_fade", 0.2f); x->set ("a_speed", speed); x->push(); x->e->noteOn (60, 1); x->play (4);
            worst = std::max (worst, jump (x->l, 0.1, 3.9) / (natural * (double) std::abs (speed) * peak (x->l) / 0.5)); held = std::min (held, rms (x->l, 3, 3.9));
        }
        check (worst < 1.8 && held > -20, "Boucles avant, aller-retour, a l'envers : plus grand saut " + num (worst, 2) + " fois celui du son, tenue " + num (held) + " dB");
        auto x = base (Kind::sample, recording (v), 60); x->e->noteOn (60, 1); x->play (2); check (jump (x->l, 0.9, 1.9) < natural * 3 && rms (x->l, 1.2, 1.9) < -100, "Sans boucle : fin douce puis silence");
    }
    {   // Tranches : chaque touche sa tranche, à la hauteur d'origine.
        std::vector<float> v; for (const auto hz : { 300, 500, 700, 900 }) { const auto w = note (hz, 0.5); v.insert (v.end(), w.begin(), w.end()); }
        auto ok = true;
        for (int k = 0; k < 4; ++k) { auto x = base (Kind::sample, recording (v), 60); x->set ("a_slices", 1); x->push(); x->e->noteOn (48 + k, 1); x->play (1); ok &= std::abs (pitchOf (x->l, 0.05, 0.45) - (300 + 200 * k)) < 1 && rms (x->l, 0.6, 0.9) < -100; }
        check (ok, "Quatre tranches sur quatre touches, chacune s'arrete a la suivante"); const auto kit = buildSound (10); check (kit->hits.size() == 8, "Attaques trouvees dans Yard Kit : " + std::to_string (kit->hits.size()));
    }
    {   // Zones
        auto m = std::make_shared<Material>(); m->instrument = true; const double tones[] { 220, 330, 440 };
        for (int k = 0; k < 3; ++k)
        { std::vector<f2> t; for (const auto s : note (tones[k], 1)) t.push_back (f2 (s)); Zone z; z.clip = Clip::make (t, sr); z.track = 0; if (k == 0) z.highKey = 59; else { z.lowKey = 60; if (k == 1) z.highVelocity = 80; else z.lowVelocity = 81; } m->zones.push_back (z); }
        m->finish(); const auto heard = [&] (int n, float v) { auto x = base (Kind::multisample, m, 60); x->e->noteOn (n, v); x->play (0.5); return pitchOf (x->l, 0.1, 0.4); };
        check (std::abs (heard (50, 0.9f) - 220) < 1 && std::abs (heard (70, 0.3f) - 330) < 1 && std::abs (heard (70, 0.9f) - 440) < 1, "Multisample : zones de notes et de velocite");
    }
    {   // Grains : un niveau stable de 4 à 256 et pour toutes les fenêtres.
        const auto m = buildSound (0); auto low = 100.0, high = -100.0; auto finite = true;
        for (const auto g : { 4, 16, 64, 256 }) for (int w = 0; w < 5; ++w)
        { Rig x; x.set ("a_kind", 3); x.give (0, m); x.set ("a_grains", (float) g); x.set ("a_window", (float) w); x.set ("a_loop", 1); x.push(); x.e->noteOn (60, 1); x.play (1.5); const auto d = rms (x.l, 0.2, 1.4); low = std::min (low, d); high = std::max (high, d); finite &= peak (x.l) < 2; }
        check (finite && high - low < 7, "Granular de 4 a 256 grains, cinq fenetres : niveau entre " + num (low) + " et " + num (high) + " dB");
    }
    {   // Déformations, unison, extrêmes : borné partout ; le même son par petits ou grands blocs ; jamais d'allocation.
        auto ok = true, same = true; long asked = 0; const auto m = buildSound (2), pipes = buildSound (13); m->analyse(); const float edges[][3] { { 0, 1, 1 }, { 1, 0, -2 }, { 0.5f, 0.5f, 0 }, { 0.2f, 0.21f, 2 } };
        for (int k = 1; k < 5; ++k) for (int w = 0; w < (int) warpNames.size(); ++w) for (const auto& e : edges)
        {
            const auto setUp = [&] (Rig& x)
            {
                x.set ("a_kind", (float) k); x.give (0, k == 2 ? pipes : m); x.set ("a_warp1", (float) w); x.set ("a_amt1", 0.8f); x.set ("b_on", 1); x.set ("b_level", 0); x.set ("a_uni", 6); x.set ("a_start", e[0]); x.set ("a_end", e[1]); x.set ("a_speed", e[2]);
                x.set ("a_loop", (float) (w % 3)); x.set ("a_grains", 200); x.set ("a_size", w % 2 ? 0.005f : 0.8f); x.set ("a_pitch_spray", 900); x.set ("a_reverse", 0.5f); x.set ("a_spray", 1.5f); x.set ("a_timbre", e[2] * 12); x.set ("a_coarse", (float) (w * 7 - 48)); x.set ("a_pos", 0.7f);
                x.link (0, source::env1, "a_pos", -0.6f); x.link (1, source::env1, "a_speed", 0.7f); x.push(); x.e->noteOn (60, 1);
            };
            Rig a; setUp (a); a.play (0.3, 64); if (peak (a.l) >= 6) { ok = false; std::printf ("      moteur %d deformation %d crete %g\n", k, w, peak (a.l)); }
            if (w % 4 == 0) { Rig b; setUp (b); b.play (0.3, 1024); auto d = 0.0; for (size_t i = 0; i < a.l.size(); ++i) d = std::max (d, (double) std::abs (a.l[i] - b.l[i])); if (d > 1e-6) { same = false; std::printf ("      moteur %d deformation %d ecart %g\n", k, w, d); } }
            std::vector<float> l (512), r (512); a.push(); const auto before = allocations.load(); for (int n = 0; n < 6; ++n) { a.e->noteOn (50 + n, 0.8f); a.e->render (l.data(), r.data(), 512); } asked += allocations.load() - before;
        }
        check (ok, "Quatre moteurs, toutes les deformations, reglages extremes : bornes"); check (same, "Quatre moteurs : meme sortie par blocs de 64 ou 1024"); check (asked == 0, "Quatre moteurs : " + std::to_string (asked) + " allocations en jouant");
    }
    {   // Son absent, puis remplacé en cours de note.
        Rig x; x.set ("a_kind", 1); x.push(); x.e->noteOn (60, 1); x.play (0.3); const auto silent = peak (x.l) == 0; x.give (0, recording (note (220, 3))); x.play (0.5); const auto sounds = rms (x.l, 0.4, 0.8) > -30;
        const auto older = x.held[0]; x.give (0, recording (note (331, 3))); x.play (0.5); check (silent && sounds && jump (x.l, 0.7, 1.2) < 0.06, "Son absent : silence ; charge ou remplace en jouant : entendu, sans claquement (saut " + num (jump (x.l, 0.7, 1.2), 3) + ")");
        x.set ("mode", 1); x.push(); for (int i = 0; i < 6; ++i) { x.e->noteOn (60 + i, 1); x.play (0.13); } check (jump (x.l, 1.3, 2) < 0.09, "Mono : le son repart a chaque note sans claquement (saut " + num (jump (x.l, 1.3, 2), 3) + ")");
    }
    {   // Coût, 8 voix.
        const auto m = buildSound (0), pipes = buildSound (13); m->analyse();
        const struct { const char* name; int kind, unison; float grains; } cases[] { { "Wavetable", 0, 1, 1 }, { "Wavetable unison 16", 0, 16, 1 }, { "Sample", 1, 1, 1 }, { "Sample unison 16", 1, 16, 1 }, { "Multisample", 2, 1, 1 }, { "Granular 24", 3, 1, 24 }, { "Granular 256", 3, 1, 256 }, { "Granular 256 unison 16", 3, 16, 256 }, { "Spectral", 4, 1, 1 }, { "Spectral unison 4", 4, 4, 1 } };
        for (const auto& c : cases)
        {
            Rig x; x.set ("a_kind", (float) c.kind); x.give (0, c.kind == 2 ? pipes : m); x.set ("a_uni", (float) c.unison); x.set ("a_grains", c.grains); x.set ("a_loop", 1); x.push(); for (int n = 0; n < 8; ++n) x.e->noteOn (50 + 3 * n, 1);
            std::vector<float> l (512), r (512); auto worst = 0.0; const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < 376; ++b) { const auto a = std::chrono::steady_clock::now(); x.e->render (l.data(), r.data(), 512); worst = std::max (worst, std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count()); }
            std::printf ("CPU   8 voix, %-24s %6.2f %% d'un coeur, bloc le plus long %.0f %% du temps disponible\n", c.name, 100 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / (376 * 512 / sr), 100 * worst / (512 / sr));
        }
    }
}
