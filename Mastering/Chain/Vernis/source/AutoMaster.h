#pragma once
#include "MasterEngine.h"
#include "Portrait.h"

namespace vernis
{
struct Verdict
{
    Settings settings;
    Portrait portrait;
    float lufs = silence, glueDb = 0, limiterDb = 0; // résultat mesuré sur l'extrait
    float wantedLufs = silence;
    bool strained = false, matched = false, ok = false;
};

/** Corrections de timbre, en dB. Sans référence : 40 % de l'écart au timbre habituel du mode, au-delà d'une marge de 0,5 dB,
    3 dB au plus. Réglé par l'examen (tests/Exam.cpp) : des titres du commerce abîmés, que la correction doit rapprocher de l'original.
    Viser tout l'écart fait pire, car chaque titre a légitimement son propre équilibre. */
inline std::array<float, 4> toneCorrection (const Portrait& p, const Portrait* reference, const Profile& profile)
{
    const auto part = [&] (Zone z)
    {
        const auto now = p.tone[z] - anchorOf (p.tone);
        auto gap = (reference != nullptr ? reference->tone[z] - anchorOf (reference->tone) : profile.tone[z].usual) - now;
        const auto share = reference != nullptr ? 0.6f : 0.4f;
        gap = gap > 0.5f ? gap - 0.5f : gap < -0.5f ? gap + 0.5f : 0.0f;
        return std::round (std::clamp (share * gap, -3.0f, 3.0f) * 10) / 10;
    };
    return { part (lows), part (mud), part (presence), part (air) };
}

/** La couleur reste celle du preset, sauf là où elle pousserait le morceau hors de la plage du commerce (ou loin de la référence) :
    un grave déjà lourd ou un aigu déjà brillant reçoivent moins de lampe. */
/** Ce que la lampe ajoute à chaque zone, par rapport aux médiums. */
inline std::array<float, numZones> tubeTone (const TubeSettings& t)
{
    std::array<float, numZones> added;
    for (size_t z = 0; z < numZones; ++z) added[z] = (float) TubeEq::responseDb (t, std::sqrt (zoneHz[z][0] * zoneHz[z][1]));
    const auto anchor = anchorOf (added);
    for (auto& a : added) a -= anchor;
    return added;
}

inline void fitTube (TubeSettings& t, const std::array<float, 4>& eqDb, const Portrait& p, const Portrait* reference, const Profile& profile)
{
    std::array<float, numZones> added;
    const auto measure = [&]
    {
        added = tubeTone (t);
    };
    const auto fit = [&] (Zone z, float correction, float& gain)
    {
        measure();
        const auto now = p.tone[z] - anchorOf (p.tone) + correction;
        const auto most = 1.0f + (reference != nullptr ? reference->tone[z] - anchorOf (reference->tone) + 1.5f : profile.tone[z].high);
        const auto room = std::max (0.0f, most - now);
        if (added[z] > 0.05f && added[z] > room) gain = std::round (gain * room / added[z] * 10) / 10;
    };
    fit (lows, eqDb[0], t.weight);
    fit (presence, eqDb[2], t.forward);
    fit (air, eqDb[3], t.air);
}

/** Règle toute la chaîne pour un extrait, en la faisant tourner dessus. Le caractère vient des réglages de départ
    (ratio, temps, lampe) ; l'entrée, le timbre, la dose de colle, l'image et le volume viennent du morceau. */
class AutoMaster
{
public:
    AutoMaster (const Excerpt& e, const std::atomic<bool>& stopFlag) : x (e), stop (stopFlag) {}

    Verdict solve (Settings s, float songTarget, const Portrait* reference, int mode = 0)
    {
        Verdict v;
        v.portrait = paint (x);
        if (! v.portrait.valid) return v;
        const auto& p = v.portrait;
        const auto matching = reference != nullptr && reference->valid;
        const auto& profile = profileOf (mode);

        s.eqOn = s.glueOn = s.imageOn = true;
        s.inputDb = std::clamp (-18.0f - p.lufs, -24.0f, 24.0f);
        s.eqHz = Settings().eqHz;
        // La lampe apporte sa texture ; l'égaliseur compense son effet sur l'équilibre, qui reste celui du mode.
        // À l'examen, garder l'équilibre de la lampe éloignait le résultat des titres du commerce.
        s.eqDb = toneCorrection (p, matching ? reference : nullptr, profile);
        fitTube (s.tube, s.eqDb, p, matching ? reference : nullptr, profile);
        {
            const auto added = tubeTone (s.tube);
            const Zone bands[] { lows, mud, presence, air };
            for (size_t b = 0; b < 4; ++b) s.eqDb[b] = std::round (std::clamp (s.eqDb[b] - added[(size_t) bands[b]], -3.0f, 3.0f) * 10) / 10;
        }
        s.cutHz = cutOff; // jamais de coupe-bas décidé à la place du musicien

        // Image : la moitié de l'écart à la largeur habituelle du mode (ou de la référence), au-delà d'une marge de 0,5 dB.
        const auto width = [&] (float now, float wanted, float low, float high)
        {
            auto gap = wanted - now;
            gap = gap > 0.5f ? gap - 0.5f : gap < -0.5f ? gap + 0.5f : 0.0f;
            return now < -35 ? 1.0f : std::round (std::clamp (toGain ((matching ? 0.6f : 0.5f) * gap), low, high) * 100) / 100;
        };
        s.widthMid = width (p.sideMid, matching ? reference->sideMid : profile.sideMid.usual, 0.85f, 1.25f);
        s.widthHigh = width (p.sideHigh, matching ? reference->sideHigh : profile.sideHigh.usual, 0.85f, 1.35f);
        const auto missing = std::clamp ((-22.0f - p.sideMid) / 15.0f, 0.0f, 1.0f); // presque mono : rien à élargir, il faut créer
        s.open = matching && reference->sideMid < -22 ? 0.0f : std::round (0.35f * missing * 100) / 100;
        if (p.sideLow > -10) s.monoHz = std::max (s.monoHz, 120.0f); // plus large dans le grave que 90 % des titres

        // Colle : 1,5 dB en moyenne, moins si le mix arrive déjà compressé.
        const auto wantedGlue = std::clamp ((p.peakToLoudness - 7) * 0.35f, 0.3f, 1.5f);
        float low = -40, high = 0;
        for (int i = 0; i < 8 && ! stop; ++i)
        {
            s.threshold = 0.5f * (low + high);
            (averageGlue (s) > wantedGlue ? low : high) = s.threshold;
        }
        s.threshold = std::round (s.threshold * 10) / 10;

        // Avec une référence, c'est son passage fort qui donne le volume.
        auto targetLufs = matching ? std::max (reference->lufs, p.lufs) : loudPassageGoal (songTarget, p.lufs);
        // Pas plus serré que les titres les plus denses du mode : au-delà, le limiteur pompe et le morceau s'écrase.
        // Un mix déjà plus dense que cela n'est pas monté davantage.
        const auto loudest = std::max (s.ceilingDb - profile.tightestPlr, std::min (p.lufs, s.ceilingDb - 3.0f));
        v.wantedLufs = targetLufs;
        targetLufs = std::min (targetLufs, loudest);

        // Volume : la poussée atteint la cible ; si le limiteur force, l'écrêteur en prend davantage.
        s.clip = std::clamp (s.clip, 0.2f, 0.7f);
        s.pushDb = std::clamp (targetLufs + 20.0f, -6.0f, 24.0f);
        for (int attempt = 0; attempt < 4 && ! stop; ++attempt)
        {
            for (int i = 0; i < 7 && ! stop; ++i)
            {
                run (s, v);
                const auto error = targetLufs - v.lufs;
                if (std::abs (error) < 0.15f) break;
                const auto next = std::clamp (s.pushDb + 1.15f * error, -6.0f, 24.0f);
                if (std::abs (next - s.pushDb) < 0.05f) break;
                s.pushDb = std::round (next * 10) / 10;
            }
            if (v.limiterDb < 1.5f || s.clip > 0.89f) break;
            s.clip = std::min (0.9f, std::round ((s.clip + 0.2f) * 100) / 100);
        }
        // Le limiteur ne doit pas travailler plus de 1,5 dB en moyenne : on renonce plutôt à un peu de volume.
        for (int i = 0; i < 8 && ! stop && v.limiterDb > 1.5f; ++i) { s.pushDb = std::round ((s.pushDb - 0.5f) * 10) / 10; run (s, v); }
        run (s, v); // toujours mesurer les réglages finalement rendus
        v.settings = s;
        v.matched = matching;
        v.strained = v.lufs < v.wantedLufs - 0.7f;
        v.ok = ! stop;
        return v;
    }

private:
    float averageGlue (const Settings& s) const
    {
        Equaliser eq; Glue glue;
        eq.prepare (x.rate); glue.prepare (x.rate);
        eq.reset(); glue.reset();
        eq.set (s, true); glue.set (s, true);
        const auto in = toGain (s.inputDb);
        double sum = 0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            float f[2] { x.left[i] * in, x.right[i] * in };
            eq.process (f);
            sum += glue.process (f);
        }
        return (float) (sum / (double) x.size());
    }

    void run (const Settings& s, Verdict& v) const
    {
        MasterEngine engine; engine.prepare (x.rate);
        LoudnessMeter meter; meter.prepare (x.rate);
        engine.beginBlock (s);
        double glue = 0, limit = 0;
        for (size_t i = 0; i < x.size(); ++i)
        {
            float f[2] { x.left[i], x.right[i] };
            const auto m = engine.process (f);
            meter.process (f[0], f[1]);
            glue += m.glue; limit += m.limit;
        }
        v.lufs = meter.integrated();
        v.glueDb = (float) (glue / (double) x.size());
        v.limiterDb = (float) (limit / (double) x.size());
    }

    const Excerpt& x;
    const std::atomic<bool>& stop;
};
}
