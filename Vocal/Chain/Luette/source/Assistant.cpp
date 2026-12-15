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
    text = fr ("Lance la lecture dans Logic : j'attends ta voix.");
    active = true;
    startTimerHz (10);
}

void Assistant::cancel() { if (running()) finish (fr ("Écoute arrêtée.")); }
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
    if (! running()) { if (isTimerRunning()) finish (fr ("Écoute interrompue : relance-la.")); return; }
    const auto n = length.load (std::memory_order_acquire);
    const auto voiced = voicedSeconds.load();
    const auto full = n >= take.size();
    if (voiced < wantedSeconds && ! full)
    {
        if (voiced > 0) text = wanted == Goal::mix ? fr ("J'écoute ta voix… un couplet avec une pause, c'est l'idéal.") : fr ("J'écoute… laisse tourner la piste de voix.");
        if (++waited > (voiced > 0 ? 450 : 1200)) finish (voiced > 0 ? fr ("Pas assez de voix entendue : lance un passage chanté et réessaie.")
                                               : fr ("Je n'entends rien : lance la lecture dans Logic puis réessaie."));
        return;
    }
    active = false;
    if (voiced < 3) return finish (fr ("Trop peu de voix dans ce passage : choisis-en un plus chanté."));

    const auto facts = analyseVoice (take, n, rate);
    if (facts.lufs <= silence) return finish (fr ("Je n'entends rien : lance la lecture dans Logic puis réessaie."));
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
        if (mix.db[1] <= -2.5f) heard.add (fr ("un peu étouffée")); else if (mix.db[0] >= 2) heard.add ("un peu maigre");
        if (mix.db[2] >= 2.5f) heard.add (fr ("en retrait")); else if (mix.db[2] <= -1.5f) heard.add ("un peu dure");
        if (mix.db[3] >= 2) heard.add ("sombre");
        if (facts.spreadDb > 10) heard.add (fr ("inégale en volume"));
        auto result = heard.isEmpty() ? fr ("Réglé. Ta voix est déjà équilibrée.") : fr ("Réglé. Voix ") + heard.joinIntoString (", ", 0, 2) + fr (" : c'est corrigé.");
        result += facts.gapDb <= 0 ? fr (" Pas de pause entendue : gate non réglée.") : fr (" Dose la Couleur à ton goût.");
        return finish (result);
    }

    auto result = fr ("Voix calée. ");
    if (facts.gapDb <= 0) result += fr ("Aucune pause entendue : recommence avec un silence entre deux phrases pour régler la gate.");
    else if (fit.denoise > 0) result += fr ("Bruit ") + juce::String (juce::roundToInt (facts.gapDb)) + fr (" dB sous la voix : gate et débruitage réglés.");
    else result += fr ("Prise propre : la gate suffit.");
    finish (result);
}
}
