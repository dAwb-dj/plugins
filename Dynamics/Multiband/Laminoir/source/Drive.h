#pragma once
#include <dsp/Oversampling.h>

namespace laminoir
{
/** Saturation après les trois bandes, comme on en met souvent derrière ce genre de compresseur : elle arrondit les crêtes
    que la remontée a créées et densifie le tout. Douce et presque symétrique (surtout des harmoniques impaires, un peu de paires),
    gain 1 pour les sons faibles : plus on envoie fort, plus elle travaille, comme une machine.
    Tourne à 4 fois la fréquence, pour ne rien replier. Le retard (1 ms environ) est fixe, que la saturation travaille ou non :
    tourner le bouton ne décale jamais le son. */
class Drive
{
public:
    static constexpr int latency = 2 * shared::interpolatorDelay;
    static constexpr float fullDrive = 3.0f, lean = 0.15f;

    void prepare (double rate)
    {
        amount.prepare (rate, 0.030);
        follow = (float) (1 - std::exp (-2 * shared::pi / (rate * shared::factor))); // la composante continue suit à 1 Hz
        reset();
    }
    void reset() { for (auto& c : up) c.reset(); for (auto& c : down) c.reset(); offset = {}; }
    void set (float drive, bool snap) { amount.target = drive; if (snap) amount.snap(); }

    void process (float* frame, int numChannels)
    {
        const auto d = fullDrive * amount.next();
        const auto bias = lean * std::min (1.0f, d), rest = std::tanh (bias), scale = d > 1.0e-3f ? 1 / (d * (1 - rest * rest)) : 1.0f;
        for (int c = 0; c < numChannels; ++c)
        {
            auto fine = up[(size_t) c].process (frame[c]);
            if (d > 1.0e-3f)
                for (auto& x : fine)
                {
                    const auto coloured = scale * (std::tanh (d * x + bias) - rest);
                    auto& o = offset[(size_t) c];
                    o += follow * (coloured - x - o);
                    x = coloured - o;
                }
            frame[c] = down[(size_t) c].process (fine);
        }
    }

private:
    std::array<shared::Upsampler, 2> up;
    std::array<shared::Downsampler, 2> down;
    shared::Glide amount;
    std::array<float, 2> offset {};
    float follow = 0;
};
}
