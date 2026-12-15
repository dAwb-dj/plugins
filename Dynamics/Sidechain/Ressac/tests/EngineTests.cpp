#include "../source/DuckEngine.h"
#include <cstdio>
#include <vector>
using namespace ressac;

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "OK   " : "ECHEC", what); failures += ! ok; }
static bool near (double a, double b, double tol) { return std::abs (a - b) <= tol; }
constexpr double pi = 3.14159265358979323846;

static float rms (const std::vector<float>& v, size_t from)
{
    double s = 0; for (size_t i = from; i < v.size(); ++i) s += v[i] * v[i];
    return (float) std::sqrt (s / (double) (v.size() - from));
}

int main()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("-- %.0f Hz\n", sr);

        bool bounded = true, ends = true, starts = true;
        for (int c = 0; c < 16; ++c)
        {
            starts &= curveGain (c, 0) == 0; ends &= curveGain (c, 1) == 1;
            for (int i = 0; i <= 1000; ++i) { auto g = curveGain (c, i / 1000.0f); bounded &= g >= 0 && g <= 1.0001f; }
        }
        check (bounded && starts && ends, "16 courbes : 0 au départ, 1 à la fin, toujours entre 0 et 1");

        // Sync : un creux à chaque noire, même résultat quelle que soit la taille de bloc.
        auto renderSync = [&] (int block, Settings s)
        {
            DuckEngine e; e.prepare (sr);
            std::vector<float> out; const double bpm = 128; const int total = (int) (sr * 2);
            for (int n = 0; n < total; n += block)
            {
                e.beginBlock (s, { true, bpm, n * bpm / (60 * sr) });
                for (int i = 0; i < block && n + i < total; ++i) { float f = 1; e.processFrame (&f, 1, 0); out.push_back (f); }
            }
            return out;
        };
        Settings s; const auto beat = 60 * sr / 128;
        auto a = renderSync (32, s), b = renderSync (1024, s);
        double diff = 0; for (size_t i = 0; i < a.size(); ++i) diff = std::max (diff, (double) std::abs (a[i] - b[i]));
        check (diff < 2e-3, "Sync : indépendant de la taille de bloc");
        check (near (a[(size_t) (beat * 2.5)], 0.5, 0.01), "Sync : demi-gain au milieu du temps (courbe droite)");
        check (a[(size_t) (beat * 2 + sr * 0.008)] < 0.06, "Sync : creux juste après le temps");
        auto sh = s; sh.shift = 0.25f;
        check (near (renderSync (64, sh)[(size_t) (beat * 2.75)], 0.5, 0.01), "Décalage : déplace le creux");
        auto ln = s; ln.length = 0.5f;
        check (near (renderSync (64, ln)[(size_t) (beat * 2.75)], 1.0, 1e-3), "Longueur : retour à 1 avant la fin du cycle");
        auto mx = s; mx.mix = 0;
        auto dry = renderSync (64, mx); double d = 0; for (auto v : dry) d = std::max (d, std::abs (v - 1.0));
        check (d < 1e-6, "Mix à 0 : signal intact");

        // Anti-clic : sur une basse tenue, rien d'audible au-dessus de 2 kHz, au démarrage comme ensuite.
        auto hiss = [&] (int curve, bool soundBefore)
        {
            DuckEngine e; e.prepare (sr); Settings q; q.curve = curve;
            const double a = std::exp (-2 * pi * 2000 / sr); double x1 = 0, y = 0, x2 = 0, y2 = 0, worst = 0;
            const int start = (int) (sr * 0.5) / 256 * 256;
            for (int n = 0; n < (int) (sr * 3); n += 256)
            {
                e.beginBlock (q, { n >= start, 128, std::max (0, n - start) * 128 / (60 * sr) });
                for (int i = 0; i < 256; ++i)
                {
                    const bool on = soundBefore || n >= start;
                    float f = on ? (float) (0.5 * std::sin (2 * pi * 50 * (n + i - start) / sr + (soundBefore ? 0.9 : 1.2))) : 0.0f;
                    e.processFrame (&f, 1, 0);
                    y = a * (y + f - x1); x1 = f; y2 = a * (y2 + y - x2); x2 = y;
                    if (n + i > sr * 0.1) worst = std::max (worst, std::abs (y2));
                }
            }
            return 20 * std::log10 (worst + 1e-9);
        };
        double held = -200, started = -200;
        for (int c = 0; c < 16; ++c) { held = std::max (held, hiss (c, true)); started = std::max (started, hiss (c, false)); }
        std::printf ("       clic : %.1f dB en continu, %.1f dB au lancement\n", held, started);
        check (held < -55 && started < -55, "Anti-clic : 16 courbes, en continu et au lancement");

        // Accords à l'attaque franche pile sur chaque temps : rien ne doit passer au début du creux.
        {
            DuckEngine e; e.prepare (sr); Settings q; q.curve = 1; e.beginBlock (q, { false, 120, 0 });
            for (int i = 0; i < 100; ++i) { float f = 0.5f; e.processFrame (&f, 1, 0); }   // niveau resté haut à l'arrêt
            const int period = (int) (sr / 2); double leak = 0;
            for (int n = 0; n < period * 6; n += 256)
            {
                e.beginBlock (q, { true, 120, n * 120 / (60 * sr) });
                for (int i = 0; i < 256; ++i)
                {
                    const int k = (n + i) % period; const double t = k / sr;
                    float f = (float) (0.5 * std::min (1.0, t / 0.0008) * std::exp (-t * 4) * std::sin (2 * pi * 330 * t));
                    e.processFrame (&f, 1, 0);
                    if (t < 0.006) leak = std::max (leak, (double) std::abs (f));
                }
            }
            std::printf ("       attaque résiduelle : %.1f dB\n", 20 * std::log10 (leak + 1e-9));
            check (leak < 0.005, "Attaque d'une note sur le temps : étouffée, y compris la première");
        }

        // Transport arrêté.
        { DuckEngine e; e.prepare (sr); e.beginBlock (s, { false, 120, 0 }); float f = 0.5f; e.processFrame (&f, 1, 0);
          check (near (f, 0.5, 1e-6), "Transport arrêté : signal intact"); }

        // Séparation de bande : les aigus passent, les graves sont creusés.
        auto tone = [&] (double hz, bool duck)
        {
            DuckEngine e; e.prepare (sr); Settings q; q.trigger = Trigger::midi; q.lowBandOnly = true; q.cycleBeats = 1000; q.curve = 13;
            std::vector<float> out; e.beginBlock (q, { true, 120, 0 }); if (duck) e.trigger();
            for (int i = 0; i < (int) sr; ++i) { float f = (float) std::sin (2 * pi * hz * i / sr); e.processFrame (&f, 1, 0); out.push_back (f); }
            return rms (out, (size_t) (sr / 2)) * std::sqrt (2.0f);
        };
        check (near (tone (3000, true), 1, 0.02), "Bande basse : 3 kHz intact pendant le creux");
        check (tone (40, true) < 0.02, "Bande basse : 40 Hz coupé pendant le creux");
        check (near (tone (150, false), 1, 0.02), "Crossover : somme plate à la fréquence de coupure");

        // Déclenchement audio : kicks synthétiques à intervalles irréguliers.
        DuckEngine e; e.prepare (sr); Settings au; au.trigger = Trigger::audio; e.beginBlock (au, { true, 120, 0 });
        const std::vector<double> hits { 0.1, 0.6, 0.85, 1.6, 1.9 };
        std::vector<double> found; float last = -1;
        for (int i = 0; i < (int) (sr * 2.5); ++i)
        {
            const double t = i / sr; double k = 0;
            for (double h : hits) if (t >= h && t < h + 0.4) { auto u = t - h; k += 0.8 * std::exp (-u * 14) * std::sin (2 * pi * (48 * u + 5 * (1 - std::exp (-u * 35)))); }
            float f = 1; e.processFrame (&f, 1, (float) k);
            const auto p = e.getPhase(); if (p >= 0 && (last < 0 || p < last)) found.push_back (t); last = p;
        }
        bool times = found.size() == hits.size();
        for (size_t i = 0; times && i < hits.size(); ++i) times = found[i] - hits[i] >= 0 && found[i] - hits[i] < 0.006;
        std::printf ("       %zu coups détectés sur %zu\n", found.size(), hits.size());
        check (times, "Audio : un déclenchement par kick, en moins de 6 ms");
    }
    std::printf (failures ? "\n%d test(s) en échec\n" : "\nTous les tests passent\n", failures);
    return failures != 0;
}
