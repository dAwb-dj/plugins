// Examen du réglage auto : un titre du commerce est abîmé (volume, timbre, largeur), puis Vernis doit retrouver l'original.
//   ffmpeg -v error -i titre.mp3 -f f32le -ac 2 -ar 44100 - | Exam nom [cible] [mode : 0 Standard, 1 Pop]
// Une ligne par titre : écarts à l'original de la version abîmée, puis de la version rendue par le réglage auto.
#include "../source/AutoMaster.h"
#include <cstdio>
#include <cstdlib>
#include <numeric>
#include <random>
using namespace vernis;

struct Gap { float loud, tone, width; };

static Gap compare (const Portrait& a, const Portrait& o)
{
    float tone = 0;
    for (size_t z = 0; z < numZones; ++z) tone += std::abs ((a.tone[z] - anchorOf (a.tone)) - (o.tone[z] - anchorOf (o.tone)));
    return { a.lufs - o.lufs, tone / numZones, 0.5f * (std::abs (a.sideMid - o.sideMid) + std::abs (a.sideHigh - o.sideHigh)) };
}

int main (int argc, char** argv)
{
    if (argc < 2) return 2;
    Excerpt all; all.rate = 44100;
    float f[2];
    while (fread (f, sizeof (float), 2, stdin) == 2) { all.left.push_back (f[0]); all.right.push_back (f[1]); }
    // Mêmes tranches que le réglage auto : les plus fortes de 2 s.
    const size_t length = 88200, count = all.size() / length;
    if (count < 4) return 1;
    KWeighting k; k.prepare (all.rate);
    std::vector<double> e (count);
    for (size_t i = 0; i < count * length; ++i) e[i / length] += k.energy (all.left[i], all.right[i]);
    std::vector<size_t> order (count); std::iota (order.begin(), order.end(), 0);
    std::sort (order.begin(), order.end(), [&] (auto a, auto b) { return e[a] > e[b]; });
    const auto top = e[order[0]];
    order.resize (std::min<size_t> (10, count)); std::sort (order.begin(), order.end());
    Excerpt original; original.rate = all.rate;
    for (auto c : order) if (e[c] > 0.4 * top)
        for (size_t i = c * length; i < (c + 1) * length; ++i) { original.left.push_back (all.left[i]); original.right.push_back (all.right[i]); }

    // Dégâts tirés au hasard, mais toujours les mêmes pour un titre donné.
    std::mt19937 random ((unsigned) std::hash<std::string>() (argv[1]));
    std::uniform_real_distribution<float> u (-1, 1);
    const auto quieter = -10 + 4 * u (random), lowDb = 4 * u (random), mudDb = 3 * u (random), airDb = 4 * u (random), width = std::pow (2.0f, 0.8f * u (random));
    std::array<Biquad, 3> damage;
    damage[0].set (Biquad::lowShelf (all.rate, 120, lowDb)); damage[1].set (Biquad::bell (all.rate, 300, mudDb, 0.8)); damage[2].set (Biquad::highShelf (all.rate, 7000, airDb));
    Excerpt hurt = original;
    for (size_t i = 0; i < hurt.size(); ++i)
    {
        double m = 0.5 * (hurt.left[i] + hurt.right[i]), s = 0.5 * (hurt.left[i] - hurt.right[i]) * width;
        for (auto& d : damage) { m = d.process (m, 0); s = d.process (s, 1); }
        const auto g = toGain (quieter);
        hurt.left[i] = (float) ((m + s) * g); hurt.right[i] = (float) ((m - s) * g);
    }

    std::atomic<bool> stop { false };
    const auto target = argc > 2 ? (float) atof (argv[2]) : -8.5f;
    Settings start; if (argc > 4) start.tube.on = false; // pour juger l'égaliseur seul
    const auto v = AutoMaster (hurt, stop).solve (start, target, nullptr, argc > 3 ? atoi (argv[3]) : 0);
    MasterEngine engine; engine.prepare (hurt.rate); engine.beginBlock (v.settings);
    Excerpt out = hurt;
    for (size_t i = 0; i < out.size(); ++i) { float x[2] { hurt.left[i], hurt.right[i] }; engine.process (x); out.left[i] = x[0]; out.right[i] = x[1]; }

    const auto o = paint (original), h = paint (hurt), r = paint (out);
    const auto before = compare (h, o), after = compare (r, o);
    printf ("%.1f %.1f %.2f %.2f %.2f %.2f %.1f %.1f | degats %.1f %.1f %.1f %.1f %.2f | %s\n", before.loud, after.loud, before.tone, after.tone, before.width, after.width,
            o.peakToLoudness, r.peakToLoudness, quieter, lowDb, mudDb, airDb, width, argv[1]);
    // Pour rejouer des stratégies sans recalculer l'audio : timbre et largeur de l'original et de la version abîmée.
    for (const auto* q : { &o, &h }) { printf ("  %s", q == &o ? "orig" : "abime"); for (auto t : q->tone) printf (" %.2f", t - anchorOf (q->tone)); printf (" | %.2f %.2f %.2f %.1f %.1f\n", q->sideLow, q->sideMid, q->sideHigh, q->lufs, q->peakToLoudness); }
}
