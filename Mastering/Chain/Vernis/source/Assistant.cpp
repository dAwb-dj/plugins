#include "Assistant.h"
#include "Parameters.h"

namespace vernis
{
static juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }

float Assistant::get (const char* name) const { return state.getRawParameterValue (name)->load(); }
void Assistant::set (const char* name, float value)
{
    auto* p = state.getParameter (name);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (value));
    p->endChangeGesture();
}

void Assistant::listen()
{
    in.requestReset(); out.requestReset();
    settle = 5; waited = 0;
}

void Assistant::start()
{
    pass = 0;
    text = fr ("Listening… play the loudest section.");
    listen();
    active = true;
    startTimerHz (10);
}

void Assistant::cancel() { if (running()) finish (fr ("Loudness setup stopped.")); }

void Assistant::finish (const juce::String& t) { stopTimer(); active = false; text = t; endPush = get (id::push); endTarget = get (id::target); }

float Assistant::progress() const
{
    if (! running()) return 0;
    return juce::jlimit (0.0f, 1.0f, ((float) juce::jmin (pass, 2) + (settle > 0 ? 0 : juce::jmin (1.0f, out.seconds() / listenSeconds))) / 3.0f);
}

void Assistant::tick()
{
    if (settle > 0) { if (--settle == 0) { in.requestReset(); out.requestReset(); } return; }
    if (out.seconds() < listenSeconds || in.seconds() < listenSeconds)
    {
        if (++waited > 250) finish (fr ("I can't hear anything: press play in your DAW and try again."));
        return;
    }
    if (waited < 50) { ++waited; return; } // mesure d'avant la remise à zéro

    const auto goal = loudPassageGoal (get (id::target), in.integrated()), error = goal - out.integrated();
    const auto push = get (id::push);
    const auto& range = state.getParameter (id::push)->getNormalisableRange();

    if (pass > 0 && (std::abs (error) < 0.3f || pass >= maxPasses || (error > 0 && push >= range.end - 0.05f)))
    {
        auto result = fr ("Loud section set to ") + juce::String (out.integrated(), 1) + " LUFS.";
        if (error > 0.5f) result = fr ("Target out of reach: stopped at ") + juce::String (out.integrated(), 1) + " LUFS.";
        if (limiterDb.load() > 4.0f) result += fr (" The limiter is straining: aim lower or raise the clipper.");
        return finish (result);
    }

    auto change = error;
    if (pass == 0)
    {
        const auto before = get (id::input);
        set (id::input, juce::jlimit (-24.0f, 24.0f, referenceInput - in.integrated()));
        change -= get (id::input) - before; // la chaîne reçoit déjà cette différence
    }
    else change *= 1.3f; // plus le limiteur travaille, moins la poussée s'entend
    set (id::push, juce::jlimit (range.start, range.end, push + change));
    ++pass;
    listen();
}
}
