#include "../source/PressEngine.h"
#include "../source/Drive.h"
#include <cstdio>
#include <vector>
using namespace laminoir;

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "OK   " : "ECHEC", what); failures += ! ok; }
static bool near (double a, double b, double tol) { return std::abs (a - b) <= tol; }
constexpr double pi = 3.14159265358979323846;

using Signal = std::vector<float>;
static Signal sine (double sr, double hz, double rmsDb, double seconds)
{
    Signal v ((size_t) (sr * seconds)); const auto a = std::pow (10.0, rmsDb / 20) * std::sqrt (2.0);
    for (size_t i = 0; i < v.size(); ++i) v[i] = (float) (a * std::sin (2 * pi * hz * (double) i / sr));
    return v;
}
static Signal render (double sr, const Signal& in, const Settings& s, size_t block = 64)
{
    PressEngine e; e.prepare (sr); Signal out = in;
    for (size_t n = 0; n < out.size(); ++n) { if (n % block == 0) e.beginBlock (s); e.processFrame (&out[n], 1); }
    return out;
}
static double level (const Signal& v, double from = 0.7)
{
    double s = 0; const auto start = (size_t) ((double) v.size() * from);
    for (size_t i = start; i < v.size(); ++i) s += (double) v[i] * v[i];
    return 10 * std::log10 (s / (double) (v.size() - start) + 1e-20);
}

int main()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("-- %.0f Hz\n", sr);
        const Settings full;
        Settings off; off.depth = 0;

        bool flat = true;
        for (double hz : { 30.0, 90.0, 300.0, 1000.0, 2500.0, 6000.0, 12000.0 })
            flat &= near (level (render (sr, sine (sr, hz, -20, 1), off)), -20, 0.1);
        check (flat, "Force à 0 : niveau intact de 30 Hz à 12 kHz, coupures comprises");

        const std::array<double, numBands> centre { 35, 500, 9000 };
        bool crushed = true, raised = true, ordered = true;
        for (size_t b = 0; b < numBands; ++b)
        {
            const auto make = voicings[b].makeupDb;
            // Mesuré dans la bande : la somme contient aussi la fuite du sinus vers les voisines, qui la remontent.
            const auto settled = [&] (double db)
            {
                PressEngine e; e.prepare (sr); e.beginBlock (full);
                for (auto v : sine (sr, centre[b], db, 3)) e.processFrame (&v, 1);
                const auto m = e.getMeter ((int) b); return (double) (m.levelDb + m.gainDb);
            };
            const auto loud = settled (-10), soft = settled (-60);
            std::printf ("       bande %zu : -10 dB -> %.1f dB, -60 dB -> %.1f dB\n", b, loud, soft);
            crushed &= near (loud, -34 + 24 * 0.02 + make, 1.0);
            raised  &= near (soft, -60 + 19 * 0.75 + make, 1.0);
            float last = -200;
            for (float l = -120; l <= 0; l += 0.25f)
            { const auto o = l + staticGain (l, full.bands[b], voicings[b], 1); ordered &= o > last; last = o; }
        }
        check (crushed, "Trop fort : ramené au plafond dans chaque bande");
        check (raised, "Trop faible : remonté dans chaque bande");
        check (ordered, "Courbe de transfert toujours croissante");

        auto noUp = full, noDown = full;
        for (auto& b : noUp.bands) b.up = 0;
        for (auto& b : noDown.bands) b.down = 0;
        check (near (level (render (sr, sine (sr, 500, -60, 2), noUp)), -54, 0.3), "Remonte à 0 : pas de remontée");
        check (near (level (render (sr, sine (sr, 500, -10, 2), noDown)), -10, 0.3), "Écrase à 0 : pas d'écrasement");

        auto trim = off; trim.inputDb = 6; trim.outputDb = -3; trim.bands[1].gainDb = 4;
        check (near (level (render (sr, sine (sr, 500, -30, 1), trim)), -23, 0.1), "Gains d'entrée, de bande et de sortie");

        auto alone = off; alone.solo[1] = true;
        check (near (level (render (sr, sine (sr, 500, -20, 1), alone)), -20, 0.1) && level (render (sr, sine (sr, 9000, -20, 1), alone)) < -60,
               "Solo : seule la bande choisie s'entend");

        const auto tone = sine (sr, 200, -15, 1);
        const auto a = render (sr, tone, full, 32), c = render (sr, tone, full, 1024);
        double diff = 0; for (size_t i = 0; i < a.size(); ++i) diff = std::max (diff, (double) std::abs (a[i] - c[i]));
        check (diff < 1e-6, "Indépendant de la taille de bloc");

        // Temps : durée pour que le gain parcoure 63 % du chemin après l'arrivée d'un son fort.
        const auto settle = [&] (float time)
        {
            PressEngine e; e.prepare (sr); auto s = full; s.time = time; e.beginBlock (s);
            const auto from = e.getMeter (1).gainDb, to = staticGain (-10, s.bands[1], voicings[1], 1);
            const auto in = sine (sr, 500, -10, 4);
            for (size_t i = 0; i < in.size(); ++i)
            { float f = in[i]; e.processFrame (&f, 1); if (e.getMeter (1).gainDb < from + 0.63f * (to - from)) return (double) i / sr; }
            return 99.0;
        };
        const auto quick = settle (0.25f), normal = settle (1), slow = settle (4);
        std::printf ("       attaque médiums : %.1f / %.1f / %.1f ms\n", quick * 1e3, normal * 1e3, slow * 1e3);
        check (quick < normal * 0.6 && slow > normal * 2.5 && slow < 1, "Temps : accélère et ralentit la réaction");

        check (level (render (sr, Signal ((size_t) sr, 0.0f), full)) < -150, "Silence : reste silencieux");
        check (near (level (render (sr, sine (sr, 500, -95, 2), full)), -89, 0.5), "Souffle à -95 dB : pas gonflé par la remontée");

        // Image stéréo : même gain sur les deux canaux.
        PressEngine e; e.prepare (sr); e.beginBlock (full); double error = 0;
        for (auto v : sine (sr, 500, -12, 1)) { float f[2] { v, 0.25f * v }; e.processFrame (f, 2); error = std::max (error, (double) std::abs (f[1] - 0.25f * f[0])); }
        check (error < 1e-5, "Stéréo : équilibre gauche/droite préservé");

        auto wild = full; wild.time = 0.1f; wild.inputDb = 24; bool finite = true; unsigned seed = 1;
        e.reset();
        for (int i = 0; i < (int) sr; ++i)
        {
            if (i % 64 == 0) { wild.lowHz = i % 128 ? 40 : 600; wild.highHz = i % 128 ? 1000 : 12000; e.beginBlock (wild); }
            seed = seed * 1664525u + 1013904223u; float f[2] { (float) seed / 2147483648.0f - 1, 1 };
            e.processFrame (f, 2); finite &= std::isfinite (f[0]) && std::abs (f[0]) < 1000;
        }
        check (finite, "Stable avec du bruit fort et des coupures qui sautent");

        // Drive : à zéro, le son passe intact (retard fixe) ; poussé, des harmoniques douces, sans repliement ni composante continue.
        const auto driven = [&] (const Signal& x, float amount) { Drive d; d.prepare (sr); d.set (amount, true); auto y = x; for (auto& v : y) d.process (&v, 1); return y; };
        const auto harmonic = [&] (const Signal& v, double hz)
        { double re = 0, im = 0, w = 0; const auto a = v.size() / 2; for (size_t i = a; i < v.size(); ++i) { const auto h = 0.5 - 0.5 * std::cos (2 * pi * (double) (i - a) / (double) (v.size() - a)), t = 2 * pi * hz * (double) i / sr; re += h * v[i] * std::cos (t); im += h * v[i] * std::sin (t); w += h; }
          return 20 * std::log10 (2 * std::sqrt (re * re + im * im) / w + 1e-12); };
        {
            const auto x = sine (sr, 1000, -6, 1); const auto y = driven (x, 0); double err = 0;
            for (size_t i = (size_t) Drive::latency + 100; i < x.size(); ++i) err = std::max (err, (double) std::abs (y[i] - x[i - (size_t) Drive::latency]));
            check (20 * std::log10 (err + 1e-12) < -80, "Drive à 0 : son intact, retard fixe");
            const auto hot = driven (sine (sr, 1000, -6, 1), 1), quiet = driven (sine (sr, 1000, -50, 1), 1);
            const auto h3 = harmonic (hot, 3000) - harmonic (hot, 1000), h2 = harmonic (hot, 2000) - harmonic (hot, 1000), q3 = harmonic (quiet, 3000) - harmonic (quiet, 1000);
            double mean = 0; for (size_t i = hot.size() / 2; i < hot.size(); ++i) mean += hot[i]; mean /= (double) hot.size() / 2;
            std::printf ("       drive : 3e %.1f dB, 2e %.1f dB, son faible 3e %.1f dB\n", h3, h2, q3);
            check (h3 > -30 && h3 < -10 && h2 < h3 && q3 < -60 && std::abs (mean) < 1e-3, "Drive : harmoniques surtout impaires quand c'est fort, rien quand c'est faible");
            if (sr < 60000) { const auto a = driven (sine (sr, 15000, -6, 1), 1); check (harmonic (a, sr - 45000) < -75, "Drive : pas de repliement"); }
        }
    }
    std::printf (failures ? "\n%d test(s) en échec\n" : "\nTous les tests passent\n", failures);
    return failures != 0;
}
