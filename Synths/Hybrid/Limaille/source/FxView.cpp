#include "FxView.h"

namespace limaille
{
void FxView::paint (juce::Graphics& g)
{
    const auto kind = plugin.kind (unit); const auto& knobs = kindOf (kind).knobs; float v[knobCount] {}, raw[knobCount] {};
    for (size_t k = 0; k < knobCount; ++k) { raw[k] = plugin.plain (fxParam (unit, fx::knob + (int) k)); if (k < knobs.size()) v[k] = knobs[k].toPlain (raw[k]); }
    const auto mode = (int) plugin.plain (fxParam (unit, fx::mode)); const auto on = plugin.plain (fxParam (unit, fx::on)) > 0.5f; const auto mix = plugin.plain (fxParam (unit, fx::mix));
    const auto w = (float) getWidth(), h = (float) getHeight(), middle = h * 0.5f; const auto ink = on ? palette.accent : palette.edge, soft = ink.withAlpha (0.45f);

    canvas.paint (g, getLocalBounds(), 0, [this] (juce::Graphics& b) { drawBack (b); }, [&] (Canvas& c)
    {
        heights.assign ((size_t) c.columns(), middle);
        const auto each = [&] (auto&& f) { for (int i = 0; i < c.columns(); ++i) heights[(size_t) i] = f (juce::jlimit (0.0f, 1.0f, (c.toPoints (i) - 3) / (w - 6))); };
        const auto line = [&] (juce::Colour colour, float thick = 1.5f) { c.curve (heights, thick, colour, 3); };
        const auto hzOf = [] (float x) { return 20 * std::exp2 (x * 9.965784f); }; const auto xOf = [w] (float hz) { return 3 + (w - 6) * std::log2 (hz / 20) / 9.965784f; };
        const auto dbLine = [&] (auto&& response, float top, float bottom) { each ([&] (float x) { return 3 + (h - 6) * (top - juce::jlimit (bottom, top, response (hzOf (x)))) / (top - bottom); }); c.below (heights, 0.25f, 0.02f, ink); line (ink); };
        // Une traîne de grains qui retombent : la hauteur suit l'énergie, l'angle la largeur.
        const auto tail = [&] (float seconds, float start, float lean, bool backwards)
        {
            constexpr auto span = 4.0f; Random r; for (float x = 6; x < w - 4; x += 5)
            {
                const auto t = (x - 6) / (w - 12) * span - start; const auto e = t < 0 ? 0.0f : backwards ? (t < seconds ? std::exp (4 * (t / seconds - 1)) : 0.0f) : std::exp (-5 * t / seconds), tall = juce::jmax (1.0f, e * (middle - 5) * (0.65f + 0.35f * r.unit()));
                c.grain (x, middle, lean * 2.5f * (r.unit() - 0.5f) * e, tall, e > 0.02f ? 1.6f : 1.0f, e > 0.25f ? ink : soft);
            }
        };
        switch (kind)
        {
            case Fx::reverb: tail (v[1], v[4] * 4, v[5] * 3, false); break;
            case Fx::convolver: { static constexpr float spans[] { 1.6f, 2, 1.3f, 0.35f, 0.9f, 1.4f, 2, 1.2f }; tail (spans[juce::jlimit (0, 7, mode)] * v[0] * 1.4f, v[1] * 4, v[4] * 3, mode == 7); break; }
            case Fx::delay:
            {
                const auto beat = 0.5f; const auto time = [&] (int k) { return v[2] > 0.5f ? divisions[divisionAt (raw[k])].beats * beat : freeTime (raw[k]); }; const auto l = time (0), r = mode == 1 ? time (0) : time (1);
                c.rect ({ 4, 4, 2, h - 8 }, soft); auto a = 1.0f; constexpr auto span = 3.0f;
                for (int k = 1; k < 24 && a > 0.04f; ++k)
                {
                    const auto tall = a * (middle - 5); const auto bar = [&] (float t, bool up) { if (const auto x = 5 + (w - 10) * t / span; x < w - 4) c.grain (x, up ? middle - 1 - tall * 0.5f : middle + 1 + tall * 0.5f, 0, tall * 0.5f, 2.2f, ink); };
                    if (mode == 1) bar (l * (float) k, k % 2); else if (mode == 3) { if (k == 1) { bar (l, true); bar (l, false); } bar (r * (float) k, true); bar (r * (float) k, false); } else { bar (l * (float) k, true); bar (r * (float) k, false); } a *= juce::jmin (1.0f, v[3]);
                }
                break;
            }
            case Fx::distortion:
            {
                const auto push = dbToGain (v[0]) ; const auto levels = std::exp2 (9 - 7.5f * v[4]), hold = juce::jmax (4.0f, 60 * std::exp2 (-6 * v[4]) + 4);
                each ([&] (float x) { const auto in = mode == 8 ? wave (std::floor (x * hold) / hold) : 2 * x - 1; const auto y = Distortion::smooth (mode) ? Distortion::shape (mode, in * juce::jmin (push, 12.0f), v[1]) : mode == 7 ? std::round (juce::jlimit (-1.0f, 1.0f, in * push) * levels) / levels : in; return middle - y * (middle - 5); });
                line (ink); break;
            }
            case Fx::compressor:
            {
                each ([&] (float x) { const auto in = -72 + 72 * x, over = in - v[0], slope = 1 - 1 / v[1]; const auto out = in + (over > 0 ? -slope * over : juce::jmin (24.0f, -over * slope) * v[5] * juce::jlimit (0.0f, 1.0f, (in + 80) / 20)) + v[4]; return h - 3 - (h - 6) * juce::jlimit (0.0f, 1.0f, (out + 72) / 72); });
                c.below (heights, 0.25f, 0.02f, ink); line (ink); c.rect ({ 3 + (w - 6) * (v[0] + 72) / 72, 3, 1, h - 6 }, soft); break;
            }
            case Fx::eq:
                dbLine ([&] (float hz)
                {
                    using C = std::complex<float>; const auto bell = [] (float x, float k, float a, float b, float l) { const C s (0, x), d = s * s + k * s + 1.0f; return a + (b * s + l) / d; }; const auto amp = [] (float db) { return std::exp (db * 0.0575646f); }; constexpr auto k = 1.41421356f;
                    const auto a = amp (v[1]), b = amp (v[3]), e = amp (v[6]);
                    const auto low = mode == 1 || mode == 3 ? bell (hz / v[0], k, 1, -k, -1) : bell (hz / v[0] * std::sqrt (a), k, 1, k * (a - 1), a * a - 1), mid = bell (hz / v[2], 1 / (v[4] * b), 1, (b * b - 1) / (v[4] * b), 0), high = mode >= 2 ? bell (hz / v[5], k, 0, 0, 1) : bell (hz / v[5] / std::sqrt (e), k, e * e, k * (1 - e) * e, 1 - e * e);
                    return 20 * std::log10 (std::abs (low * mid * high) + 1.0e-4f);
                }, 20, -20); break;
            case Fx::filter: dbLine ([&] (float hz) { return filterResponse ((FilterType) juce::jlimit (0, (int) filterNames.size() - 1, mode), v[0], v[1], v[3], mix, 1, hz); }, 18, -36); break;
            case Fx::chorus: case Fx::flanger: case Fx::phaser:
            {
                const auto count = kind == Fx::chorus ? 2 + 2 * mode : 2; const auto wide = kind == Fx::chorus ? 1.0f / (float) count : 0.5f * v[5], cycles = 1 + 3 * raw[0];
                for (int k = 0; k < count; ++k) { each ([&] (float x) { return middle - (middle - 6) * v[2] * wave (x * cycles + (float) k * wide); }); line (k == 0 ? ink : soft, k == 0 ? 1.5f : 1.0f); }
                break;
            }
            case Fx::shifter: for (float x = 8; x < w - 6; x += 9) { const auto lean = juce::jlimit (-7.0f, 7.0f, 7 * std::cbrt ((v[0] + v[1]) / 2000)); c.grain (x, middle - 7, lean, 5, 1.6f, ink); c.grain (x, middle + 7, mode == 1 ? -lean : lean, 5, 1.6f, mode == 2 ? soft : ink); } break;
            case Fx::widener:
            {
                const auto voices = (int) v[0]; for (int k = 0; k < voices; ++k) { const auto place = voices == 1 ? 0.0f : 2 * (float) k / (float) (voices - 1) - 1, x = w * 0.5f + (k % 2 ? 1.0f : -1.0f) * v[3] * (0.3f + 0.7f * std::abs (place)) * (w * 0.45f); c.grain (x, middle, place * v[1] * 0.2f, middle - 6, 2, ink); }
                c.grain (w * 0.5f, middle, 0, middle - 4, 1, palette.text); break;
            }
            case Fx::utility:
            {
                const auto centre = w * (0.5f + 0.42f * v[0]), half = w * 0.2f * v[1]; for (int k = -5; k <= 5; ++k) { const auto x = centre + half * (float) k / 5; if (x > 4 && x < w - 4) c.grain (x, middle, 0, (middle - 5) * (1 - 0.11f * std::abs ((float) k)), 1.6f, ink); } break;
            }
            case Fx::splitTwo: case Fx::splitThree:
            {
                const auto three = kind == Fx::splitThree; const float edges[] { 3, xOf (v[0]), three ? xOf (v[1]) : w - 3, w - 3 };
                for (int b = 0; b < (three ? 3 : 2); ++b) { const auto db = v[(three ? 2 : 1) + b], tall = (h - 8) * juce::jlimit (0.03f, 1.0f, (db + 24) / 36); c.rect ({ edges[b] + 1.5f, h - 4 - tall, edges[b + 1] - edges[b] - 3, tall }, ink.withAlpha (0.2f + 0.15f * (float) b)); if (b > 0) c.rect ({ edges[b] - 0.5f, 3, 1, h - 6 }, palette.text); }
                break;
            }
            case Fx::splitSides: for (int b = 0; b < 2; ++b) { const auto half = (w - 12) * 0.5f * juce::jlimit (0.02f, 1.0f, (v[b] + 24) / 36); c.rect ({ w * 0.5f - half, 6 + (float) b * (middle - 2), 2 * half, middle - 8 }, ink.withAlpha (b == 0 ? 0.45f : 0.25f)); } break;
            default: break;
        }
    });
}
}
