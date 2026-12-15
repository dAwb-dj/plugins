// Passe de vrais morceaux dans l'analyse et le réglage auto. Entrée : flottants stéréo 44,1 kHz sur stdin.
//   ffmpeg -v error -i morceau.wav -f f32le -ac 2 -ar 44100 - | RealTracks nom [cible]
// Sans cible : seulement le portrait, une ligne par morceau.
#include "../source/AutoMaster.h"
#include <cstdio>
#include <cstdlib>
#include <numeric>
using namespace vernis;

int main (int argc, char** argv)
{
    Excerpt all; all.rate = 44100;
    float f[2];
    while (fread (f, sizeof (float), 2, stdin) == 2) { all.left.push_back (f[0]); all.right.push_back (f[1]); }
    // Mêmes tranches que Capture : les dix plus fortes de 2 s, à moins de 4 dB du sommet.
    const size_t length = 88200, count = all.size() / length;
    if (count < 4) return 1;
    KWeighting k; k.prepare (all.rate);
    LoudnessMeter whole; whole.prepare (all.rate);
    std::vector<double> e (count);
    for (size_t i = 0; i < count * length; ++i) { e[i / length] += k.energy (all.left[i], all.right[i]); whole.process (all.left[i], all.right[i]); }
    std::vector<size_t> order (count); std::iota (order.begin(), order.end(), 0);
    std::sort (order.begin(), order.end(), [&] (auto a, auto b) { return e[a] > e[b]; });
    const auto top = e[order[0]];
    order.resize (std::min<size_t> (10, count)); std::sort (order.begin(), order.end());
    Excerpt x; x.rate = all.rate;
    for (auto c : order) if (e[c] > 0.4 * top)
    {
        x.left.insert (x.left.end(), all.left.begin() + (long) (c * length), all.left.begin() + (long) ((c + 1) * length));
        x.right.insert (x.right.end(), all.right.begin() + (long) (c * length), all.right.begin() + (long) ((c + 1) * length));
    }
    const auto p = paint (x);
    if (argc < 3)
    {
        printf ("%.1f %.1f %.1f", whole.integrated(), p.lufs, p.peakToLoudness);
        for (auto t : p.tone) printf (" %.1f", t - p.tone[mids]);
        printf (" %.1f %.1f %.1f %.1f | %s\n", p.rumble, p.sideLow, p.sideMid, p.sideHigh, argv[1]);
        return 0;
    }
    std::atomic<bool> stop { false };
    const auto v = AutoMaster (x, stop).solve (Settings(), (float) atof (argv[2]), nullptr);
    const auto& s = v.settings;
    printf ("%s\n  morceau %.1f (passage fort %.1f, crete/volume %.1f) -> %.1f | entree %.1f poussee %.1f colle %.1f limiteur %.1f ecreteur %.2f%s\n"
            "  EQ %.1f %.1f %.1f %.1f | lampe poids %.1f avant %.1f air %.1f | largeur %.2f %.2f ouverture %.2f mono %.0f\n",
            argv[1], whole.integrated(), p.lufs, p.peakToLoudness, v.lufs, s.inputDb, s.pushDb, v.glueDb, v.limiterDb, s.clip, v.strained ? " FORCE" : "",
            s.eqDb[0], s.eqDb[1], s.eqDb[2], s.eqDb[3], s.tube.weight, s.tube.forward, s.tube.air, s.widthMid, s.widthHigh, s.open, s.monoHz);
}
