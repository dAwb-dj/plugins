#include "../source/VoiceAnalysis.h"
#include "../source/VoiceEngine.h"
#include "../source/Tempo.h"
#include <cstdio>
#include <functional>
using namespace luette;

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "OK   " : "ECHEC", what); failures += ! ok; }
static bool near (double a, double b, double tol) { return std::abs (a - b) <= tol; }

using Mono = std::vector<float>;
struct Stereo { Mono l, r; };
static Mono make (double sr, double seconds, const std::function<double (double)>& w)
{ Mono v ((size_t) (sr * seconds)); for (size_t i = 0; i < v.size(); ++i) v[i] = (float) w ((double) i / sr); return v; }
static Mono sine (double sr, double hz, double peakDb, double seconds)
{ return make (sr, seconds, [=] (double t) { return std::pow (10, peakDb / 20) * std::sin (2 * pi * hz * t); }); }

static Settings neutral()
{ Settings s; s.cleanOn = s.compOn = s.toneOn = s.shineOn = false; return s; }

static Stereo render (double sr, const Mono& x, const Settings& s, VoiceEngine::Meter* worst = nullptr, size_t block = 64)
{
    VoiceEngine e; e.prepare (sr); Stereo out { x, x };
    for (size_t i = 0; i < x.size(); ++i)
    {
        if (i % block == 0) e.beginBlock (s);
        float f[2] { x[i], x[i] }; const auto m = e.process (f); out.l[i] = f[0]; out.r[i] = f[1];
        if (worst && i > x.size() / 4) { worst->sib = std::max (worst->sib, m.sib); worst->peaks = std::max (worst->peaks, m.peaks); worst->body = std::max (worst->body, m.body); }
    }
    return out;
}
static double rmsDb (const Mono& v, double from, double to)
{ double s = 0; const auto a = (size_t) ((double) v.size() * from), b = (size_t) ((double) v.size() * to); for (size_t i = a; i < b; ++i) s += (double) v[i] * v[i]; return 10 * std::log10 (s / (double) (b - a) + 1e-20); }
static double tone (const Mono& v, double sr, double hz)
{
    double re = 0, im = 0, sum = 0; const auto a = v.size() / 2;
    for (size_t i = a; i < v.size(); ++i) { const auto w = 0.5 - 0.5 * std::cos (2 * pi * (double) (i - a) / (double) (v.size() - a)), t = 2 * pi * hz * (double) i / sr; re += w * v[i] * std::cos (t); im += w * v[i] * std::sin (t); sum += w; }
    return 20 * std::log10 (2 * std::sqrt (re * re + im * im) / sum + 1e-12);
}

// Propreté : part du signal, en dB, qui n'est pas un simple changement de niveau par trame et par petite zone de fréquence.
// Un son « bitcrusher » la fait tomber. Deux zones : 1 à 5 kHz, et au-delà.
static std::pair<double, double> purity (double sr, const Mono& x, const Mono& y, size_t late)
{
    const auto n = denoiserSize (sr) * 2; Fourier f; f.prepare (n);
    std::vector<std::complex<float>> a ((size_t) n), b ((size_t) n); double kept[2] { 1e-12, 1e-12 }, dirt[2] { 1e-12, 1e-12 };
    for (size_t s = (size_t) sr; s + late + (size_t) n < x.size(); s += (size_t) n / 2)
    {
        for (size_t i = 0; i < (size_t) n; ++i) { const auto w = (float) (0.5 - 0.5 * std::cos (2 * pi * (double) i / n)); a[i] = w * x[s + i]; b[i] = w * y[s + i + late]; }
        f.run (a.data(), false); f.run (b.data(), false);
        for (size_t k = 7; k + 7 < (size_t) n / 2; k += 7)
        {
            const auto hz = (double) k * sr / n; if (hz < 1000 || hz > 16000) continue;
            std::complex<double> cross = 0; double in = 1e-12, out = 0;
            for (size_t j = k; j < k + 7; ++j) { cross += std::complex<double> (b[j]) * std::conj (std::complex<double> (a[j])); in += std::norm (a[j]); out += std::norm (b[j]); }
            const auto zone = hz < 5000 ? 0 : 1; kept[zone] += out; dirt[zone] += std::max (0.0, out - std::norm (cross) / in);
        }
    }
    return { 10 * std::log10 (kept[0] / dirt[0]), 10 * std::log10 (kept[1] / dirt[1]) };
}

// Voix de synthèse : voyelle à une hauteur donnée, un « s » et un silence avec souffle, une fois par seconde.
static Mono voice (double sr, double seconds, double pitch, double hissHz, double noiseDb, double gain = 1)
{
    unsigned seed = 7; double phase = 0; Biquad a, b; a.set (Biquad::highPass (sr, hissHz * 0.85, 2)); b.set (Biquad::lowPass (sr, hissHz * 1.15, 2));
    return make (sr, seconds, [=] (double t) mutable
    {
        seed = seed * 1664525u + 1013904223u; const auto w = (double) seed / 2147483648.0 - 1; const auto at = std::fmod (t, 1.0);
        phase += pitch * (1 + 0.15 * std::sin (2 * pi * 0.4 * t) + 0.15) / sr;
        double v = 0; for (int h = 1; h < 14; ++h) v += 0.22 / h * std::sin (2 * pi * h * phase);
        const auto s = b.process (a.process (w, 0), 0);
        return gain * ((at < 0.55 ? v : at < 0.7 ? 0.5 * s : 0) + std::pow (10, noiseDb / 20) * w);
    });
}

int main()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("-- %.0f Hz, latence %.2f ms\n", sr, VoiceEngine::fixedLatency * 1000 / sr);
        {
            const auto in = voice (sr, 2, 150, 7000, -60, 0.5); const auto out = render (sr, in, neutral()); const auto d = (size_t) VoiceEngine::latencyFor (neutral(), sr);
            auto flat = true; for (double hz : { 60., 200., 1000., 8000., 17000. }) flat &= near (tone (render (sr, sine (sr, hz, -12, 1), neutral()).l, sr, hz), -12, 0.1);
            double err = 0; for (size_t i = d; i < in.size(); ++i) err += std::pow (out.l[i] - in[i - d], 2);
            check (flat && 10 * std::log10 (err / (double) in.size()) < -45, "Tout coupé : signal intact, latence exacte");
        }
        {
            auto s = neutral(); s.cleanOn = true; s.cutHz = 100;
            check (near (tone (render (sr, sine (sr, 100, -12, 1), s).l, sr, 100), -15, 0.3) && tone (render (sr, sine (sr, 50, -12, 1), s).l, sr, 50) < -34, "Coupe-bas : -3 dB à la fréquence, 24 dB par octave");
            s.cutHz = 50; s.sib = 0; s.gateDb = -45; s.gateDepth = 40; s.gate = { 1, 110, 60, 5, 3 }; // l'ancienne gate, franche
            const auto x = make (sr, 4, [] (double t) { return (std::fmod (t, 2) < 1 ? 0.25 : 0.0015) * std::sin (2 * pi * 440 * t); });
            const auto y = render (sr, x, s).l;
            const auto late = VoiceEngine::latencyFor (s, sr) / sr;
            const auto gap = [&] (const Mono& m, double a, double b) { return rmsDb (m, (a + late) / 4, (b + late) / 4); };
            const auto clean = [&] (const Mono& m, double a, double b) { return rmsDb (m, a / 4, b / 4); };
            check (near (gap (y, 0.2, 0.96) - clean (x, 0.2, 0.96), 0, 0.2) && near (gap (y, 1.7, 1.96) - clean (x, 1.7, 1.96), -40, 1), "Gate : 40 dB de moins entre les phrases, voix intacte");

            // Réglages par défaut : expandeur doux, -15 dB, et une syllabe faible juste au-dessus du seuil n'est pas mangée.
            auto soft = s; soft.gateDepth = Settings().gateDepth; soft.gate = {};
            const auto syllable = make (sr, 4, [] (double t) { const auto p = std::fmod (t, 2); return (p < 0.02 ? 0.0015 : p < 0.12 ? 0.012 : p < 1 ? 0.25 : 0.0015) * std::sin (2 * pi * 440 * t); });
            const auto z = render (sr, syllable, soft).l; const auto lateSoft = VoiceEngine::latencyFor (soft, sr) / sr;
            const auto at = [&] (const Mono& m, double a, double b, double shift) { return rmsDb (m, (a + shift) / 4, (b + shift) / 4); };
            const auto onset = at (z, 2.025, 2.045, lateSoft) - at (syllable, 2.025, 2.045, 0);
            std::printf ("       gate douce : pause %.1f dB, début de syllabe faible %.2f dB\n", at (z, 1.8, 1.98, lateSoft) - at (syllable, 1.8, 1.98, 0), onset);
            check (near (at (z, 1.8, 1.98, lateSoft) - at (syllable, 1.8, 1.98, 0), -15, 1.2) && onset > -1, "Gate douce : -15 dB entre les phrases, syllabe faible intacte grâce à l'anticipation");
            auto blind = soft; blind.gate.lookMs = 0; blind.gate.attackMs = 10;
            const auto w = render (sr, syllable, blind).l;
            check (at (w, 2.025, 2.045, VoiceEngine::latencyFor (blind, sr) / sr) - at (syllable, 2.025, 2.045, 0) < onset - 1, "Gate : sans anticipation, la syllabe faible perd son début");
        }
        {
            // Écoute : on n'entend que ce que retire le de-esser.
            auto s = neutral(); s.cleanOn = true; s.cutHz = 40; s.sib = 1; s.sibHz = 7000; s.listenSib = true;
            const auto x = make (sr, 1, [] (double t) { return 0.5 * std::sin (2 * pi * 300 * t) + 0.5 * std::sin (2 * pi * 7500 * t); });
            const auto heard = render (sr, x, s).l; const auto heardS = tone (heard, sr, 7500), heardLow = tone (heard, sr, 300);
            std::printf ("       écoute de-esser : s %.1f dB, grave %.1f dB\n", heardS, heardLow);
            check (heardS > -20 && heardLow < heardS - 25, "Écoute du de-esser : les s retirés, presque rien du grave");
        }
        {
            // Débruitage : le bruit appris sur un extrait, puis retiré, pause comme voyelle.
            const auto x = voice (sr, 8, 150, 7000, -42, 0.5), pure = voice (sr, 8, 150, 7000, -200, 0.5); const auto f = analyseVoice (x, x.size(), sr);
            check (f.noise.known() && near (f.noise.at (1000), f.noise.at (8000), 2.5), "Bruit : couleur apprise");
            VoiceEngine e; e.prepare (sr); e.setProfile (f.noise); auto s = neutral(); s.cleanOn = true; s.cutHz = 40; s.sib = 0; s.denoise = 0.8f;
            Mono y (x.size()), z (x.size()); for (size_t i = 0; i < x.size(); ++i) { if (i % 64 == 0) e.beginBlock (s); float v[2] { x[i], x[i] }; e.process (v); y[i] = v[0]; }
            const auto d = (size_t) e.latency(); for (size_t i = 0; i + d < x.size(); ++i) z[i] = y[i + d];
            const auto span = [&] (const Mono& m, double from, double to) { return rmsDb (m, (5 + from) / 8, (5 + to) / 8); };
            std::printf ("       bruit %.1f -> %.1f dB, voyelle %.2f dB, s %.2f dB, retard %.1f ms\n", span (x, 0.8, 0.95), span (z, 0.8, 0.95), span (z, 0.1, 0.5) - span (pure, 0.1, 0.5), span (z, 0.58, 0.68) - span (pure, 0.58, 0.68), (double) d * 1000 / sr);
            check (span (z, 0.8, 0.95) < span (x, 0.8, 0.95) - 16, "Débruitage : au moins 16 dB de moins dans les pauses");
            check (near (span (z, 0.1, 0.5), span (pure, 0.1, 0.5), 0.5) && near (span (z, 0.58, 0.68), span (pure, 0.58, 0.68), 1), "Débruitage : voix préservée et alignée");
            {
                auto l = s; l.listenNoise = true; VoiceEngine q; q.prepare (sr); q.setProfile (f.noise);
                Mono h (x.size()); for (size_t i = 0; i < x.size(); ++i) { if (i % 64 == 0) q.beginBlock (l); float v[2] { x[i], x[i] }; q.process (v); h[i] = v[0]; }
                Mono hz (x.size()); for (size_t i = 0; i + d < x.size(); ++i) hz[i] = h[i + d];
                std::printf ("       écoute débruitage : pause %.1f dB (bruit %.1f), voyelle %.1f dB (voix %.1f)\n", span (hz, 0.8, 0.95), span (x, 0.8, 0.95), span (hz, 0.1, 0.5), span (pure, 0.1, 0.5));
                check (near (span (hz, 0.8, 0.95), span (x, 0.8, 0.95), 1.5) && span (hz, 0.1, 0.5) < span (pure, 0.1, 0.5) - 20, "Écoute du débruitage : le bruit retiré, pas la voix");
            }
        }
        {
            auto s = neutral(); s.cleanOn = true; s.cutHz = 40; s.sib = 0.5f; s.sibHz = 6000; VoiceEngine::Meter loudS, softS, vowel;
            render (sr, sine (sr, 8000, -12, 1), s, &loudS); render (sr, sine (sr, 8000, -36, 1), s, &softS);
            render (sr, make (sr, 1, [] (double t) { double v = 0; for (int h = 1; h < 14; ++h) v += 0.2 / h * std::sin (2 * pi * 200 * h * t); return v; }), s, &vowel);
            check (near (loudS.sib, 6, 0.3) && near (softS.sib, 6, 0.3), "Sifflantes : même action, fort ou faible");
            check (vowel.sib < 0.01f, "Sifflantes : voyelles intactes");
            s.sibHz = 7500; const auto lost = [&] (double hz) { return tone (render (sr, sine (sr, hz, -12, 1), s).l, sr, hz) + 12; };
            std::printf ("       de-esser a 7,5 kHz : %.1f dB au centre, %.1f dB a 16 kHz\n", lost (7500), lost (16000));
            check (near (lost (7500), -6, 0.3) && lost (16000) > -1.5, "Sifflantes : seule la bande des S est creusée, l'air reste");
        }
        {
            auto s = neutral(); s.compOn = true; std::array<double, 3> level {};
            size_t k = 0; for (float a : { 0.f, 0.4f, 0.9f }) { s.comp = a; level[k++] = rmsDb (render (sr, sine (sr, 500, -12, 2), s).l, 0.6, 1); }
            check (near (level[1], level[0], 1.5) && near (level[2], level[0], 1.5), "Compression : doser garde le volume");
            s.comp = 0.5f; const auto loud = rmsDb (render (sr, sine (sr, 500, -6, 2), s).l, 0.6, 1), soft = rmsDb (render (sr, sine (sr, 500, -24, 2), s).l, 0.6, 1);
            std::printf ("       ecart de 18 dB ramene a %.1f dB\n", loud - soft);
            check (loud - soft < 14 && loud - soft > 5, "Compression : écarts resserrés");
            s.comp = 0; check (near (rmsDb (render (sr, sine (sr, 500, -3, 1), s).l, 0.6, 1), -6.01, 0.05), "Compression à zéro : rien");
        }
        {
            auto s = neutral(); s.toneOn = true; s.warm = 0; s.eqDb = { 3, -4, 2, 5 };
            auto ok = true; for (double hz : { 60., 350., 3500., 15000. }) { double db = 0; for (int b = 0; b < 4; ++b) db += Biquad::responseDb (eqCoefs (b, sr, s.eqHz[(size_t) b], s.eqDb[(size_t) b]), sr, hz); ok &= near (tone (render (sr, sine (sr, hz, -24, 1), s).l, sr, hz) + 24, db, 0.15); }
            check (ok, "Tonalité : courbe affichée = courbe entendue");
            s.eqDb = {}; s.shineOn = true; s.impact = s.bright = s.air = 0; s.warm = 0.8f; const auto y = render (sr, sine (sr, 500, -8, 1), s).l; double mean = 0; for (size_t i = y.size() / 2; i < y.size(); ++i) mean += y[i]; mean /= (double) y.size() / 2;
            const auto second = tone (y, sr, 1000) - tone (y, sr, 500), third = tone (y, sr, 1500) - tone (y, sr, 500);
            std::printf ("       harmoniques %.1f et %.1f dB\n", second, third);
            check (second > -45 && third > -55 && second < -20 && third < -20 && std::abs (mean) < 1e-3, "Chaleur : harmoniques audibles mais douces, sans composante continue");
            if (sr < 60000) check (tone (render (sr, sine (sr, 15000, -8, 1), s).l, sr, sr - 30000) < -75, "Chaleur : pas de repliement");
        }
        {
            // Vintage : des harmoniques seulement quand ça compresse, et un relâchement qui dépend de ce qui a précédé.
            auto s = neutral(); s.compOn = true; s.comp = 0.6f; s.compStyle = 0;
            const auto third = [&] (double db) { const auto y = render (sr, sine (sr, 400, db, 2), s).l; return tone (y, sr, 1200) - tone (y, sr, 400); };
            const auto cleanLoud = third (-4); s.compStyle = 1; const auto loud = third (-4), soft = third (-40);
            const auto y = render (sr, sine (sr, 400, -4, 2), s).l; const auto second = tone (y, sr, 800) - tone (y, sr, 400);
            std::printf ("       vintage : 3e %.1f dB (clean %.1f), 2e %.1f dB, voix faible %.1f dB\n", loud, cleanLoud, second, soft);
            check (loud > cleanLoud + 10 && loud < -32 && second > -70 && second < -32 && soft < -70, "Compression Vintage : couleur discrète, seulement quand elle travaille");
            const auto after = [&] (double burst)
            {
                const auto x = make (sr, burst + 1, [=] (double t) { return (t < burst ? 0.5 : 0.05) * std::sin (2 * pi * 400 * t); });
                const auto out = render (sr, x, s).l; Mono tail (out.begin() + (long) ((burst + 0.4) * sr), out.begin() + (long) ((burst + 0.5) * sr));
                return rmsDb (tail, 0, 1);
            };
            const auto shortHold = after (0.3), longHold = after (4);
            std::printf ("       optique : 400 ms apres une crete %.1f dB, apres une phrase tenue %.1f dB\n", shortHold, longHold);
            check (longHold < shortHold - 1, "Compression Vintage : retour plus lent après une phrase tenue (cellule optique)");
        }
        {
            // Les trois chaleurs : lampe paire, bande et console impaires ; la bande tasse les aigus forts, la console épaissit le grave.
            auto s = neutral(); s.shineOn = true; s.impact = s.bright = s.air = 0; s.warm = 0.8f;
            const char* names[] { "tube", "tape", "console" }; double h2[3], h3[3], top[3], body[3]; auto fine = true;
            for (int t = 0; t < 3; ++t)
            {
                s.warmType = t; const auto y = render (sr, sine (sr, 500, -8, 1), s).l; double mean = 0; for (size_t i = y.size() / 2; i < y.size(); ++i) mean += y[i];
                h2[t] = tone (y, sr, 1000) - tone (y, sr, 500); h3[t] = tone (y, sr, 1500) - tone (y, sr, 500);
                const auto hi = render (sr, sine (sr, 3000, -6, 1), s).l; top[t] = tone (hi, sr, 9000) - tone (hi, sr, 3000);
                const auto lo = render (sr, sine (sr, 150, -8, 1), s).l; body[t] = tone (lo, sr, 450) - tone (lo, sr, 150);
                std::printf ("       %-8s 2e %.1f, 3e %.1f, 3e d'un aigu %.1f, 3e du grave %.1f dB\n", names[t], h2[t], h3[t], top[t], body[t]);
                fine &= std::abs (mean / ((double) y.size() / 2)) < 1e-3 && std::max (h2[t], h3[t]) < -18 && std::max (h2[t], h3[t]) > -45;
                if (sr < 60000) fine &= tone (render (sr, sine (sr, 15000, -8, 1), s).l, sr, sr - 30000) < -75;
            }
            check (fine, "Chaleurs : harmoniques douces, sans composante continue ni repliement");
            check (h2[0] > h3[0] && h3[1] > h2[1] && h3[2] > h2[2], "Chaleurs : lampe paire, bande et console impaires");
            check (top[1] > top[0] + 6 && body[2] > body[0], "Chaleurs : la bande travaille les aigus, la console le grave");
        }
        {
            const auto gainAt = [&] (const Settings& s, double hz, double db) { const auto x = sine (sr, hz, db, 1.5); return tone (render (sr, x, s).l, sr, hz) - db; };
            auto s = neutral(); s.shineOn = true; s.warm = 0; s.impact = 0; s.bright = 0; s.air = 1;
            const auto soft = gainAt (s, 14000, -50), loud = gainAt (s, 14000, -16); s.air = 0; s.bright = 1; const auto softB = gainAt (s, 6500, -48), loudB = gainAt (s, 6500, -14);
            std::printf ("       air %+.1f / %+.1f dB, brillance %+.1f / %+.1f dB\n", soft, loud, softB, loudB);
            check (soft > 10 && loud < 1 && softB > 6 && loudB < 1, "Air et brillance : relèvent le faible, épargnent le fort");
            s.bright = 0; s.impact = 1; const auto quiet = gainAt (s, 700, -36), big = gainAt (s, 700, -6);
            std::printf ("       impact %+.1f / %+.1f dB\n", quiet, big);
            check (quiet > 5 && big < -2, "Impact : écarts tassés par les deux bouts");
            s.impact = 0; s.twin = 1; const auto t = render (sr, sine (sr, 440, -12, 2), s); double diff = 0; for (size_t i = t.l.size() / 2; i < t.l.size(); ++i) diff = std::max (diff, (double) std::abs (t.l[i] - t.r[i]));
            check (diff > 0.05, "Doublage : gauche et droite différentes");
        }
        {
            // Voyelle tenue, vibrato et souffle, qui enfle et retombe : le moindre grésillement s'y entend.
            unsigned seed = 5; double phase = 0; auto clean = true;
            const auto x = make (sr, 5, [&] (double t) { seed = seed * 1664525u + 1013904223u; phase += 130 * (1 + 0.02 * std::sin (2 * pi * 5 * t)) / sr; double v = 0; for (int h = 1; h < 60; ++h) v += 0.14 / h * std::sin (2 * pi * h * phase + h * h); return (0.65 + 0.35 * std::sin (2 * pi * 0.8 * t)) * (v + 0.004 * ((double) seed / 2147483648.0 - 1)); });
            const auto measure = [&] (const char* name, const Settings& s, double boost, double low, double high)
            { auto v = x; for (auto& u : v) u *= (float) std::pow (10, boost / 20); const auto p = purity (sr, v, render (sr, v, s).l, (size_t) VoiceEngine::latencyFor (s, sr));
              std::printf ("       proprete %-22s %.1f / %.1f dB\n", name, p.first, p.second); clean &= p.first > low && p.second > high; };
            Settings s; measure ("par defaut", s, 0, 38, 40); measure ("par defaut, +10 dB", s, 10, 34, 34);
            s.comp = 0.7f; s.attackMs = 2; s.warm = 0.4f; s.impact = 0.75f; s.bright = 0.45f; s.air = 0.65f; measure ("tres pousse", s, 0, 30, 34);
            s = neutral(); s.shineOn = true; s.warm = 0; s.impact = 0; s.bright = 0; s.air = 1; measure ("air seul a fond", s, 0, 40, 30);
            s = neutral(); s.shineOn = true; s.impact = s.bright = s.air = 0; s.warm = 0.6f; measure ("chaleur seule", s, 0, 28, 50);
            const auto dirt = [&] (double db) { const auto y = render (sr, sine (sr, 300, db, 12), s).l; return tone (y, sr, 900) - tone (y, sr, 300); };
            check (near (dirt (-30), dirt (-6), 1.5), "Chaleur : même couleur, voix faible ou forte");
            check (clean, "Propreté : aucun grésillement numérique");
        }
        {
            // Douze dB trop fort en sortie : rien ne dépasse, et le corps du son reste propre.
            auto s = neutral(); s.outputDb = 12; const auto y = render (sr, sine (sr, 200, -6, 2), s).l; auto top = 0.0f; for (auto v : y) top = std::max (top, std::abs (v));
            check (top < 0.9f && tone (y, sr, 600) - tone (y, sr, 200) < -55, "Sortie : jamais au-dessus de -1 dB, sans distorsion");
        }
        {
            // Réglages extrêmes qui changent sans cesse : rien n'explose.
            VoiceEngine e; e.prepare (sr); NoiseProfile np; np.db.fill (-90); e.setProfile (np); const auto x = voice (sr, 3, 200, 7000, -50, 3); auto fine = true; unsigned seed = 3;
            for (size_t i = 0; i < x.size(); ++i)
            {
                if (i % 256 == 0) { const auto u = [&] { seed = seed * 1664525u + 1013904223u; return (float) (seed >> 8) / 16777216.0f; };
                    Settings s; s.inputDb = 24 * u() - 12; s.cutHz = 40 + 260 * u(); s.gateDb = -80 + 50 * u(); s.gateDepth = 60 * u(); s.denoise = u() < 0.3f ? 0 : u(); s.sib = u(); s.sibHz = 4000 + 7000 * u(); s.comp = u(); s.attackMs = 0.5f + 20 * u();
                    for (auto& d : s.eqDb) d = 24 * u() - 12; s.warm = u(); s.twin = u(); s.impact = u(); s.bright = u(); s.air = u(); e.beginBlock (s); }
                float f[2] { x[i], x[i] }; e.process (f); fine &= std::isfinite (f[0]) && std::abs (f[0]) < 60 && std::isfinite (f[1]);
            }
            check (fine, "Automation extrême : stable");
        }
        for (const auto& [pitch, hiss] : { std::pair { 95.0, 5600.0 }, std::pair { 230.0, 8000.0 } })
        {
            const auto x = voice (sr, 8, pitch, hiss, -62, 0.4); const auto f = analyseVoice (x, x.size(), sr); const auto fit = fitVoice (f, { 0, 80, 6500, -80, 0 });
            std::printf ("       voix %.0f Hz, s %.0f Hz : %.1f LUFS, note %.0f Hz, sifflantes %.0f Hz, bruit %.0f dB -> entree %+.1f, coupe-bas %.0f, sifflantes %.0f, gate %.0f, debruitage %.2f\n",
                         pitch, hiss, f.lufs, f.lowestNoteHz, f.sibilantHz, f.floorDb, fit.inputDb, fit.cutHz, fit.sibHz, fit.gateDb, fit.denoise);
            check (near (f.lowestNoteHz / pitch, 1.05, 0.1) && near (f.sibilantHz / hiss, 1, 0.12) && near (f.floorDb, -71, 5), "Analyse : note, sifflantes et bruit retrouvés");
            check (fit.cutHz < pitch && fit.gateDb > f.floorDb + fit.inputDb, "Analyse : réglages sans danger pour la voix");
        }
        {
            // Mode auto : la même voix, abîmée de plusieurs façons. Les réglages doivent aller dans le bon sens.
            double phase = 0; unsigned seed = 9;
            const auto x = make (sr, 10, [&] (double t) { phase += 125 * (1 + 0.08 * std::sin (2 * pi * 0.4 * t)) / sr; double v = 0; for (int h = 1; h < 100; ++h) v += 0.1 / h * std::sin (2 * pi * h * phase + h * h);
                seed = seed * 1664525u + 1013904223u; return (std::fmod (t, 1.5) < 1.1 ? v : 0) + 0.0003 * ((double) seed / 2147483648.0 - 1); });
            const auto through = [&] (const Biquad::Coefs& c) { auto y = x; Biquad b; b.set (c); for (auto& v : y) v = (float) b.process (v, 0); return mixVoice (analyseVoice (y, y.size(), sr)); };
            const auto plain = through ({}), muddy = through (Biquad::bell (sr, 320, 9, 1)), dull = through (Biquad::highShelf (sr, 2200, -8)), harsh = through (Biquad::bell (sr, 3200, 9, 1)), thin = through (Biquad::lowShelf (sr, 260, -9));
            std::printf ("       auto : corps %+.1f, boue %+.1f, presence %+.1f, aigus %+.1f, compression %.2f, de-ess %.2f\n", plain.db[0], plain.db[1], plain.db[2], plain.db[3], plain.comp, plain.sib);
            check (muddy.db[1] <= plain.db[1] - 1.5f && muddy.hz[1] > 240 && muddy.hz[1] < 420 && dull.db[2] >= plain.db[2] + 1 && harsh.db[2] <= plain.db[2] - 1.5f && thin.db[0] >= plain.db[0] + 1.5f, "Mode auto : boue, voix sourde, dure ou maigre, corrigées dans le bon sens");
            auto y = x; for (size_t i = 0; i < y.size(); ++i) if ((i / (size_t) (2 * sr)) % 2) y[i] *= 0.3f;
            check (mixVoice (analyseVoice (y, y.size(), sr)).comp > plain.comp + 0.1f, "Mode auto : voix inégale, davantage de compression");
            const auto nothing = mixVoice (VoiceFacts()); check (nothing.comp > 0.2f && near (nothing.db[1], -1.5, 0.1), "Mode auto : sans mesure, réglages prudents");
        }
        { const auto f = analyseVoice (Mono ((size_t) sr * 8), (size_t) sr * 8, sr); check (f.lufs <= silence && f.lowestNoteHz <= 0 && f.sibilantHz <= 0, "Analyse : le silence ne donne rien"); }
    }
    {
        Tempo t; t.bpm = 120;
        const auto s = t.spaces(); const auto e = t.echoes();
        check (near (t.noteMs (4), 500, 1e-9) && near (e[1].ms, 375, 1e-9) && near (e[3].ms, 1000.0 / 6, 1e-9), "Tempo : noires, croche pointee et triolet a 120 BPM");
        check (near (s[1].preDelayMs, 31.25, 1e-9) && near (s[1].preDelayMs + s[1].decayMs, 1000, 1e-9) && near (s[2].preDelayMs + s[2].decayMs, 2000, 1e-9), "Tempo : pre-delai plus decay = la note visee");
        t.beats = 6; t.unit = 8; t.bpm = 90;
        check (near (t.barMs(), 2000, 1e-9), "Tempo : une mesure en 6/8 dure trois noires");
    }
    std::printf (failures ? "\n%d echec(s)\n" : "\nTout passe\n", failures);
    return failures != 0;
}
