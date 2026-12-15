#include "Assistant.h"
#include "Parameters.h"

namespace luette
{
static juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }

void Assistant::prepare (double newRate)
{
    active = false;
    rate = newRate;
    take.assign ((size_t) (rate * longestSeconds), 0.0f);
    coef = coefficient (0.05, rate);
    length = 0;
}

void Assistant::process (float x)
{
    if (! active.load (std::memory_order_acquire)) return;
    const auto n = length.load (std::memory_order_relaxed);
    if (n >= take.size()) return;
    take[n] = x;
    if (n == 0) { power = loudest = 0; }
    power = x * x + coef * (power - x * x);
    loudest = juce::jmax (loudest, power);
    // Compte le temps de voix : plus fort que -60 dB et à moins de 25 dB du passage le plus fort.
    if (power > 1.0e-6f && power > 0.003f * loudest) voicedSeconds.store (voicedSeconds.load (std::memory_order_relaxed) + (float) (1.0 / rate), std::memory_order_relaxed);
    length.store (n + 1, std::memory_order_release);
}

void Assistant::start (Goal g)
{
    if (running()) return;
    wanted = g;
    length = 0; voicedSeconds = 0; waited = 0;
    text = fr ("Press play in your DAW: waiting for your vocal.");
    active = true;
    startTimerHz (10);
}

void Assistant::cancel() { if (running()) finish (fr ("Listening stopped.")); }
void Assistant::finish (const juce::String& t) { active = false; stopTimer(); text = t; found = current(); }

// Tous les réglages que l'écoute peut poser.
static const std::vector<const char*>& tuned()
{
    static const std::vector<const char*> names { id::input, id::cut, id::sibHz, id::gate, id::denoise, id::comp, id::attack, id::sib,
                                                  id::eqHz[0], id::eqHz[1], id::eqHz[2], id::eqHz[3], id::eqDb[0], id::eqDb[1], id::eqDb[2], id::eqDb[3] };
    return names;
}

/** Valeurs entre 0 et 1, donc comparables. Après un calage simple, seuls ses cinq réglages comptent. */
std::vector<float> Assistant::current() const
{
    std::vector<float> v;
    for (auto* name : tuned()) { v.push_back (state.getParameter (name)->getValue()); if (wanted == Goal::fit && v.size() == 5) break; }
    return v;
}

void Assistant::forgetIfChanged()
{
    if (running() || text.isEmpty()) return;
    const auto now = current();
    if (! std::equal (now.begin(), now.end(), found.begin(), found.end(), [] (float a, float b) { return std::abs (a - b) < 2.0e-3f; })) text.clear();
}

void Assistant::set (const char* name, float value)
{
    auto* p = state.getParameter (name);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (value));
    p->endChangeGesture();
}

void Assistant::tick()
{
    if (! running()) { if (isTimerRunning()) finish (fr ("Listening interrupted: start it again.")); return; }
    const auto n = length.load (std::memory_order_acquire);
    const auto voiced = voicedSeconds.load();
    const auto full = n >= take.size();
    if (voiced < wantedSeconds && ! full)
    {
        if (voiced > 0) text = wanted == Goal::mix ? fr ("Listening to your vocal… a verse with a pause works best.") : fr ("Listening… let the vocal track play.");
        if (++waited > (voiced > 0 ? 450 : 1200)) finish (voiced > 0 ? fr ("Not enough vocal heard: play a sung passage and try again.")
                                               : fr ("I can't hear anything: press play in your DAW and try again."));
        return;
    }
    active = false;
    if (voiced < 3) return finish (fr ("Too little vocal in this passage: pick one with more singing."));

    const auto facts = analyseVoice (take, n, rate);
    if (facts.lufs <= silence) return finish (fr ("I can't hear anything: press play in your DAW and try again."));
    const auto get = [this] (const char* name) { return state.getRawParameterValue (name)->load(); };
    const auto fit = fitVoice (facts, { get (id::input), get (id::cut), get (id::sibHz), get (id::gate), get (id::denoise) });
    set (id::input, fit.inputDb); set (id::cut, fit.cutHz); set (id::sibHz, fit.sibHz); set (id::gate, fit.gateDb); set (id::denoise, fit.denoise);
    if (facts.noise.known() && onNoise) onNoise (facts.noise);

    if (wanted == Goal::mix)
    {
        const auto mix = mixVoice (facts);
        for (auto* name : { id::cleanOn, id::compOn, id::toneOn }) set (name, 1);
        for (size_t b = 0; b < 4; ++b) { set (id::eqHz[b], mix.hz[b]); set (id::eqDb[b], mix.db[b]); }
        set (id::comp, mix.comp); set (id::attack, mix.attackMs); set (id::sib, mix.sib);

        // Ce qui a été entendu, en mots : seulement les corrections qui comptent.
        juce::StringArray heard;
        if (mix.db[1] <= -2.5f) heard.add (fr ("a bit muffled")); else if (mix.db[0] >= 2) heard.add ("a bit thin");
        if (mix.db[2] >= 2.5f) heard.add (fr ("too far back")); else if (mix.db[2] <= -1.5f) heard.add ("a bit harsh");
        if (mix.db[3] >= 2) heard.add ("dark");
        if (facts.spreadDb > 10) heard.add (fr ("uneven in level"));
        auto result = heard.isEmpty() ? fr ("Done. Your vocal is already balanced.") : fr ("Done. Vocal was ") + heard.joinIntoString (", ", 0, 2) + fr (": fixed.");
        result += facts.gapDb <= 0 ? fr (" No pause heard: gate not set.") : fr (" Dial in the Color to taste.");
        return finish (result);
    }

    auto result = fr ("Vocal calibrated. ");
    if (facts.gapDb <= 0) result += fr ("No pause heard: try again with a silence between two phrases to set the gate.");
    else if (fit.denoise > 0) result += fr ("Noise ") + juce::String (juce::roundToInt (facts.gapDb)) + fr (" dB below the vocal: gate and denoise set.");
    else result += fr ("Clean take: the gate is enough.");
    finish (result);
}
}
