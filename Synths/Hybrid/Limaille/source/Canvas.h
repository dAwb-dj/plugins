#pragma once
#include "Widgets.h"

namespace limaille
{
/** Petite toile de pixels pour ce qui bouge : grains, courbes lumineuses, remplissages. Le fond est peint une fois puis recopié ;
    chaque trait n'écrit que les pixels qu'il touche, sans construire de tracé. Coordonnées en points, comme le reste de l'interface. */
class Canvas
{
public:
    /** Prépare la toile sur son fond, laisse « draw » écrire dessus, puis la pose dans g. */
    template <typename Back, typename Draw>
    void paint (juce::Graphics& g, juce::Rectangle<int> area, juce::int64 backKey, Back&& back, Draw&& draw)
    {
        const auto s = g.getInternalContext().getPhysicalPixelScaleFactor();
        const auto w = juce::jmax (1, juce::roundToInt ((float) area.getWidth() * s)), h = juce::jmax (1, juce::roundToInt ((float) area.getHeight() * s));
        if (! image.isValid() || image.getWidth() != w || image.getHeight() != h || backKey != shownKey)
        {
            shownKey = backKey; scale = (float) w / (float) area.getWidth(); width = w; height = h;
            image = juce::Image (juce::Image::ARGB, w, h, true);
            { juce::Graphics b (image); b.addTransform (juce::AffineTransform::scale (scale)); back (b); }
            const juce::Image::BitmapData from (image, juce::Image::BitmapData::readOnly);
            clean.resize ((size_t) (w * h)); for (int y = 0; y < h; ++y) std::memcpy (clean.data() + y * w, from.getLinePointer (y), (size_t) w * 4);
        }
        {
            const juce::Image::BitmapData to (image, juce::Image::BitmapData::writeOnly); pixels = to.data; stride = to.lineStride;
            for (int y = 0; y < h; ++y) std::memcpy (to.getLinePointer (y), clean.data() + y * w, (size_t) w * 4);
            draw (*this); pixels = nullptr;
        }
        juce::Graphics::ScopedSaveState keep (g); g.setOpacity (1.0f); g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        g.drawImageTransformed (image, juce::AffineTransform::scale (1 / scale).translated ((float) area.getX(), (float) area.getY()));
    }

    int columns() const { return width; }
    float toPoints (int column) const { return ((float) column + 0.5f) / scale; }

    /** Un grain : court segment épais, centré, porté par (dx, dy). */
    void grain (float x, float y, float dx, float dy, float thickness, juce::Colour c)
    {
        x *= scale; y *= scale; dx *= scale; dy *= scale; const auto half = 0.5f * thickness * scale + 0.5f, reachX = std::abs (dx) + half, reachY = std::abs (dy) + half;
        const auto inverse = 1 / juce::jmax (1.0e-4f, dx * dx + dy * dy); const Ink ink (c);
        for (int py = juce::jmax (0, (int) (y - reachY)), y1 = juce::jmin (height - 1, (int) (y + reachY)); py <= y1; ++py)
        {
            auto* __restrict p = reinterpret_cast<juce::uint32*> (row (py)); const auto ry = (float) py + 0.5f - y;
            for (int px = juce::jmax (0, (int) (x - reachX)), x1 = juce::jmin (width - 1, (int) (x + reachX)); px <= x1; ++px)
            {
                const auto rx = (float) px + 0.5f - x, t = juce::jlimit (-1.0f, 1.0f, (rx * dx + ry * dy) * inverse), ex = rx - t * dx, ey = ry - t * dy, d2 = ex * ex + ey * ey;
                const auto cover = juce::jlimit (0.0f, 1.0f, half - std::sqrt (d2)); p[px] = ink.blend (p[px], (juce::uint32) (int) (ink.a * cover));
            }
        }
    }

    /** Courbe lumineuse : une hauteur (en points) par colonne de pixels. « margin » : rien sur les bords. */
    void curve (const std::vector<float>& heights, float thickness, juce::Colour c, float margin = 0) { stretch (heights, thickness, c, margin, (float) width / scale - margin); }
    /** La même, d'une abscisse à une autre. */
    void stretch (const std::vector<float>& heights, float thickness, juce::Colour c, float from, float to)
    {
        const Ink ink (c); const auto core = 0.5f * thickness * scale + 0.5f, reach = core + 4.0f * scale;
        const auto first = juce::jmax (0, juce::roundToInt (from * scale)), count = juce::jmin (width, (int) heights.size(), juce::roundToInt (to * scale));
        for (int x = first; x < count; ++x)
        {
            const auto y = heights[(size_t) x] * scale, before = 0.5f * (y + heights[(size_t) juce::jmax (first, x - 1)] * scale), after = 0.5f * (y + heights[(size_t) juce::jmin (count - 1, x + 1)] * scale);
            const auto low = juce::jmin (before, after, y), high = juce::jmax (before, after, y), slope = std::abs (after - before);
            // Au-delà du trait, sa pente ne compte que si la courbe continue de ce côté : sinon chaque angle finirait en pointe.
            auto above = 1.0f, under = 1.0f;
            if (slope > 0.3f)
            {
                auto top = low, bottom = high; for (int i = juce::jmax (first, x - 2); i <= juce::jmin (count - 1, x + 2); ++i) { top = juce::jmin (top, heights[(size_t) i] * scale); bottom = juce::jmax (bottom, heights[(size_t) i] * scale); }
                const auto lean = [slope] (float more) { const auto s = juce::jmin (slope, 0.5f * more); return 1 / std::sqrt (1 + s * s); }; above = lean (low - top); under = lean (bottom - high);
            }
            for (int py = juce::jmax (0, (int) (low - juce::jmin (reach / above, 3 * reach))), end = juce::jmin (height - 1, (int) (high + juce::jmin (reach / under, 3 * reach))); py <= end; ++py)
            {
                const auto at = (float) py + 0.5f, d = juce::jmax (0.0f, (low - at) * above, (at - high) * under); if (d >= reach) continue;
                const auto far = 1 - d / reach; ink.on (row (py) + 4 * x, juce::jmin (1.0f, juce::jlimit (0.0f, 1.0f, core - d) + 0.32f * far * far));
            }
        }
    }

    /** Remplit sous une courbe, en s'éteignant vers le bas. */
    void below (const std::vector<float>& heights, float from, float to, juce::Colour c)
    {
        const Ink ink (c); const auto count = juce::jmin (width, (int) heights.size()); shade.resize ((size_t) height);
        for (int y = 0; y < height; ++y) shade[(size_t) y] = from + (to - from) * (float) y / (float) height;
        for (int y = 0; y < height; ++y) { auto* __restrict p = reinterpret_cast<juce::uint32*> (row (y)); const auto* __restrict tops = heights.data(); const auto at = ((float) y + 0.5f) / scale; const auto k = (juce::uint32) (int) (ink.a * shade[(size_t) y]); if (k > 0) for (int x = 0; x < count; ++x) p[x] = at > tops[x] ? ink.blend (p[x], k) : p[x]; }
    }

    /** Remet le fond sur un bord de « margin » points : ce qui a débordé n'y laisse pas de trace, puisque ce bord n'est pas redessiné à chaque image. */
    void restore (int margin)
    {
        const auto m = juce::jmin (width / 2, height / 2, (int) std::ceil ((float) margin * scale)); const auto copy = [&] (int x, int y, int n) { std::memcpy (row (y) + 4 * x, clean.data() + y * width + x, (size_t) n * 4); };
        for (int y = 0; y < height; ++y) if (y < m || y >= height - m) copy (0, y, width); else { copy (0, y, m); copy (width - m, y, m); }
    }

    void rect (juce::Rectangle<float> r, juce::Colour c)
    {
        const Ink ink (c); const auto x0 = juce::jmax (0, juce::roundToInt (r.getX() * scale)), x1 = juce::jmin (width, juce::roundToInt (r.getRight() * scale));
        for (int y = juce::jmax (0, juce::roundToInt (r.getY() * scale)), y1 = juce::jmin (height, juce::roundToInt (r.getBottom() * scale)); y < y1; ++y) { auto* p = row (y); for (int x = x0; x < x1; ++x) ink.on (p + 4 * x, 1); }
    }

private:
    struct Ink
    {
        explicit Ink (juce::Colour c) : a (c.getFloatAlpha() * 256), even (packed (c) & 0xff00ff), odd ((packed (c) >> 8) & 0xff00ff) {}
        void on (juce::uint8* p, float cover) const
        {
            juce::uint32 q; std::memcpy (&q, p, 4); q = blend (q, (juce::uint32) (int) (a * cover)); std::memcpy (p, &q, 4);
        }
        /** k de 0 à 256. Deux couleurs à la fois dans un mot. */
        juce::uint32 blend (juce::uint32 q, juce::uint32 k) const
        { return ((((q & 0xff00ff) * (256 - k) + even * k) >> 8) & 0xff00ff) | ((((q >> 8) & 0xff00ff) * (256 - k) + odd * k) & 0xff00ff00); }
        static juce::uint32 packed (juce::Colour c) { juce::PixelARGB p; p.setARGB (255, c.getRed(), c.getGreen(), c.getBlue()); juce::uint32 v; std::memcpy (&v, &p, 4); return v; }
        float a; juce::uint32 even, odd;
    };
    juce::uint8* row (int y) const { return pixels + y * stride; }

    juce::Image image; std::vector<juce::uint32> clean; std::vector<float> shade;
    juce::uint8* pixels = nullptr; int stride = 0, width = 0, height = 0; float scale = 1; juce::int64 shownKey = -1;
};
}
