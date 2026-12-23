#pragma once
#include "Material.h"
#include "Random.h"
#include <functional>

/** Les sons d'usine des moteurs à enregistrement : tous fabriqués ici, par calcul. Aucun fichier, aucune prise de son. */
namespace limaille
{
/** « was » : le nom d'avant la 0.7, encore écrit dans les projets et les presets enregistrés. « old » : gardé pour eux, absent des menus. */
struct FactorySound { const char* name; bool instrument; const char* was; bool old = false; };
inline constexpr FactorySound factorySounds[] {
    { "Choir", false, "Glass Choir" },
    { "Robot Voice", false, "Rust Talk" },
    { "Bowed Metal", false, "Bowed Girder" },
    { "Low Drone", false, "Slow Furnace" },
    { "Rain Drops", false, "Tuned Rain" },
    { "Electric Hum", false, "Magnet Hum" },
    { "Paper Noise", false, "Paper Storm" },
    { "Metal Hit", false, "Struck Tin" },
    { "Plucked String", false, "Plucked Wire" },
    { "Wood Hit", false, "Hollow Log" },
    { "Drum Kit", false, "Yard Kit" },
    { "Clock Ticks", false, "Broken Clock" },
    { "Tine Piano", true, "Hammered Rods" },
    { "Pipe Organ", true, "Breathing Pipes" },
    { "Synthetic Piano", true, "Club Grand", true },
    { "Grand Piano", true, "Grand Piano" } };
/** Le seul son enregistré : lu dans le dossier du plugin (Import.cpp), pas calculé ici. */
inline constexpr int grandPiano = 15;

namespace detail
{
constexpr double fsr = 48000;
using Track = std::vector<f2>;
inline double sine (double cycles) { return std::sin (6.283185307179586 * (cycles - std::floor (cycles))); }
inline double hann (double x) { return x <= 0 || x >= 1 ? 0.0 : 0.5 - 0.5 * std::cos (6.283185307179586 * x); }
inline double smooth (double x) { x = std::clamp (x, 0.0, 1.0); return x * x * (3 - 2 * x); }
struct Pole { double a = 0, b = 0; /** Résonance à deux pôles, gain 1 au sommet. */ double run (double x, double hz, double wide) { const auto r = std::exp (-3.14159265 * wide / fsr), g = (1 - r * r) * 0.5; const auto y = 2 * r * std::cos (6.283185307179586 * hz / fsr) * a - r * r * b + g * x; b = a; a = y; return y; } };

inline Track blank (double seconds) { return Track ((size_t) (seconds * fsr), f2 (0.0f)); }
inline void add (Track& t, double at, double seconds, const std::function<double (double)>& f, double pan = 0)
{
    const auto from = (int) (at * fsr), n = (int) (seconds * fsr); const auto l = (float) std::sqrt (1 - pan), r = (float) std::sqrt (1 + pan);
    for (int i = 0; i < n; ++i) if (const auto k = (size_t) (from + i); from + i >= 0 && k < t.size()) { const auto v = (float) f (i / fsr); t[k] += f2 { l * v, r * v }; }
}
/** Referme un son continu sur lui-même : sa fin se fond dans son début, la boucle ne s'entend pas. */
inline void close (Track& t, double seconds)
{
    const auto n = (size_t) (seconds * fsr), keep = t.size() - n;
    for (size_t i = 0; i < n; ++i) { const auto x = (float) i / (float) n, a = std::sin (1.5707963f * x), b = std::cos (1.5707963f * x); t[i] = t[i] * f2 (a) + t[keep + i] * f2 (b); }
    t.resize (keep);
}
inline void level (Track& t, double peak)
{ auto top = 1.0e-9f; for (const auto& v : t) top = std::max ({ top, std::abs (v.x), std::abs (v.y) }); for (auto& v : t) v *= f2 ((float) peak / top); }

struct Vowel { double f[3]; };
inline constexpr Vowel vowels[] { { { 310, 870, 2250 } }, { { 480, 900, 2500 } }, { { 750, 1200, 2600 } }, { { 520, 1800, 2550 } }, { { 290, 2250, 3000 } }, { { 420, 1500, 2450 } } };

/** Voix de synthèse : un souffle glottique dans trois résonances qui passent d'une voyelle à l'autre. */
inline void sing (Track& t, double at, double seconds, double hz, const std::function<double (double)>& mouth, double breath, double pan, uint32_t seed, double wobble = 0.006)
{
    Random r { seed }; Pole p[3]; auto phase = r.unit() * 1.0, slow = r.unit() * 10.0; auto last = 0.0;
    add (t, at, seconds, [&] (double s)
    {
        const auto vib = 1 + wobble * smooth ((s - 0.25) * 2) * sine (5.1 * s + slow) + 0.002 * sine (0.7 * s + slow * 3); phase += hz * vib / fsr; phase -= std::floor (phase);
        const auto open = phase < 0.62 ? hann (phase / 0.62 * 0.5) * (1 - smooth ((phase - 0.5) / 0.12)) : 0.0; const auto noise = (2.0 * r.unit() - 1) * breath * (0.3 + 0.7 * open); auto x = open - last; last = open; x = 14 * x + noise;
        const auto m = std::clamp (mouth (s), 0.0, 4.999); const auto i = (int) m; const auto k = m - i; auto y = 0.0; static constexpr double loud[] { 1, 0.6, 0.35 };
        for (int b = 0; b < 3; ++b) y += loud[b] * p[b].run (x, vowels[i].f[b] + k * (vowels[i + 1].f[b] - vowels[i].f[b]), 70 + 40 * b);
        return y * smooth (s / 0.05) * smooth ((seconds - s) / 0.08);
    }, pan);
}

/** Corde ou lame pincée : une ligne à retard qui s'amortit. */
inline std::vector<double> string (double hz, double seconds, double bright, double fade, uint32_t seed)
{
    Random r { seed }; const auto period = fsr / hz; const auto n = (int) period; std::vector<double> line ((size_t) n + 2), out ((size_t) (seconds * fsr)); auto soft = 0.0;
    for (auto& v : line) { soft += bright * ((2.0 * r.unit() - 1) - soft); v = soft; }
    auto mean = 0.0; for (const auto v : line) mean += v / (double) line.size(); for (auto& v : line) v -= mean;
    // Le retard entier, plus un passe-tout pour la fraction : la corde reste juste. L'amortissement compte pour (1 - b) échantillon.
    const auto b = 0.5 + 0.45 * bright, need = period - (1 - b); const auto whole = (int) (need - 0.3); const auto part = need - whole, a = (1 - part) / (1 + part), keep = std::pow (0.001, 1 / (fade * hz)); auto at = 0; auto before = 0.0, in = 0.0, held = 0.0;
    for (auto& o : out) { const auto x = line[(size_t) at], damp = keep * (b * x + (1 - b) * before); before = x; held = a * (damp - held) + in; in = damp; line[(size_t) at] = held; at = (at + 1) % whole; o = x; }
    return out;
}

/** Percussion à partiels libres. */
inline void strike (Track& t, double at, double hz, std::initializer_list<std::array<double, 3>> partials, double seconds, double pan, double gain)
{ for (const auto& q : partials) { const auto ratio = q[0], loud = q[1], fade = q[2]; add (t, at, seconds, [=] (double s) { return gain * loud * sine (hz * ratio * s) * std::exp (-6.9 * s / fade) * smooth (s / 0.0008); }, pan); } }

inline Track soundOf (int which)
{
    Random r { 77u + (uint32_t) which * 977u }; Track t;
    switch (which)
    {
        case 0: // Glass Choir : neuf voix sur la même note, chacune avec sa bouche et sa place
            t = blank (6.5); for (int v = 0; v < 9; ++v) { const auto slow = 0.11 + 0.05 * v; sing (t, 0, 6.5, 261.6256 * std::exp2 ((r.unit() - 0.5) * 0.02) * (v % 3 == 2 ? 2 : 1), [=] (double s) { return 2 + 1.4 * sine (slow * s + v * 0.37); }, 0.25, 0.85 * (v / 4.0 - 1), 100u + (uint32_t) v); } close (t, 1.2); break;
        case 1: // Rust Talk : une phrase sans mots
        {
            t = blank (4); double at = 0.02; const double tones[] { 131, 147, 124, 165, 139, 117, 156, 131, 110 }; for (int k = 0; k < 9; ++k) { const auto length = 0.22 + 0.24 * r.unit(), a = 5.0 * r.unit(), b = 5.0 * r.unit(); sing (t, at, length, tones[k], [=] (double s) { return a + (b - a) * smooth (s / length * 1.4); }, 0.5, 0, 300u + (uint32_t) k, 0.01);
                if (k % 2) { auto low = 0.0; add (t, at - 0.05, 0.07, [&, low] (double s) mutable { const auto w = 2.0 * r.unit() - 1; low += 0.45 * (w - low); return 0.09 * (w - low) * hann (s / 0.07); }); } at += length + 0.03 + 0.05 * r.unit(); }
            break;
        }
        case 2: // Bowed Girder : une scie frottée dans un corps de métal
        {
            t = blank (6); for (int side = 0; side < 2; ++side) { Pole body[6]; auto phase = 0.0, low = 0.0; const double tuned[] { 210, 437, 688, 1240, 2130, 3350 }; const auto off = side * 0.31; add (t, 0, 6, [&] (double s) { const auto rub = 1 + 0.0035 * sine (4.7 * s + off) + 0.0012 * (2 * r.unit() - 1); phase += 130.8128 * rub / fsr; phase -= std::floor (phase); low += 0.35 * ((2 * phase - 1) + 0.25 * (2 * r.unit() - 1) * (phase < 0.2) - low); auto y = 0.25 * low; for (int b = 0; b < 6; ++b) y += body[b].run (low, tuned[b] * (1 + 0.01 * side), 30 + 14 * b) * (1.4 - 0.15 * b); return y * (0.8 + 0.2 * sine (0.5 * s + off)); }, side ? 0.7 : -0.7); } close (t, 1); break;
        }
        case 3: // Slow Furnace : braises graves et souffle qui tourne
        {
            t = blank (8.5); for (int v = 0; v < 14; ++v) { const auto hz = 65.4064 * (1 + v % 7) * (1 + 0.004 * (r.unit() - 0.5)), slow = 0.08 + 0.2 * r.unit(), from = r.unit() * 1.0; add (t, 0, 8.5, [=] (double s) { const auto b = 0.5 + 0.5 * sine (slow * s + from); return b * b * sine (hz * s + from + 0.4 * sine (hz * 0.5 * s)) / (1 + v % 7); }, 1.6 * r.unit() - 0.8); }
            for (int side = 0; side < 2; ++side) { Pole p; add (t, 0, 8.5, [&] (double s) { return 3.0 * p.run (2.0 * r.unit() - 1, 420 * std::exp2 (1.3 * sine (0.12 * s + side * 0.3)), 160); }, side ? 0.9 : -0.9); } close (t, 1.5); break;
        }
        case 4: // Tuned Rain : gouttes accordées sur une gamme ouverte
        {
            t = blank (7); const int scale[] { 0, 7, 12, 14, 19, 24, 26, 31 }; for (int k = 0; k < 90; ++k) { const auto hz = 261.6256 * std::exp2 (scale[(int) (r.unit() * 7.99f)] / 12.0), at = r.unit() * 6.4, loud = 0.2 + 0.8 * r.unit() * r.unit(); const auto fade = 0.15 + 0.5 * r.unit(); add (t, at, fade, [=] (double s) { return loud * sine (hz * s * (1 + 0.25 * std::exp (-s * 220)) ) * std::exp (-6 * s / fade) * smooth (s / 0.001) * smooth ((fade - s) / 0.02); }, 1.7 * r.unit() - 0.85); } close (t, 0.9); break;
        }
        case 5: // Magnet Hum : bobines presque accordées
            t = blank (6); for (int v = 0; v < 10; ++v) { const auto h = 1 + v % 5 * 2; const auto side = v < 5 ? -0.6 : 0.6; const auto hz = 65.4064 * h * (1 + 0.0015 * (v - 4.5)); const auto from = r.unit() * 1.0; add (t, 0, 6, [=] (double s) { const auto m = sine (hz * s + from + 0.12 * sine (3.0 * hz * s)); return m * (0.65 + 0.35 * sine ((0.2 + 0.07 * v) * s + from)) / std::sqrt (h); }, side); } close (t, 1); break;
        case 6: // Paper Storm : froissements serrés, sans hauteur
            t = blank (6); for (int k = 0; k < 420; ++k) { const auto hz = 700 * std::exp2 (3.2 * r.unit()), wide = hz * (0.15 + 0.5 * r.unit()), length = 0.01 + 0.09 * r.unit(), loud = r.unit() * 1.0; Pole p; add (t, r.unit() * 5.9, length, [&, p] (double s) mutable { return 5 * loud * loud * p.run (2.0 * r.unit() - 1, hz, wide) * hann (std::pow (s / length, 0.4)); }, 1.8 * r.unit() - 0.9); } close (t, 0.5); break;
        case 7: // Struck Tin : une plaque de tôle, partiels de métal
            t = blank (4); strike (t, 0, 261.6256, { { 0.5, 0.35, 3.8 }, { 1, 1, 3.2 }, { 1.003, 0.5, 2.9 }, { 2.41, 0.6, 2.1 }, { 3.87, 0.45, 1.5 }, { 5.12, 0.35, 1.1 }, { 6.93, 0.25, 0.7 }, { 9.4, 0.2, 0.4 } }, 4, -0.15, 1); strike (t, 0.0004, 262.4, { { 2.43, 0.4, 1.9 }, { 4.02, 0.3, 1.2 }, { 5.6, 0.2, 0.8 } }, 4, 0.5, 1); break;
        case 8: // Plucked Wire
        { t = blank (3.5); const auto a = string (130.8128, 3.5, 0.75, 3.2, 11), b = string (131.05, 3.5, 0.6, 2.8, 12); for (size_t i = 0; i < t.size(); ++i) { const auto end = smooth ((3.5 - (double) i / fsr) / 0.2); t[i] = f2 { (float) (end * (a[i] + 0.4 * b[i])), (float) (end * (0.4 * a[i] + b[i])) }; } break; }
        case 9: // Hollow Log : un corps de bois frappé
            t = blank (0.9); strike (t, 0, 261.6256, { { 1, 1, 0.32 }, { 2.76, 0.4, 0.14 }, { 5.4, 0.2, 0.07 } }, 0.9, 0, 1); { auto low = 0.0; add (t, 0, 0.02, [&] (double s) { low += 0.3 * ((2.0 * r.unit() - 1) - low); return 0.8 * low * (1 - s / 0.02); }); } break;
        case 10: case 11: // Yard Kit : huit coups réguliers, une mesure à 120 ; Broken Clock : seize petits rouages
        {
            t = blank (2); const auto kick = [&] (double at) { add (t, at, 0.24, [] (double s) { return 1.1 * sine (48 * s + 1.9 * (1 - std::exp (-s * 32))) * std::exp (-s * 13) * smooth ((0.24 - s) / 0.02); }); };
            const auto hiss = [&] (double at, double hz, double wide, double length, double loud, double pan) { Pole p, q; add (t, at, length, [&, p, q] (double s) mutable { const auto w = 2.0 * r.unit() - 1; return loud * (p.run (w, hz, wide) + 0.6 * q.run (w, hz * 1.7, wide)) * std::exp (-5 * s / length) * smooth (s / 0.0006) * smooth ((length - s) / 0.006); }, pan); };
            if (which == 10)
            {
                kick (0); hiss (0.25, 8200, 5000, 0.07, 1.1, 0.3); hiss (0.5, 1700, 2600, 0.2, 1.5, 0); add (t, 0.5, 0.15, [] (double s) { return 0.55 * sine (185 * s) * std::exp (-s * 30) * smooth ((0.15 - s) / 0.02); }); hiss (0.75, 8200, 5000, 0.05, 0.9, 0.3);
                strike (t, 1, 392, { { 1, 0.5, 0.18 }, { 2.7, 0.3, 0.1 } }, 0.24, -0.4, 1); kick (1.25); hiss (1.5, 1500, 2600, 0.2, 1.5, 0); hiss (1.75, 6400, 5000, 0.22, 1.2, 0.3);
            }
            else for (int k = 0; k < 16; ++k) { const auto at = k * 0.125, hz = 900 * std::exp2 (2.0 * r.unit()); strike (t, at, hz, { { 1, 0.6, 0.05 }, { 2.3 + r.unit(), 0.4, 0.03 }, { 5.1, 0.2, 0.02 } }, 0.1, 1.4 * r.unit() - 0.7, k % 4 == 0 ? 1.3 : 0.4 + 0.5 * r.unit()); if (k % 3 == 0) hiss (at, 5200, 3000, 0.05, 1.2, -0.3); if (k % 8 == 0) add (t, at, 0.1, [] (double s) { return 0.7 * sine (95 * s) * std::exp (-s * 40); }); }
            break;
        }
        default: break;
    }
    level (t, 0.8); return t;
}

/** Instruments d'usine : une prise calculée toutes les six ou sept notes, deux forces de frappe. */
inline void instrumentOf (int which, Material& m)
{
    const auto rods = which == 12; const int roots[] { 36, 43, 50, 57, 64, 71, 78, 85, 92 }; const auto count = 9;
    for (int k = 0; k < count; ++k)
        for (int hard = 0; hard < (rods ? 2 : 1); ++hard)
        {
            const auto hz = 440 * std::exp2 ((roots[k] - 69) / 12.0); Track t; Zone z; Random r { 900u + (uint32_t) (k * 2 + hard) };
            if (rods)
            {
                // Tige frappée par un marteau : partiels légèrement étirés, l'aigu s'éteint d'abord, la force ouvre le timbre.
                const auto length = 4.5 - 0.3 * k; t = blank (length);
                for (int h = 1; h < 18 && hz * h < 14000; ++h) { const auto real = hz * h * std::sqrt (1 + 0.00045 * h * h), loud = std::pow (h, hard ? -0.9 : -1.7) * std::abs (std::sin (0.43 * h + 0.5)), fade = length * 0.9 / (1 + 0.28 * h), from = r.unit() * 0.02; for (int side = 0; side < 2; ++side) add (t, 0, length, [=] (double s) { return loud * sine (real * (1 + 0.0004 * side) * s + from) * (0.7 * std::exp (-6.9 * s / fade) + 0.3 * std::exp (-22 * s / fade)) * smooth (s / 0.0012) * smooth ((length - s) / 0.1); }, side ? 0.45 : -0.45); }
                auto low = 0.0; add (t, 0, 0.03, [&] (double s) { low += (hard ? 0.5 : 0.15) * ((2.0 * r.unit() - 1) - low); return (hard ? 0.35 : 0.2) * low * (1 - s / 0.03); });
                level (t, 0.8); z.lowVelocity = hard ? 81 : 0; z.highVelocity = hard ? 127 : 80; z.gain = hard ? 1.0f : 0.75f;
            }
            else
            {
                // Tuyaux : fondamentale ronde, un souffle accordé, battement lent. Boucle entière.
                t = blank (3.6); for (int side = 0; side < 2; ++side) { Pole p; const auto from = r.unit() * 1.0; add (t, 0, 3.6, [&] (double s) { const auto w = 1 + 0.001 * sine (4.3 * s + from); return sine (hz * w * s) + 0.32 * sine (3 * hz * s + from) + 0.12 * sine (2 * hz * s) + 0.07 * sine (5 * hz * s) + 1.3 * p.run (2.0 * r.unit() - 1, hz * 2, 60 + hz * 0.1); }, side ? 0.5 : -0.5); }
                close (t, 0.6); level (t, 0.7); z.loop = true; z.loopStart = 0; z.loopEnd = (int) t.size();
            }
            z.clip = Clip::make (t, fsr); z.root = (float) roots[k]; z.lowKey = k == 0 ? 0 : roots[k] - 3; z.highKey = k == count - 1 ? 127 : roots[k] + 3; m.zones.push_back (std::move (z));
        }
    m.instrument = true;
}
}

namespace detail
{
/** Couleur de la table d'harmonie : des bosses et des creux lisses le long du spectre, propres à chaque côté. Les mêmes pour toutes les notes, comme un vrai meuble. */
inline double board (double hz, int side)
{
    const auto at = 5.0 * std::log2 (std::max (hz, 30.0) / 30.0), k = std::floor (at), m = smooth (at - k);
    const auto dice = [side] (double i) { auto x = (uint32_t) (int) i * 374761393u + (uint32_t) (side + 5) * 668265263u; x = (x ^ (x >> 13)) * 1274126177u; x ^= x >> 16; return x / 4294967296.0 * 2 - 1; };
    return std::pow (10.0, (3.2 * ((1 - m) * dice (k) + m * dice (k + 1))) / 20);
}

/** Piano : un marteau de feutre frappe trois cordes presque accordées. Chaque partiel est une rotation dans le plan complexe, quatre à la fois :
    les trois cordes, plus leur vibration dans l'autre sens, qui s'éteint bien plus lentement. Rien n'est enregistré. */
inline void pianoOf (Material& m)
{
    constexpr int lowest = 24, apart = 6, count = 14; constexpr double forces[] { 0.32, 0.66, 1.0 };
    for (int k = 0; k < count; ++k) for (int layer = 0; layer < 3; ++layer)
    {
        const auto note = lowest + k * apart; const auto hz = 440 * std::exp2 ((note - 69) / 12.0), force = forces[layer], high = std::clamp ((note - 36) / 60.0, 0.0, 1.0);
        const auto seconds = 3.0 * std::exp2 (-1.4 * high), stiff = 1.1e-4 * std::exp2 ((note - 36) / 9.5) + 1.0e-4 * std::exp2 ((36 - note) / 10.0), ring = 14 * std::exp2 (-(note - 36) / 22.0);
        auto t = blank (seconds); const auto n = (int) t.size(); Random r { 4000u + (uint32_t) (k * 3 + layer) };
        // Le feutre s'écrase sous la force : le choc dure moins longtemps et contient plus d'aigu.
        const auto felt = (900 + 3900 * force * force) * std::exp2 (0.9 * high), struck = 0.121 + 0.03 * high; const auto wide = note < 40 ? 2 : 3;
        for (int h = 1; h < 90; ++h)
        {
            const auto real = hz * h * std::sqrt ((1 + stiff * h * h) / (1 + stiff)); if (real > 15500) break;
            const auto place = std::sin (3.14159265 * h * struck), loud = (0.12 + std::abs (place)) * std::pow (h, -0.55) / (1 + std::pow (real / felt, 2.2)) * std::min (1.0, 0.35 + real / 260);
            if (loud < 2.0e-5) continue;
            const auto fast = 6.9078 / (ring / (1 + std::pow (real / 2300, 1.25)) + 0.05), slow = fast * 0.28; const double off[] { -0.31, 0.04, 0.37, 0.12 }, share[] { 0.32, 0.36, 0.32, 0.16 };
            const auto lean = 0.95 * (2 * r.unit() - 1); float c[4], s[4], x[4], y[4], gl[4], gr[4]; const auto left = board (real, 0), right = board (real, 1);
            for (int v = 0; v < 4; ++v)
            {
                const auto w = 6.283185307179586 * real * std::exp2 ((off[v] + 0.12 * (r.unit() - 0.5)) / 1200) / fsr, fade = std::exp (-(v == 3 ? slow : fast * (1 + 0.12 * (v - 1))) / fsr), from = (place < 0 ? 3.14159265 : 0.0) + 0.5 * (r.unit() - 0.5) * std::min (1.0, h / 6.0), g = v < wide || v == 3 ? loud * share[v] : 0.0;
                c[v] = (float) (fade * std::cos (w)); s[v] = (float) (fade * std::sin (w)); x[v] = (float) (g * std::sin (from)); y[v] = (float) (g * std::cos (from)); const auto pan = v == 3 ? 0.0 : 0.22 * (v - 1); gl[v] = (float) (left * std::sqrt (1 - pan)); gr[v] = (float) (right * std::sqrt (1 + pan));
            }
            f4 re, im, cs, sn, l, rr; std::memcpy (&cs, c, 16); std::memcpy (&sn, s, 16); std::memcpy (&re, x, 16); std::memcpy (&im, y, 16); std::memcpy (&l, gl, 16); std::memcpy (&rr, gr, 16);
            const auto last = std::min (n, (int) (fsr * 11 / slow)); const auto near = (float) std::cos (lean), far = (float) std::sin (lean); // chaque partiel arrive un peu décalé d'une oreille à l'autre
            for (int i = 0; i < last; ++i) { t[(size_t) i] += f2 { sum (re * l), near * sum (re * rr) + far * sum (im * rr) }; const auto next = re * cs + im * sn; im = im * cs - re * sn; re = next; }
        }
        auto top = 0.0; for (int i = 0; i < std::min (n, 9600); ++i) top += t[(size_t) i].x * t[(size_t) i].x + t[(size_t) i].y * t[(size_t) i].y; const auto body = std::sqrt (0.5 * top / 9600);
        // Le bois et la mécanique : quelques résonances sourdes, puis le contact du feutre.
        for (int side = 0; side < 2; ++side)
        {
            constexpr int span = 7200; Pole wood[4], tick; const double tuned[] { 94, 171, 288, 455 }; auto low = 0.0, a = 1.0e-9, b = 1.0e-9; std::vector<double> knock (span), snap (span);
            for (int i = 0; i < span; ++i)
            {
                const auto s = i / fsr, w = 2.0 * r.unit() - 1, hit = hann (s / 0.004) * (0.6 + 1.2 * low); low += 0.4 * (w - low); auto& v = knock[(size_t) i];
                for (int q = 0; q < 4; ++q) v += wood[q].run (hit, tuned[q] * (1 + 0.03 * side), 14 + 6 * q) * (1 - 0.15 * q);
                snap[(size_t) i] = tick.run (w * std::exp (-s * 420) * smooth (s / 0.0004), 3300 * (1 + 0.1 * side), 2600); if (i < 2400) { a += v * v; b += snap[(size_t) i] * snap[(size_t) i]; }
            }
            const auto ka = body * (0.13 + 0.2 * high) * (0.7 + 0.3 * force) / std::sqrt (a / 2400), kb = body * (0.035 + 0.16 * high) * force * force / std::sqrt (b / 2400);
            for (int i = 0; i < std::min (n, span); ++i) { const auto v = (float) (ka * knock[(size_t) i] + kb * snap[(size_t) i]); t[(size_t) i] += side ? f2 { 0.0f, v } : f2 { v, 0.0f }; }
        }
        for (int i = 0; i < n; ++i) { const auto s = i / fsr; t[(size_t) i] *= f2 ((float) (smooth (s / 0.0007) * smooth ((seconds - s) / (0.3 * seconds)))); }
        // Niveau réglé sur le corps de la note, pas sur sa pointe : les touches voisines sonnent aussi fort.
        auto power = 0.0; for (int i = 0; i < std::min (n, 14400); ++i) power += 0.5 * (t[(size_t) i].x * t[(size_t) i].x + t[(size_t) i].y * t[(size_t) i].y); const auto gain = 0.11 / std::sqrt (power / 14400); for (auto& v : t) v *= f2 ((float) gain);
        Zone z; z.clip = Clip::make (t, fsr); z.root = (float) note; z.lowKey = k == 0 ? 0 : note - 3; z.highKey = k == count - 1 ? 127 : note + 2; z.lowVelocity = layer == 0 ? 0 : layer == 1 ? 58 : 98; z.highVelocity = layer == 0 ? 57 : layer == 1 ? 97 : 127; z.gain = layer == 0 ? 0.62f : layer == 1 ? 0.8f : 1.0f; m.zones.push_back (std::move (z));
    }
    m.instrument = true;
}
}

inline std::shared_ptr<const Material> buildSound (int which)
{
    auto m = std::make_shared<Material>(); m->name = factorySounds[which].name;
    if (which == 14) detail::pianoOf (*m); else if (factorySounds[which].instrument) detail::instrumentOf (which, *m);
    else { Zone z; z.clip = Clip::make (detail::soundOf (which), detail::fsr); m->zones.push_back (std::move (z)); constexpr float roots[] { 60, 48, 48, 36, 60, 36, 60, 60, 48, 60, 60, 60 }; m->root = roots[which]; m->hasLoop = which < 7 && which != 1; }
    m->finish(); return m;
}
/** Rang d'un son d'usine, -1 s'il n'existe pas. */
inline int soundNamed (const std::string& name) { for (int i = 0; i < (int) std::size (factorySounds); ++i) if (name == factorySounds[i].name || name == factorySounds[i].was) return i; return -1; }
}
