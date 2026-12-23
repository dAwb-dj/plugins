// Prépare le piano de Limaille à partir des enregistrements du Salamander Grand Piano (CC BY 3.0).
//   clang++ -O2 -std=c++17 tools/PianoPack.cpp -o pack && ./pack <dossier des FLAC d'origine> assets/piano
// Demande ffmpeg. Chaque prise est coupée à l'attaque, recalée entre ses deux micros, recentrée, accordée au tempérament égal,
// mise au même niveau que ses voisines, raccourcie avec un fondu, puis écrite en FLAC 16 bits. Un fichier SFZ décrit l'ensemble.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <vector>

constexpr double sr = 48000, pi = 3.14159265358979;
struct Take { int key, layer; std::string name; std::vector<double> l, r; double loud = 0; };
static double dB (double x) { return 20 * std::log10 (std::max (x, 1e-9)); }
static double gain (double d) { return std::pow (10, d / 20); }
static double lerp (double x, std::initializer_list<std::pair<double, double>> p)
{ auto a = p.begin(); if (x <= a->first) return a->second; for (auto b = a + 1; b != p.end(); a = b++) if (x <= b->first) return a->second + (b->second - a->second) * (x - a->first) / (b->first - a->first); return a->second; }

static std::string quoted (const std::string& s) { return "'" + s + "'"; }
static bool read (const std::string& file, Take& t)
{
    auto* p = popen (("ffmpeg -v error -i " + quoted (file) + " -f f32le -ac 2 -ar 48000 -").c_str(), "r"); float b[8192]; size_t n;
    while ((n = fread (b, 8, 4096, p)) > 0) for (size_t i = 0; i < n; ++i) { t.l.push_back (b[2 * i]); t.r.push_back (b[2 * i + 1]); }
    return pclose (p) == 0 && t.l.size() > (size_t) sr / 2;
}
/** Écart à la note, en cents, sur le premier partiel (le deuxième dans le grave, où le premier est faible). */
static double tuning (const Take& t)
{
    const auto f = 440 * std::pow (2, (t.key - 69) / 12.0) * (t.key < 45 ? 2 : 1); const auto from = (size_t) (0.08 * sr), n = (size_t) ((t.key > 90 ? 0.4 : 1.0) * sr);
    const auto at = [&] (double cents) { const auto w = 2 * pi * f * std::pow (2, cents / 1200) / sr; double re = 0, im = 0; for (size_t i = 0; i < n && from + i < t.l.size(); ++i) { const auto x = (0.5 - 0.5 * std::cos (2 * pi * i / n)) * (t.l[from + i] + t.r[from + i]); re += x * std::cos (w * i); im += x * std::sin (w * i); } return re * re + im * im; };
    double best = -1, where = 0; for (double c = -100; c <= 100; c += 4) if (const auto m = at (c); m > best) { best = m; where = c; } const auto near = where; for (double c = near - 4; c <= near + 4; c += 0.25) if (const auto m = at (c); m > best) { best = m; where = c; }
    return where;
}

int main (int count, char** args)
{
    if (count < 3) { std::puts ("pack <source> <destination>"); return 1; }
    const std::string from = args[1], to = args[2]; const char* names[] { "C", "Cs", "D", "Ds", "E", "F", "Fs", "G", "Gs", "A", "As", "B" };
    const std::array<int, 4> layers { 6, 10, 13, 16 }; const std::array<std::pair<int, int>, 4> velocity { { { 1, 45 }, { 46, 79 }, { 80, 108 }, { 109, 127 } } };
    std::map<std::pair<int, int>, Take> takes;
    for (int s = 0; s < 4; ++s) for (int key = 21; key <= 108; key += 3)
    {
        Take t; t.key = key; t.layer = s; std::string pitch = names[key % 12]; const auto octave = std::to_string (key / 12 - 1); t.name = pitch + octave + "-" + std::to_string (s + 1);
        if (pitch.size() > 1) pitch[1] = '#'; if (! read (from + "/" + pitch + octave + "v" + std::to_string (layers[(size_t) s]) + ".flac", t)) { std::printf ("illisible : %s\n", t.name.c_str()); return 1; }
        // L'attaque : là où le son passe 6 % de la crête, moins deux millisecondes ; ce qui précède n'est que le bruit de la touche.
        double peak = 0; for (size_t i = 0; i < t.l.size(); ++i) peak = std::max ({ peak, std::abs (t.l[i]), std::abs (t.r[i]) });
        size_t on = 0; while (std::max (std::abs (t.l[on]), std::abs (t.r[on])) < 0.06 * peak) ++on; on -= std::min (on, (size_t) 96);
        t.l.erase (t.l.begin(), t.l.begin() + (long) on); t.r.erase (t.r.begin(), t.r.begin() + (long) on); takes[{ s, key }] = std::move (t);
    }
    std::map<int, double> cents;
    for (int key = 21; key <= 108; key += 3)
    {
        // Même réglage pour les quatre forces d'une note : les micros n'ont pas bougé.
        const auto& hard = takes[{ 3, key }]; const auto n = (size_t) (0.5 * sr); auto best = -1e9; auto lag = 0;
        for (int d = -60; d <= 60; ++d) { double sum = 0; for (size_t i = 64; i < n; ++i) sum += hard.l[i] * hard.r[(size_t) ((long) i + d)]; sum *= 1 - 0.001 * std::abs (d); if (sum > best) { best = sum; lag = d; } }
        for (int s = 0; s < 4; ++s)
        {
            auto& t = takes[{ s, key }]; if (lag > 0) t.r.erase (t.r.begin(), t.r.begin() + lag); else if (lag < 0) t.l.erase (t.l.begin(), t.l.begin() - lag); t.l.resize (std::min (t.l.size(), t.r.size())); t.r.resize (t.l.size());
            double ll = 0, rr = 0; for (size_t i = 0; i < n; ++i) { ll += t.l[i] * t.l[i]; rr += t.r[i] * t.r[i]; }
            // Le grave un peu à gauche, l'aigu un peu à droite, sans note qui saute d'un côté.
            const auto lean = lerp (key, { { 21, 1.5 }, { 64, 0 }, { 108, -1.5 } }), fix = (lean - 10 * std::log10 (ll / rr)) / 2; double mm = 0, ss = 0;
            for (size_t i = 0; i < t.l.size(); ++i) { t.l[i] *= gain (fix); t.r[i] *= gain (-fix); if (i < n) { const auto m = t.l[i] + t.r[i], d = t.l[i] - t.r[i]; mm += m * m; ss += d * d; } }
            // Le côté ne dépasse jamais 40 % du centre : la note tient en mono.
            const auto keep = std::min (1.0, std::sqrt (0.4 * mm / ss)); double loud = 0, before = 0;
            for (size_t i = 0; i < t.l.size(); ++i) { const auto m = (t.l[i] + t.r[i]) / 2, d = keep * (t.l[i] - t.r[i]) / 2; t.l[i] = m + d; t.r[i] = m - d; if (i < n) { const auto high = m - 0.97 * before; before = m; loud += 0.25 * m * m + 4 * high * high; } }
            t.loud = 10 * std::log10 (loud / n);
        }
        if (key == 108) { cents[key] = 38; continue; } // trop bref pour être mesuré : valeur donnée par la source
        cents[key] = (tuning (takes[{ 1, key }]) + tuning (takes[{ 2, key }])) / 2;
    }
    // Niveau visé : la courbe naturelle de la troisième force, lissée d'une note à l'autre, la même pour toutes les forces.
    std::map<int, double> aim; for (int key = 21; key <= 108; key += 3) { double sum = 0, w = 0; for (int k = -4; k <= 4; ++k) if (const auto x = key + 3 * k; x >= 21 && x <= 108) { const auto g = 5.0 - std::abs (k); sum += g * takes[{ 2, x }].loud; w += g; } aim[key] = std::max (sum / w, -40.0); }

    std::system (("mkdir -p " + quoted (to)).c_str()); auto* sfz = fopen ((to + "/Grand Piano.sfz").c_str(), "w");
    std::fputs ("// Grand Piano, recorded piano of the Limaille synthesizer.\n// Derived from Salamander Grand Piano by Alexander Holm, from the repository sfzinstruments/SalamanderGrandPiano.\n// License: Creative Commons Attribution 3.0, https://creativecommons.org/licenses/by/3.0/\n// Modified: 4 of the 16 velocities kept, trimmed, shortened with a fade, microphones aligned, recentered, retuned, levels evened, 16 bits.\n", sfz);
    std::mt19937 dice (1); std::uniform_real_distribution<double> unit (-0.5, 0.5); auto seconds = 0.0;
    for (int s = 0; s < 4; ++s)
    {
        std::fprintf (sfz, "<group> lovel=%d hivel=%d\n", velocity[(size_t) s].first, velocity[(size_t) s].second); const auto gap = s == 0 ? 6 : 3;
        for (int key = 21; key <= 108; key += gap)
        {
            auto& t = takes[{ s, key }]; const auto length = std::min (t.l.size(), (size_t) (sr * (s == 0 ? 0.7 : 1.0) * lerp (key, { { 21, 6.5 }, { 60, 5 }, { 84, 3 }, { 108, 1.2 } }))); double peak = 0;
            for (size_t i = 0; i < length; ++i) { const auto x = (double) i / length, in = std::min (1.0, i / 48.0), out = x > 0.55 ? 0.5 + 0.5 * std::cos (pi * (x - 0.55) / 0.45) : 1.0; t.l[i] *= in * out; t.r[i] *= in * out; peak = std::max ({ peak, std::abs (t.l[i]), std::abs (t.r[i]) }); }
            auto* p = popen (("ffmpeg -v error -y -f s16le -ac 2 -ar 48000 -i - -map_metadata -1 -compression_level 12 " + quoted (to + "/" + t.name + ".flac")).c_str(), "w"); const auto up = 0.9 / peak;
            for (size_t i = 0; i < length; ++i) for (auto x : { t.l[i], t.r[i] }) { const auto v = (int16_t) std::clamp (std::lround (x * up * 32767 + unit (dice) + unit (dice)), -32768L, 32767L); fwrite (&v, 2, 1, p); }
            if (pclose (p) != 0) return 1; seconds += length / sr;
            const auto c = cents[key], stretch = std::clamp (0.3 * c, -5.0, 6.0); // un reste d'accord étiré aux deux bouts du clavier
            const auto low = key == 21 ? 0 : key - (gap == 3 ? 1 : 3); const auto last = key + gap > 108; const auto high = last ? 127 : key + (gap == 3 ? 1 : 2);
            std::fprintf (sfz, "<region> sample=%s.flac pitch_keycenter=%d lokey=%d hikey=%d tune=%.2f volume=%.2f\n", t.name.c_str(), key, low, high, stretch - c, aim[key] - t.loud - dB (up) + 12);
        }
    }
    fclose (sfz); std::printf ("%.0f secondes\n", seconds);
}
