#include "../source/AutoMaster.h"
#include <cstdio>
#include <functional>
#include <random>
#include <vector>
using namespace vernis;

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "OK   " : "ECHEC", what); failures += ! ok; }
static bool near (double a, double b, double tol) { return std::abs (a - b) <= tol; }

struct Stereo { std::vector<float> l, r; size_t size() const { return l.size(); } };
using Wave = std::function<std::pair<double, double> (double)>;
static Stereo make (double sr, double seconds, const Wave& w)
{
    Stereo s; const auto n = (size_t) (sr * seconds); s.l.resize (n); s.r.resize (n);
    for (size_t i = 0; i < n; ++i) { const auto v = w ((double) i / sr); s.l[i] = (float) v.first; s.r[i] = (float) v.second; }
    return s;
}
static Stereo sine (double sr, double hz, double peakDb, double seconds)
{ const auto a = std::pow (10, peakDb / 20); return make (sr, seconds, [=] (double t) { const auto v = a * std::sin (2 * pi * hz * t); return std::pair (v, v); }); }

static Settings neutral()
{
    Settings s; s.eqOn = s.glueOn = s.imageOn = s.tube.on = false; s.clip = 0; s.pushDb = 0; s.ceilingDb = 0; return s;
}
static Stereo render (double sr, Stereo x, const Settings& s, size_t block = 64, MasterEngine::Meter* worst = nullptr)
{
    MasterEngine e; e.prepare (sr);
    for (size_t i = 0; i < x.size(); ++i)
    {
        if (i % block == 0) e.beginBlock (s);
        float f[2] { x.l[i], x.r[i] }; const auto m = e.process (f); x.l[i] = f[0]; x.r[i] = f[1];
        if (worst) { worst->glue = std::max (worst->glue, m.glue); worst->clip = std::max (worst->clip, m.clip); worst->limit = std::max (worst->limit, m.limit); }
    }
    return x;
}
static double rms (const std::vector<float>& v, double from = 0.6)
{ double s = 0; const auto a = (size_t) ((double) v.size() * from); for (size_t i = a; i < v.size(); ++i) s += (double) v[i] * v[i]; return 10 * std::log10 (s / (double) (v.size() - a) + 1e-20); }
static std::vector<float> combine (const Stereo& s, float sign) { auto v = s.l; for (size_t i = 0; i < v.size(); ++i) v[i] = 0.5f * (v[i] + sign * s.r[i]); return v; }

// Crête vraie de contrôle, indépendante du moteur : x16, filtre de 128 points en double.
static double truePeakDb (const std::vector<float>& v)
{
    constexpr int over = 16, half = 64; static std::vector<double> k;
    if (k.empty()) for (int p = 0; p < over; ++p) for (int j = -half + 1; j <= half; ++j)
    { const auto t = (double) p / over - j; const auto w = 0.5 + 0.5 * std::cos (pi * t / (half + 1)); k.push_back ((std::abs (t) < 1e-12 ? 1 : std::sin (pi * t) / (pi * t)) * w); }
    double best = 0;
    for (size_t i = half; i + half < v.size(); ++i)
    {
        if (std::abs (v[i]) < 0.5 && std::abs (v[i + 1]) < 0.5) continue;
        for (int p = 0; p < over; ++p)
        { double s = 0; for (int j = -half + 1; j <= half; ++j) s += v[(size_t) ((long) i + j)] * k[(size_t) (p * 2 * half + j + half - 1)]; best = std::max (best, std::abs (s)); }
    }
    return 20 * std::log10 (best + 1e-12);
}
static double tone (const std::vector<float>& v, double sr, double hz) // amplitude en dB d'une fréquence
{
    double re = 0, im = 0, sum = 0; const auto a = v.size() / 2;
    for (size_t i = a; i < v.size(); ++i) { const auto w = 0.5 - 0.5 * std::cos (2 * pi * (double) (i - a) / (double) (v.size() - a)), t = 2 * pi * hz * (double) i / sr; re += w * v[i] * std::cos (t); im += w * v[i] * std::sin (t); sum += w; }
    return 20 * std::log10 (2 * std::sqrt (re * re + im * im) / sum + 1e-12);
}
static float integrated (double sr, const Stereo& s) { LoudnessMeter m; m.prepare (sr); for (size_t i = 0; i < s.size(); ++i) m.process (s.l[i], s.r[i]); return m.integrated(); }

// Faux mix : bruit façonné sur l'équilibre du commerce, kick par-dessus, défauts ajoutés à la demande.
struct Flaw { float lowDb = 0, mudDb = 0, airDb = 0, width = 1, level = -16; };
static Excerpt fakeMix (double sr, Flaw d, double seconds = 8)
{
    static const std::array<std::array<double, 3>, 5> shape {{ { 80, 22, 0.9 }, { 300, 11, 0.8 }, { 1100, 2.5, 0.7 }, { 4000, -7, 0.7 }, { 10500, -16, 1.4 } }};
    std::mt19937 random (5); std::normal_distribution<double> white (0, 1);
    std::array<Biquad, 5> first, second;
    // Les défauts passent par de vrais filtres ; les constantes ramènent le bruit sur l'équilibre du commerce.
    std::array<Biquad, 3> flaws;
    flaws[0].set (Biquad::lowShelf (sr, 130, d.lowDb - 2.5)); flaws[1].set (Biquad::bell (sr, 300, d.mudDb - 1.5, 0.9)); flaws[2].set (Biquad::highShelf (sr, 7000, d.airDb - (sr > 70000 ? 6 : 3)));
    const auto band = [&] (double hz, double q) { const auto w = 2 * pi * hz / sr, a = std::sin (w) / (2 * q); return Biquad::Coefs { a / (1 + a), 0, -a / (1 + a), -2 * std::cos (w) / (1 + a), (1 - a) / (1 + a) }; };
    for (size_t b = 0; b < 5; ++b) { first[b].set (band (shape[b][0], shape[b][2])); second[b].set (band (shape[b][0], shape[b][2])); }
    Excerpt x; x.rate = sr; const auto n = (size_t) (sr * seconds); x.left.resize (n); x.right.resize (n);
    for (size_t i = 0; i < n; ++i)
    {
        const auto beat = std::fmod ((double) i / sr, 0.5); const auto pulse = 0.45 + std::exp (-beat * 10); double m = 0, s = 0;
        const double in[2] { white (random), white (random) };
        for (size_t b = 0; b < 5; ++b)
        {
            const auto g = std::pow (10, shape[b][1] / 20);
            m += g * second[b].process (first[b].process (in[0], 0), 0); const auto side = g * second[b].process (first[b].process (in[1], 1), 1);
            s += (b == 0 ? 0.05 : 0.4) * d.width * side;
        }
        for (auto& f : flaws) { m = f.process (m, 0); s = f.process (s, 1); }
        x.left[i] = (float) (pulse * (m + s)); x.right[i] = (float) (pulse * (m - s));
    }
    const auto p = paint (x); const auto g = toGain (d.level - p.lufs);
    for (size_t i = 0; i < n; ++i) { x.left[i] *= g; x.right[i] *= g; }
    return x;
}

static void autoTests (double sr)
{
    const std::atomic<bool> stop { false };
    const auto show = [] (const char* name, const Verdict& v)
    {
        const auto& s = v.settings; const auto& p = v.portrait;
        std::printf ("       %-9s cotes %.0f/%.0f/%.0f dB, PLR %.1f | eq %+.1f %+.1f %+.1f %+.1f | largeur %.2f %.2f ouv %.2f | seuil %.1f (%.1f dB) | poussee %.1f clip %.2f -> %.1f LUFS, limiteur %.1f dB\n",
                     name, p.sideLow, p.sideMid, p.sideHigh, p.peakToLoudness, s.eqDb[0], s.eqDb[1], s.eqDb[2], s.eqDb[3], s.widthMid, s.widthHigh, s.open, s.threshold, v.glueDb, s.pushDb, s.clip, v.lufs, v.limiterDb);
    };
    const auto solve = [&] (const char* name, const Excerpt& x, float target = -9 - passageLift, const Portrait* ref = nullptr) { Settings plain; plain.tube.on = false; // l'égaliseur seul ; la lampe est jugée à part
      const auto v = AutoMaster (x, stop).solve (plain, target, ref); show (name, v); return v; };
    const auto tubed = [&] (const Excerpt& x) { return AutoMaster (x, stop).solve (Settings(), -9 - passageLift, nullptr); };

    const auto good = fakeMix (sr, {});
    const auto a = solve ("equilibre", good);
    { const auto p = paint (good); std::printf ("       ecarts au commerce :"); for (size_t z = 0; z < numZones; ++z) std::printf (" %+.1f", p.tone[z] - anchorOf (p.tone) - commercialTone[z].usual); std::printf ("\n"); }
    bool calm = true; for (auto g : a.settings.eqDb) calm &= std::abs (g) <= 1.6f; // le faux mix a un grave plus lourd que l'habitude
    check (a.ok && calm && near (a.lufs, -9, 0.3) && near (a.settings.widthMid, 1, 0.05), "Auto : un mix équilibré est à peine touché");

    const auto dull = solve ("sourd", fakeMix (sr, { 0, 8, -9, 1, -16 }));
    check (dull.settings.eqDb[1] < -1 && dull.settings.eqDb[3] > 1, "Auto : mix sourd et boueux, moins de boue et plus d'air");
    const auto boomy = solve ("grave", fakeMix (sr, { 9, 0, 0, 1, -16 }));
    check (boomy.settings.eqDb[0] < -1 && near (boomy.lufs, -9, 0.7), "Auto : graves qui débordent, baissés");
    {
        const auto ta = tubed (good), tb = tubed (fakeMix (sr, { 9, 0, 0, 1, -16 })), ts = tubed (fakeMix (sr, { 0, 0, 12, 1, -16 }));
        std::printf ("       lampe : equilibre poids %.1f air %.1f, grave poids %.1f, brillant air %.1f\n", ta.settings.tube.weight, ta.settings.tube.air, tb.settings.tube.weight, ts.settings.tube.air);
        check (near (ta.settings.tube.weight, 4, 0.1) && near (ta.settings.tube.air, 5, 0.1), "Auto : un mix équilibré garde toute la lampe du preset");
        check (tb.settings.tube.weight < 2 && ts.settings.tube.air < 3, "Auto : moins de lampe là où le morceau a déjà trop");
        const auto added = tubeTone (ta.settings.tube);
        check (near (ta.settings.eqDb[3] + added[air], a.settings.eqDb[3], 0.15) && near (ta.settings.eqDb[0] + added[lows], a.settings.eqDb[0], 0.15), "Auto : l'égaliseur compense l'équilibre apporté par la lampe");
    }
    const auto narrow = solve ("etroit", fakeMix (sr, { 0, 0, 0, 0.35f, -16 })), wide = solve ("large", fakeMix (sr, { 0, 0, 0, 3.5f, -16 })), mono = solve ("mono", fakeMix (sr, { 0, 0, 0, 0, -16 }));
    check (narrow.settings.widthMid > 1.1f && wide.settings.widthMid < 0.95f && mono.settings.open > 0.2f, "Auto : étroit élargi, trop large resserré, mono ouvert");
    const auto quiet = solve ("faible", fakeMix (sr, { 0, 0, 0, 1, -30 })), loud = solve ("fort", fakeMix (sr, { 0, 0, 0, 1, -10 }));
    check (near (quiet.lufs, loud.lufs, 0.3) && near (quiet.settings.threshold, loud.settings.threshold, 0.3), "Auto : le niveau du mix ne change pas le résultat");
    const auto hard = solve ("cible -5", good, -5 - passageLift); check (hard.lufs > -7.5f && hard.settings.clip > 0.6f, "Auto : cible très forte, l'écrêteur prend le relais");
    const auto bright = paint (fakeMix (sr, { 0, 0, 7, 1.6f, -9 }));
    const auto match = solve ("reference", good, -9 - passageLift, &bright);
    check (match.settings.eqDb[3] > 1.5f && match.settings.widthHigh > 1.1f, "Auto : suit le timbre et la largeur de la référence");
    const auto empty = AutoMaster (Excerpt { std::vector<float> ((size_t) sr * 10), std::vector<float> ((size_t) sr * 10), sr }, stop).solve (Settings(), -9, nullptr);
    // Le défaut trouvé par Léo : un morceau déjà poussé ressortait moins fort.
    const auto hot = solve ("deja fort", fakeMix (sr, { 0, 0, 0, 1, -7 }), -14); check (near (hot.lufs, -7, 0.4), "Auto : ne baisse jamais le volume, même avec une cible basse");
    const auto shy = paint (fakeMix (sr, { 0, 0, 0, 1, -20 })); const auto kept = solve ("ref faible", good, -9, &shy); check (kept.lufs > kept.portrait.lufs - 0.3f, "Auto : ne baisse pas non plus vers une référence plus faible");
    bool gentle = true; for (const auto& v : { a, dull, boomy, narrow, wide, quiet, hot }) { gentle &= v.settings.cutHz <= cutOff; for (auto g : v.settings.eqDb) gentle &= std::abs (g) <= 3.01f; }
    check (gentle, "Auto : jamais de coupe-bas, jamais plus de 3 dB d'EQ");
    check (! empty.ok, "Auto : silence, aucun réglage proposé");
    // Le défaut trouvé par Léo sur « Colder » : un mix déjà dense poussé plus fort, limiteur qui pompe.
    const auto dense = solve ("dense", fakeMix (sr, { 0, 0, 0, 1, -7.5f }), -6.5f - passageLift);
    check (dense.limiterDb <= 1.55f && dense.lufs < -6.5f, "Auto : cible trop forte pour un mix dense, s'arrête avant de faire pomper");
    Settings plain; plain.tube.on = false; const auto pop = AutoMaster (good, stop).solve (plain, -9 - passageLift, nullptr, 1); show ("pop", pop);
    check (pop.settings.eqDb[3] > a.settings.eqDb[3] && pop.settings.eqDb[0] < a.settings.eqDb[0] && pop.settings.widthHigh >= a.settings.widthHigh, "Auto, mode Pop : plus brillant, moins de grave, aussi large ou plus");
}

int main()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("-- %.0f Hz\n", sr);
        { MasterEngine e; e.prepare (sr); std::printf ("       latence %d echantillons (%.1f ms)\n", e.latency(), e.latency() * 1000.0 / sr); }

        // Tout coupé : la chaîne rend le signal, simplement retardé.
        {
            unsigned seed = 7; double a = 0, b = 0;
            const auto in = make (sr, 1, [&] (double t) { (void) t; seed = seed * 1664525u + 1013904223u; const auto w = (double) seed / 4294967296.0 - 0.5; a += 0.2 * (w - a); b += 0.2 * (a - b); return std::pair (b, -0.5 * b); });
            const auto out = render (sr, in, neutral()); MasterEngine e; e.prepare (sr); const auto d = (size_t) e.latency(); double err = 0;
            for (size_t i = d; i < in.size(); ++i) err = std::max (err, (double) std::max (std::abs (out.l[i] - in.l[i - d]), std::abs (out.r[i] - in.r[i - d])));
            std::printf ("       ecart au neutre : %.1f dB\n", 20 * std::log10 (err + 1e-12));
            check (err < 2e-3, "Tout coupé : signal intact, latence annoncée exacte");
            bool flat = true; for (double hz : { 25., 100., 1000., 10000., 18000. }) flat &= near (tone (render (sr, sine (sr, hz, -12, 1), neutral()).l, sr, hz), -12, 0.1);
            check (flat, "Tout coupé : réponse plate de 25 Hz à 18 kHz");
        }

        // Mesure de volume : cas de l'UIT et de l'UER.
        check (near (integrated (sr, sine (sr, 997, -23, 20)), -23, 0.1), "LUFS : sinus 997 Hz stéréo à -23 dBFS lu -23");
        {
            const auto steps = make (sr, 70, [] (double t) { const auto a = std::pow (10, (t < 10 || t >= 60 ? -36.0 : -23.0) / 20) * std::sin (2 * pi * 1000 * t); return std::pair (a, a); });
            check (near (integrated (sr, steps), -23, 0.1), "LUFS : passages faibles écartés par la porte relative (Tech 3341, cas 3)");
        }

        // Égaliseur
        {
            auto s = neutral(); s.eqOn = true; s.eqDb = { 3, -4, 2, 5 };
            const auto expected = [&] (double hz) { double db = 0; for (int b = 0; b < 4; ++b) db += Biquad::responseDb (eqCoefs (b, sr, s.eqHz[(size_t) b], s.eqDb[(size_t) b]), sr, hz); return db; };
            bool ok = true; for (double hz : { 40., 300., 3500., 15000. }) ok &= near (tone (render (sr, sine (sr, hz, -20, 1), s).l, sr, hz) + 20, expected (hz), 0.15);
            check (ok && near (expected (30), 3, 0.4) && near (expected (300), -4, 0.8), "Égaliseur : courbe affichée = courbe entendue");
            s = neutral(); s.eqOn = true; s.cutHz = 30;
            check (tone (render (sr, sine (sr, 10, -20, 3), s).l, sr, 10) < -37, "Coupe-bas : infra-graves retirés");
        }

        // Colle
        {
            auto s = neutral(); s.glueOn = true; s.threshold = -20; s.ratio = 2;
            check (near (rms (render (sr, sine (sr, 1000, -8, 3), s).l) + 3.01, -14, 0.4), "Colle : 12 dB au-dessus du seuil à 2:1 = 6 dB de moins");
            check (near (rms (render (sr, sine (sr, 1000, -30, 2), s).l) + 3.01, -30, 0.1), "Colle : rien sous le seuil");
            MasterEngine::Meter kick; render (sr, sine (sr, 45, -8, 2), s, 64, &kick);
            MasterEngine::Meter mid; render (sr, sine (sr, 1000, -8, 2), s, 64, &mid);
            check (kick.glue < 0.35f * mid.glue, "Colle : le grave déclenche peu la compression");
        }
        {
            // Vari-Mu : le ratio grandit avec le niveau, et la lampe colore seulement quand elle compresse.
            auto s = neutral(); s.glueOn = true; s.threshold = -20; s.ratio = 2; s.glueStyle = 1;
            const auto lost = [&] (double db) { return db - 3.01 - rms (render (sr, sine (sr, 1000, db, 3), s).l); }; // un sinus : efficace = crête - 3 dB
            const auto at4 = lost (-16), at16 = lost (-4);
            const auto slope4 = (double) Glue::tubeCurve (-13, -20, 0.5f) / 7, slope16 = (double) Glue::tubeCurve (-1, -20, 0.5f) / 19;
            std::printf ("       vari-mu : pente %.2f a +7 dB, %.2f a +19 dB ; reduction %.1f / %.1f dB\n", slope4, slope16, at4, at16);
            check (slope16 > slope4 + 0.1 && slope16 > 0.5 && Glue::tubeCurve (-32, -20, 0.5f) < 1.0e-6f, "Vari-Mu : le ratio grandit avec le niveau, rien loin sous le seuil");
            s.tube.on = false; const auto second = [&] (double db) { const auto y = render (sr, sine (sr, 1000, db, 2), s).l; return tone (y, sr, 2000) - tone (y, sr, 1000); };
            const auto hot = second (-4), cold = second (-36);
            std::printf ("       vari-mu : 2e harmonique %.1f dB en compressant, %.1f dB au repos\n", hot, cold);
            check (hot > -60 && hot < -30 && cold < -90, "Vari-Mu : un peu de lampe, seulement quand il compresse");
        }

        // Bande
        {
            auto s = neutral(); s.pushDb = 0;
            const auto plain = render (sr, sine (sr, 1000, -3, 1), s).l; s.tape = 1;
            const auto low = render (sr, sine (sr, 1000, -3, 1), s).l, high = render (sr, sine (sr, 6000, -3, 1), s).l, quiet = render (sr, sine (sr, 1000, -40, 1), s).l;
            const auto third = tone (low, sr, 3000) - tone (low, sr, 1000), even = tone (low, sr, 2000) - tone (low, sr, 1000);
            const auto lossLow = tone (plain, sr, 1000) - tone (low, sr, 1000), lossHigh = -3 - tone (high, sr, 6000) - 0.0;
            std::printf ("       bande : 3e %.1f dB, 2e %.1f dB, tassement %.2f dB a 1 kHz, %.2f dB a 6 kHz\n", third, even, lossLow, lossHigh);
            check (third > -40 && third < -15 && even < third - 20, "Bande : harmoniques impaires, sans excès");
            check (lossHigh > lossLow + 0.3, "Bande : les aigus forts se tassent d'abord");
            check (near (tone (quiet, sr, 1000), -40, 0.3) && tone (quiet, sr, 3000) < -110, "Bande : les sons faibles passent intacts");
            const auto bump = tone (render (sr, sine (sr, 60, -30, 1), s).l, sr, 60) + 30;
            check (near (bump, Tape::bumpDb, 0.3), "Bande : bosse de tête à 60 Hz");
            if (sr < 60000) check (tone (render (sr, sine (sr, 15000, -3, 1), s).l, sr, sr - 45000) < -80, "Bande : pas de repliement");
            s.tape = 0; double err = 0; const auto off = render (sr, sine (sr, 1000, -3, 1), s).l; for (size_t i = 0; i < off.size(); ++i) err = std::max (err, (double) std::abs (off[i] - plain[i]));
            check (err < 1e-6, "Bande à zéro : rien");
        }

        // Image
        {
            const auto wide = [&] (double hz) { return make (sr, 1.5, [=] (double t) { const auto m = 0.2 * std::sin (2 * pi * hz * t), x = 0.1 * std::cos (2 * pi * hz * t); return std::pair (m + x, m - x); }); };
            const auto change = [&] (double hz, const Settings& s, float sign) { const auto in = wide (hz); return rms (combine (render (sr, in, s), sign)) - rms (combine (in, sign)); };
            auto s = neutral(); s.imageOn = true; s.monoHz = 120; s.widthMid = 1; s.widthHigh = 1;
            check (change (40, s, -1) < -30, "Basses mono : plus de différence gauche-droite à 40 Hz");
            check (near (change (1000, s, -1), 0, 0.1), "Basses mono : médiums intacts");
            s.monoHz = monoOff; s.widthHigh = 1.6f;
            std::printf ("       largeur x1.6 : %.2f dB a 12 kHz, %.2f dB a 200 Hz\n", change (12000, s, -1), change (200, s, -1));
            check (change (12000, s, -1) > 3.2 && change (200, s, -1) < 0.3, "Largeur des aigus : n'agit que sur les aigus");
            s.widthMid = 1.7f; s.open = 1; s.monoHz = 150; bool same = true;
            for (double hz : { 60., 500., 5000. }) same &= near (change (hz, s, 1), 0, 0.02);
            check (same, "Compatibilité mono : somme jamais modifiée, même à fond");
            const auto opened = render (sr, sine (sr, 800, -12, 1), s);
            check (rms (combine (opened, -1)) > -35, "Ouverture : crée de la largeur à partir d'un son mono");
        }

        // EQ à lampe
        {
            auto s = neutral(); s.tube.on = true; s.tube.amount = 1; s.tube.drive = 0; s.tube.weight = 6; s.tube.dip = 3; s.tube.air = 6;
            const auto level = TubeEq::makeUpDb (s.tube); bool same = true;
            for (double hz : { 40., 100., 250., 1000., 2500., 10000., 15000. }) same &= near (tone (render (sr, sine (sr, hz, -24, 1), s).l, sr, hz) + 24, TubeEq::responseDb (s.tube, hz) + level, 0.15);
            check (same, "EQ à lampe : courbe affichée = courbe entendue");
            check (TubeEq::responseDb (s.tube, 30) > 3 && TubeEq::responseDb (s.tube, 250) < -1, "EQ à lampe : du poids en bas, un creux juste au-dessus");

            s.tube.drive = 1; const auto out = render (sr, sine (sr, 1000, -6, 2), s);
            const auto fund = tone (out.l, sr, 1000);
            check (tone (out.l, sr, 2000) - fund > -32 && tone (out.l, sr, 2000) > tone (out.l, sr, 3000), "Lampe : harmonique 2 devant la 3");
            double mean = 0; for (size_t i = out.size() / 2; i < out.size(); ++i) mean += out.l[i]; mean /= (double) (out.size() / 2);
            check (std::abs (mean) < 1e-3, "Lampe : pas de composante continue");

            // Doser la couleur ne doit pas simplement monter le volume.
            const auto x = fakeMix (sr, { 0, 0, 0, 1, -18 }, 4); const Stereo in { x.left, x.right };
            TubeSettings t; t.on = false; s.tube = t; const auto dry = integrated (sr, render (sr, in, s)); t.on = true; t.amount = 1; s.tube = t; const auto wet = integrated (sr, render (sr, in, s));
            std::printf ("       volume sans lampe %.1f, lampe a fond %.1f LUFS\n", dry, wet);
            check (near (wet, dry, 0.8), "EQ à lampe : volume perçu conservé");
        }

        // Repliement
        {
            auto hard = neutral(); hard.clip = 1; hard.pushDb = 12;
            const auto f = 7000.0; const auto c = render (sr, sine (sr, f, -6, 1), hard).l;
            double alias = -200; for (int k : { 5, 7, 9, 11 }) { auto a = std::fmod (k * f, sr); if (a > sr / 2) a = sr - a; if (k * f > sr / 2 && a < 20000) alias = std::max (alias, tone (c, sr, a)); }
            std::printf ("       repliement au pire : %.1f dB\n", alias);
            check (alias < -50, "Écrêteur : repliement inaudible grâce au x4");
        }

        // Limiteur : plafond tenu en crête vraie sur des signaux vicieux.
        {
            auto s = neutral(); s.ceilingDb = -1; s.pushDb = 12; s.limitReleaseMs = 20; double worst = -100, noise = -100, x1 = 0, x2 = 0; unsigned seed = 3;
            const std::vector<Wave> nasty {
                [sr] (double t) { const auto v = 0.9 * std::sin (2 * pi * sr / 4 * t + pi / 4); return std::pair (v, 0.3 * v); },
                [&] (double t) { seed = seed * 1664525u + 1013904223u; const auto v = ((double) seed / 2147483648.0 - 1) * (std::fmod (t, 0.2) < 0.02 ? 1 : 0.05); return std::pair (v, -v); },
                [&] (double t) { seed = seed * 1664525u + 1013904223u; const auto v = ((double) seed / 2147483648.0 - 1) * (std::fmod (t, 0.2) < 0.02 ? 2 : 0.1); x1 += 0.5 * (v - x1); x2 += 0.5 * (x1 - x2); return std::pair (x2, -x2); },
                [] (double t) { const auto b = std::fmod (t, 0.5), v = std::exp (-b * 10) * std::sin (2 * pi * (50 * b + 4 * (1 - std::exp (-b * 35)))) + 0.3 * std::sin (2 * pi * 8000 * t); return std::pair (v, v); } };
            for (size_t n = 0; n < nasty.size(); ++n) for (float clip : { 0.0f, 0.5f, 1.0f })
            { s.clip = clip; const auto o = render (sr, make (sr, 1, nasty[n]), s); const auto tp = std::max (truePeakDb (o.l), truePeakDb (o.r)); auto& most = n == 1 ? noise : worst; most = std::max (most, tp); }
            std::printf ("       plafond -1.0, crete vraie au pire : %.2f dBTP (bruit blanc : %.2f)\n", worst, noise);
            check (worst < -0.8 && noise < -0.1, "Limiteur : plafond tenu en crête vraie, jamais 0 dBTP même sur du bruit blanc");

            MasterEngine::Meter alone, shared; const auto kick = make (sr, 3, nasty[3]);
            s.pushDb = 6; s.clip = 0; const auto a = render (sr, kick, s, 64, &alone); s.clip = 1; const auto b = render (sr, kick, s, 64, &shared);
            std::printf ("       limiteur seul %.1f dB ; avec ecreteur %.1f dB + limiteur %.1f dB\n", alone.limit, shared.clip, shared.limit);
            check (shared.limit < alone.limit * 0.6f && shared.clip > 1, "Écrêteur : soulage le limiteur");
        }

        autoTests (sr);

        // Robustesse
        {
            Settings full; full.tube.amount = 1; full.tube.drive = 0.5f; full.open = 0.5f; full.eqDb = { 2, -2, 1, 3 };
            const auto in = make (sr, 1, [] (double t) { return std::pair (0.4 * std::sin (2 * pi * 110 * t), 0.3 * std::sin (2 * pi * 440 * t)); });
            const auto a = render (sr, in, full, 32), b = render (sr, in, full, 1024); double diff = 0;
            for (size_t i = 0; i < a.size(); ++i) diff = std::max (diff, (double) std::abs (a.l[i] - b.l[i]));
            check (diff < 1e-6, "Indépendant de la taille de bloc");
            check (rms (render (sr, make (sr, 1, [] (double) { return std::pair (0., 0.); }), full).l) < -150, "Silence : reste silencieux");

            MasterEngine e; e.prepare (sr); bool fine = true; unsigned seed = 1; auto s = full;
            for (int i = 0; i < (int) sr; ++i)
            {
                if (i % 64 == 0)
                {
                    const auto odd = (i / 64) % 2 == 1; s.eqOn = odd; s.glueOn = ! odd; s.imageOn = odd; s.tube.on = ! odd; s.tube.weight = s.tube.air = odd ? 0 : 10; s.tube.weightHz = odd ? 20 : 100; s.tube.airHz = odd ? 5000 : 20000; s.tube.drive = odd ? 0 : 1;
                    s.eqHz = odd ? std::array<float, 4> { 40, 150, 1000, 6000 } : std::array<float, 4> { 250, 1000, 8000, 18000 };
                    s.eqDb = odd ? std::array<float, 4> { 9, -9, 9, 9 } : std::array<float, 4> { -9, 9, -9, -9 };
                    s.cutHz = odd ? 80 : 15; s.monoHz = odd ? 300 : 20; s.inputDb = 24; s.pushDb = odd ? 24 : -6; s.ceilingDb = -1; e.beginBlock (s);
                }
                seed = seed * 1664525u + 1013904223u; const auto v = (float) seed / 2147483648.0f - 1; float f[2] { v, i % 3 ? v : 1.0f };
                e.process (f); fine &= std::isfinite (f[0]) && std::abs (f[0]) <= 0.9f && std::abs (f[1]) <= 0.9f;
            }
            check (fine, "Réglages qui sautent avec du bruit fort : stable et sous le plafond");
        }
    }
    std::printf (failures ? "\n%d test(s) en échec\n" : "\nTous les tests passent\n", failures);
    return failures != 0;
}
