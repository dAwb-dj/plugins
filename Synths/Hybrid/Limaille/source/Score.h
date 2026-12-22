#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>
#include "Spec.h"

/** Ce que joue l'arpégiateur et ce que contiennent les clips, avec leur écriture en texte dans les presets et les projets. Sans JUCE. */
namespace limaille
{
constexpr int slotsPerBank = 12, stepCount = 32, clipNotes = 1024;
enum class ArpShape { up, down, upDown, downUp, inward, outward, played, random, chord, count };
inline const std::vector<std::string> arpShapeNames { "Up", "Down", "Up and Down", "Down and Up", "Inward", "Outward", "As Played", "Random", "Chord" };

namespace detail
{
inline std::vector<std::string> cut (const std::string& s, char at)
{ std::vector<std::string> v; size_t from = 0; while (from <= s.size()) { auto to = s.find (at, from); if (to == std::string::npos) to = s.size(); v.push_back (s.substr (from, to - from)); from = to + 1; } return v; }
inline float number (const std::string& s, float otherwise) { char* end = nullptr; const auto v = std::strtof (s.c_str(), &end); return end == s.c_str() || ! std::isfinite (v) ? otherwise : v; }
inline std::string text (float v) { char b[32]; std::snprintf (b, sizeof b, "%.4g", (double) v); return b; }
/** Lit « nom=valeur;nom=valeur ». */
template <typename Use> void fields (const std::string& s, Use&& use) { for (const auto& part : cut (s, ';')) if (const auto e = part.find ('='); e != std::string::npos) use (part.substr (0, e), part.substr (e + 1)); }
}

struct ArpStep
{
    bool on = true; int key = 0, shift = 0; float velocity = 1, gate = 1, chance = 1; int ratchet = 1; // key : 0 suit la forme, 1 à 8 la touche tenue de ce rang
    bool operator== (const ArpStep& o) const { return on == o.on && key == o.key && shift == o.shift && velocity == o.velocity && gate == o.gate && chance == o.chance && ratchet == o.ratchet; }
};

struct Arp
{
    ArpShape shape = ArpShape::up; int rate = 12, octaves = 1, repeat = 1, offset = 0, length = 16; float gate = 0.6f, chance = 1, swing = 0, velocity = 1; bool grid = true, latch = false;
    std::array<ArpStep, stepCount> steps {};

    float stepBeats() const { return divisions[std::clamp (rate, 0, 15)].beats; }
    std::string text() const
    {
        using detail::text; std::string s = "shape=" + std::to_string ((int) shape) + ";rate=" + std::to_string (rate) + ";oct=" + std::to_string (octaves) + ";repeat=" + std::to_string (repeat) + ";offset=" + std::to_string (offset)
            + ";gate=" + text (gate) + ";chance=" + text (chance) + ";swing=" + text (swing) + ";vel=" + text (velocity) + ";grid=" + (grid ? "1" : "0") + ";latch=" + (latch ? "1" : "0") + ";steps=";
        for (int i = 0; i < length; ++i)
        {
            const auto& p = steps[(size_t) i]; if (i > 0) s += "|";
            if (! p.on) s += "-"; const auto bare = [&] { auto q = p; q.on = true; return q == ArpStep(); }(); if (bare) { if (p.on) s += "x"; continue; }
            s += std::to_string (p.key) + "," + std::to_string (p.shift) + "," + text (p.velocity) + "," + text (p.gate) + "," + text (p.chance) + "," + std::to_string (p.ratchet);
        }
        return s;
    }
    /** Un pas : « x » joue, « - » se tait, ou « touche,décalage,vélocité,durée,chance,répétitions » ; les derniers champs peuvent manquer. */
    static Arp parse (const std::string& s)
    {
        Arp a; using detail::number;
        detail::fields (s, [&] (const std::string& k, const std::string& v)
        {
            const auto n = number (v, 0); const auto i = (int) std::lround (std::clamp (n, -1000.0f, 1000.0f));
            if (k == "shape") a.shape = (ArpShape) std::clamp (i, 0, (int) ArpShape::count - 1); else if (k == "rate") a.rate = std::clamp (i, 0, 15); else if (k == "oct") a.octaves = std::clamp (i, 1, 4);
            else if (k == "repeat") a.repeat = std::clamp (i, 1, 8); else if (k == "offset") a.offset = std::clamp (i, 0, stepCount - 1); else if (k == "gate") a.gate = std::clamp (n, 0.05f, 2.0f);
            else if (k == "chance") a.chance = std::clamp (n, 0.0f, 1.0f); else if (k == "swing") a.swing = std::clamp (n, 0.0f, 1.0f); else if (k == "vel") a.velocity = std::clamp (n, 0.0f, 1.0f); else if (k == "grid") a.grid = i != 0; else if (k == "latch") a.latch = i != 0;
            else if (k == "steps")
            {
                const auto parts = detail::cut (v, '|'); a.length = std::clamp ((int) parts.size(), 1, stepCount);
                for (int p = 0; p < a.length; ++p)
                {
                    auto t = parts[(size_t) p]; auto& to = a.steps[(size_t) p]; if (! t.empty() && t[0] == '-' && (t.size() == 1 || t.find (',') != std::string::npos)) { to.on = false; t = t.substr (1); }
                    if (t.empty() || t == "x") continue; const auto f = detail::cut (t, ','); const auto get = [&] (size_t q, float def, float lo, float hi) { return q < f.size() ? std::clamp (number (f[q], def), lo, hi) : def; };
                    to.key = (int) get (0, 0, 0, 8); to.shift = (int) std::lround (get (1, 0, -24, 24)); to.velocity = get (2, 1, 0, 1); to.gate = get (3, 1, 0.05f, 2); to.chance = get (4, 1, 0, 1); to.ratchet = (int) get (5, 1, 1, 8);
                }
            }
        });
        return a;
    }
};

struct ClipNote { float start = 0, length = 0.25f; int note = 60; float velocity = 0.8f; };
struct ClipPoint { float x, y; };

struct Phrase
{
    float length = 4; bool loop = true, song = false, latch = false; int launch = 0; // launch : tout de suite, au temps, à la mesure
    std::vector<ClipNote> notes; std::array<std::vector<ClipPoint>, macroCount> lanes; // position en temps, valeur de 0 à 1

    /** À appeler après une modification : notes dans l'ordre, dans les limites. */
    void tidy()
    {
        length = std::clamp (length, 0.25f, 256.0f); if (notes.size() > (size_t) clipNotes) notes.resize ((size_t) clipNotes);
        for (auto& n : notes) { n.start = std::max (0.0f, n.start); n.length = std::clamp (n.length, 0.01f, 256.0f); n.note = std::clamp (n.note, 0, 127); n.velocity = std::clamp (n.velocity, 0.01f, 1.0f); }
        std::stable_sort (notes.begin(), notes.end(), [] (const ClipNote& a, const ClipNote& b) { return a.start < b.start; });
        for (auto& l : lanes) { if (l.size() > 256) l.resize (256); for (auto& p : l) p = { std::max (0.0f, p.x), std::clamp (p.y, 0.0f, 1.0f) }; std::stable_sort (l.begin(), l.end(), [] (const ClipPoint& a, const ClipPoint& b) { return a.x < b.x; }); }
    }
    bool moves() const { for (const auto& l : lanes) if (! l.empty()) return true; return false; }
    bool empty() const { return notes.empty() && ! moves(); }
    static float at (const std::vector<ClipPoint>& l, float x)
    {
        if (l.empty()) return 0; if (x <= l.front().x) return l.front().y;
        const auto it = std::upper_bound (l.begin(), l.end(), x, [] (float v, const ClipPoint& p) { return v < p.x; }); if (it == l.end()) return l.back().y;
        const auto& a = *(it - 1); return a.y + (it->y - a.y) * (x - a.x) / std::max (1.0e-6f, it->x - a.x);
    }
    std::string text() const
    {
        using detail::text; std::string s = "len=" + text (length) + ";loop=" + (loop ? "1" : "0") + ";song=" + (song ? "1" : "0") + ";latch=" + (latch ? "1" : "0") + ";launch=" + std::to_string (launch) + ";notes=";
        for (size_t i = 0; i < notes.size(); ++i) { char b[64]; std::snprintf (b, sizeof b, "%.6g,%.5g,%d,%.3g", (double) notes[i].start, (double) notes[i].length, notes[i].note, (double) notes[i].velocity); if (i > 0) s += "|"; s += b; }
        for (int m = 0; m < macroCount; ++m) if (const auto& l = lanes[(size_t) m]; ! l.empty()) { s += ";m" + std::to_string (m + 1) + "="; for (size_t i = 0; i < l.size(); ++i) { char b[48]; std::snprintf (b, sizeof b, "%s%.6g,%.4g", i > 0 ? "|" : "", (double) l[i].x, (double) l[i].y); s += b; } }
        return s;
    }
    static Phrase parse (const std::string& s)
    {
        Phrase c; using detail::number;
        detail::fields (s, [&] (const std::string& k, const std::string& v)
        {
            if (k == "len") c.length = number (v, 4); else if (k == "loop") c.loop = v == "1"; else if (k == "song") c.song = v == "1"; else if (k == "latch") c.latch = v == "1"; else if (k == "launch") c.launch = std::clamp ((int) number (v, 0), 0, 2);
            else if (k == "notes") { for (const auto& t : detail::cut (v, '|')) if (const auto f = detail::cut (t, ','); f.size() >= 3) c.notes.push_back ({ number (f[0], 0), number (f[1], 0.25f), (int) number (f[2], 60), f.size() > 3 ? number (f[3], 0.8f) : 0.8f }); }
            else if (k.size() == 2 && k[0] == 'm' && k[1] >= '1' && k[1] < '1' + macroCount) { for (const auto& t : detail::cut (v, '|')) if (const auto f = detail::cut (t, ','); f.size() >= 2) c.lanes[(size_t) (k[1] - '1')].push_back ({ number (f[0], 0), number (f[1], 0) }); }
        });
        c.tidy(); return c;
    }
};

/** La banque d'un preset : douze motifs et douze clips. */
struct Score { std::array<std::shared_ptr<const Arp>, slotsPerBank> arps; std::array<std::shared_ptr<const Phrase>, slotsPerBank> clips; };

//==============================================================================
struct Scale { const char* name; unsigned notes; }; // un bit par demi-ton au-dessus de la tonique
inline constexpr Scale scales[] { { "All Notes", 0xfff }, { "Major", 0b101010110101 }, { "Minor", 0b010110101101 }, { "Harmonic Minor", 0b100110101101 }, { "Melodic Minor", 0b101010101101 }, { "Dorian", 0b011010101101 }, { "Phrygian", 0b010110101011 },
                                  { "Lydian", 0b101011010101 }, { "Mixolydian", 0b011010110101 }, { "Locrian", 0b010101101011 }, { "Major Pentatonic", 0b001010010101 }, { "Minor Pentatonic", 0b010010101001 }, { "Blues", 0b010011101001 }, { "Whole Tone", 0b010101010101 }, { "Diminished", 0b101101101101 }, { "Double Harmonic", 0b100110110011 } };
inline std::vector<std::string> scaleNames() { std::vector<std::string> v; for (const auto& s : scales) v.push_back (s.name); return v; }
/** La note de la gamme la plus proche, celle du dessous en cas d'égalité. */
inline int inScale (int note, int root, int scale)
{
    const auto has = [&] (int n) { return (scales[(size_t) std::clamp (scale, 0, (int) std::size (scales) - 1)].notes >> (((n - root) % 12 + 12) % 12) & 1u) != 0; };
    for (int d = 0; d < 12; ++d) { if (note - d >= 0 && has (note - d)) return note - d; if (note + d <= 127 && has (note + d)) return note + d; } return note;
}
}
