#pragma once
#include <dsp/Wavetable.h>
#include <memory>
#include "Formula.h"
#include "Score.h"

namespace limaille
{
/** Une table d'ondes dessinée : jusqu'à 64 images d'un cycle, et la façon de passer de l'une à l'autre. Sans JUCE. */
struct Sketch
{
    static constexpr int size = shared::Wavetable::size, most = 64, shownHarmonics = 64;
    enum class Morph { blend, spectral, step };
    using Frame = std::vector<float>;
    std::vector<Frame> frames { sine() }; Morph morph = Morph::blend;

    static Frame sine() { Frame f ((size_t) size); for (int i = 0; i < size; ++i) f[(size_t) i] = (float) std::sin (6.283185307179586 * i / size); return f; }
    static shared::Spectrum spectrum (const Frame& f) { shared::Spectrum s (f.begin(), f.end()); shared::fft (s, -1); for (auto& v : s) v /= size; return s; }
    static Frame wave (shared::Spectrum s) { shared::fft (s, 1); Frame f; for (const auto& v : s) f.push_back ((float) v.real()); return f; }
    static float peak (const Frame& f) { auto p = 0.0f; for (const auto v : f) p = std::max (p, std::abs (v)); return p; }
    static void level (Frame& f) { if (const auto p = peak (f); p > 1.0e-6f) for (auto& v : f) v /= p; }

    /** Niveau des harmoniques 1 à 64 ; 1 pour un sinus plein. */
    static std::vector<float> harmonics (const Frame& f) { const auto s = spectrum (f); std::vector<float> v; for (int h = 1; h <= shownHarmonics; ++h) v.push_back ((float) (2 * std::abs (s[(size_t) h]))); return v; }
    /** Règle un harmonique en gardant sa phase ; un harmonique absent naît en sinus. */
    static void setHarmonic (Frame& f, int h, float amount)
    {
        auto s = spectrum (f); const auto now = std::abs (s[(size_t) h]); const auto way = now > 1.0e-6 ? s[(size_t) h] / now : std::complex<double> (0, -1);
        s[(size_t) h] = 0.5 * amount * way; s[(size_t) (size - h)] = std::conj (s[(size_t) h]); f = wave (std::move (s));
    }

    /** Applique une formule à l'image i : l'onde elle-même, ou le niveau de chaque harmonique. */
    void apply (const Formula& f, int i, bool harmonic)
    {
        auto& to = frames[(size_t) i]; const auto t = frames.size() > 1 ? (double) i / (double) (frames.size() - 1) : 0.0;
        if (! harmonic) { auto next = to; for (int k = 0; k < size; ++k) next[(size_t) k] = (float) f.value ((double) k / size, t, 1, to[(size_t) k]); if (peak (next) > 1) level (next); to = std::move (next); return; }
        const auto old = spectrum (to); shared::Spectrum s ((size_t) size); for (int h = 1; h < size / 2; ++h) { const auto a = f.value ((double) h / shownHarmonics, t, h, 2 * std::abs (old[(size_t) h])); s[(size_t) h] = std::complex<double> (0, -0.5 * a); s[(size_t) (size - h)] = std::conj (s[(size_t) h]); }
        to = wave (std::move (s)); level (to);
    }

    /** La table à jouer. Entre deux images dessinées, « spectral » fait glisser chaque harmonique ; « blend » laisse le moteur fondre l'une dans l'autre. */
    std::unique_ptr<shared::Wavetable> build() const
    {
        const auto n = (int) frames.size(); if (n == 1) return std::make_unique<shared::Wavetable> (2, [&] (int, int i) { return frames[0][(size_t) i]; });
        if (morph == Morph::step) { const auto each = std::max (2, 128 / n); return std::make_unique<shared::Wavetable> (n * each, [&] (int f, int i) { return frames[(size_t) (f / each)][(size_t) i]; }); }
        const auto between = std::max (1, 63 / (n - 1)); if (morph == Morph::blend || between == 1) return std::make_unique<shared::Wavetable> (n, [&] (int f, int i) { return frames[(size_t) f][(size_t) i]; });
        std::vector<shared::Spectrum> all; for (auto f : frames) { level (f); all.push_back (spectrum (f)); }
        Frame held; auto shown = -1;
        return std::make_unique<shared::Wavetable> ((n - 1) * between + 1, [&] (int f, int i)
        {
            if (f != shown)
            {
                shown = f; const auto k = std::min (n - 2, f / between); const auto m = (double) (f - k * between) / between; const auto &a = all[(size_t) k], &b = all[(size_t) k + 1]; shared::Spectrum s ((size_t) size);
                for (int h = 1; h < size / 2; ++h)
                {
                    const auto p = a[(size_t) h], q = b[(size_t) h]; const auto from = std::abs (p), to = std::abs (q); auto angle = from < 1.0e-7 ? std::arg (q) : std::arg (p); if (from >= 1.0e-7 && to >= 1.0e-7) angle += m * std::arg (q * std::conj (p)); // par le plus court chemin
                    s[(size_t) h] = std::polar (from + m * (to - from), angle); s[(size_t) (size - h)] = std::conj (s[(size_t) h]);
                }
                held = wave (std::move (s));
            }
            return held[(size_t) i];
        });
    }

    /** Reprend les images d'une table, 64 au plus. */
    static Sketch from (const shared::Wavetable& t)
    {
        Sketch s; s.frames.clear(); const auto n = t.frameCount(), kept = std::min (n, most);
        for (int k = 0; k < kept; ++k) { const auto* d = t.frame (0, kept > 1 ? (int) std::lround ((double) k * (n - 1) / (kept - 1)) : 0); s.frames.emplace_back (d, d + size); }
        if (kept == 2 && s.frames[0] == s.frames[1]) s.frames.pop_back(); return s;
    }

    //==============================================================================
    /** Écrit en échantillons de 16 bits, en base 64 : une image tient en 5,5 ko. */
    std::string text() const
    {
        static const char* code = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"; std::vector<uint8_t> bytes; bytes.reserve (frames.size() * (size_t) size * 2);
        for (const auto& f : frames) { const auto scale = 32767 / std::max (1.0f, peak (f)); for (const auto v : f) { const auto q = (uint16_t) (int16_t) std::lround (v * scale); bytes.push_back ((uint8_t) (q & 255)); bytes.push_back ((uint8_t) (q >> 8)); } }
        std::string s = std::to_string ((int) morph) + ":"; s.reserve (bytes.size() * 4 / 3 + 8);
        for (size_t i = 0; i < bytes.size(); i += 3) { const auto b = [&] (size_t k) { return i + k < bytes.size() ? (uint32_t) bytes[i + k] : 0u; }; const auto v = b (0) << 16 | b (1) << 8 | b (2); for (int k = 0; k < 4; ++k) s += i + (size_t) k > bytes.size() ? '=' : code[(v >> (18 - 6 * k)) & 63]; }
        return s;
    }
    /** Faux si le texte ne contient pas une seule image entière. */
    static bool parse (const std::string& s, Sketch& out)
    {
        if (s.size() < 3 || s[1] != ':') return false; Sketch k; k.frames.clear(); k.morph = (Morph) std::clamp (s[0] - '0', 0, 2); std::vector<uint8_t> bytes; bytes.reserve (s.size() * 3 / 4); uint32_t v = 0; auto bits = 0;
        for (size_t i = 2; i < s.size(); ++i) { const auto c = s[i]; const auto d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1; if (d < 0) continue; v = v << 6 | (uint32_t) d; if ((bits += 6) >= 8) { bits -= 8; bytes.push_back ((uint8_t) (v >> bits & 255)); } }
        for (size_t f = 0; f < (size_t) most && (f + 1) * (size_t) size * 2 <= bytes.size(); ++f) { Frame w; for (size_t i = 0; i < (size_t) size; ++i) { const auto at = 2 * (f * (size_t) size + i); w.push_back ((float) (int16_t) (uint16_t) (bytes[at] | bytes[at + 1] << 8) / 32767); } k.frames.push_back (std::move (w)); }
        if (k.frames.empty()) return false; out = std::move (k); return true;
    }
};
}
