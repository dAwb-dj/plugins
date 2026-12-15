#include "Autopilot.h"
#include "Parameters.h"

namespace vernis
{
static juce::String fr (const char* s) { return juce::String::fromUTF8 (s); }

//==============================================================================
void Capture::start (double newRate)
{
    const auto length = (size_t) (newRate * chunkSeconds);
    std::array<Chunk, kept + 1> fresh;
    for (auto& c : fresh) { c.left.resize (length); c.right.resize (length); }
    const juce::SpinLock::ScopedLockType l (lock);
    std::swap (chunks, fresh);
    rate = newRate;
    weighting.prepare (rate);
    energy = 0; writing = at = count = 0;
    heardChunks = 0; partial = 0; keptLufs = silence;
    active = true;
}

void Capture::stop()
{
    std::array<Chunk, kept + 1> old;
    const juce::SpinLock::ScopedLockType l (lock);
    active = false;
    std::swap (chunks, old);
}

void Capture::process (const float* left, const float* right, int samples)
{
    const juce::SpinLock::ScopedTryLockType l (lock);
    if (! l.isLocked() || ! active) return;
    for (int i = 0; i < samples; ++i)
    {
        auto& c = chunks[(size_t) writing];
        c.left[(size_t) at] = left[i]; c.right[(size_t) at] = right[i];
        energy += weighting.energy (left[i], right[i]);
        if (++at >= (int) c.left.size()) closeChunk();
    }
    partial.store ((float) at / (float) chunks[0].left.size(), std::memory_order_relaxed);
}

void Capture::closeChunk()
{
    auto& c = chunks[(size_t) writing];
    c.energy = energy / (double) c.left.size();
    energy = 0; at = 0;
    if (LoudnessMeter::toLufs (c.energy) < -55) return; // silence : la tranche est réécrite
    c.order = count++;

    if (count <= kept) writing = count;
    else
    {
        // La moins forte des tranches laisse sa place.
        writing = 0;
        for (int i = 1; i <= kept; ++i) if (chunks[(size_t) i].energy < chunks[(size_t) writing].energy) writing = i;
    }
    double sum = 0; auto n = 0;
    for (int i = 0; i <= kept; ++i) if (i != writing && chunks[(size_t) i].energy > 0) { sum += chunks[(size_t) i].energy; ++n; }
    chunks[(size_t) writing].energy = 0;
    if (n > 0) keptLufs.store (LoudnessMeter::toLufs (sum / n));
    heardChunks.store (juce::jmin (count, kept));
}

Excerpt Capture::excerpt()
{
    Excerpt x;
    const juce::SpinLock::ScopedLockType l (lock); // le thread audio saute l'écriture pendant la copie
    x.rate = rate;
    auto loudest = 0.0;
    for (const auto& c : chunks) loudest = juce::jmax (loudest, c.energy);
    std::vector<const Chunk*> chosen;
    for (int i = 0; i <= kept; ++i)
        if (const auto& c = chunks[(size_t) i]; i != writing && c.energy > 0.4 * loudest && c.energy > 0) chosen.push_back (&c); // à moins de 4 dB du sommet
    std::sort (chosen.begin(), chosen.end(), [] (auto* a, auto* b) { return a->order < b->order; });
    const auto fade = (size_t) (rate * 0.003);
    for (size_t n = 0; n < chosen.size(); ++n)
    {
        const auto& c = *chosen[n];
        const auto length = c.left.size();
        const auto cutBefore = n == 0 || chosen[n - 1]->order != c.order - 1, cutAfter = n + 1 == chosen.size() || chosen[n + 1]->order != c.order + 1;
        for (size_t i = 0; i < length; ++i)
        {
            auto g = 1.0f;
            if (cutBefore && i < fade) g = (float) i / (float) fade;
            if (cutAfter && length - 1 - i < fade) g = (float) (length - 1 - i) / (float) fade;
            x.left.push_back (g * c.left[i]); x.right.push_back (g * c.right[i]);
        }
    }
    return x;
}

//==============================================================================
std::vector<float> Autopilot::values() const
{
    std::vector<float> v;
    for (auto* p : state.processor.getParameters()) v.push_back (p->getValue());
    return v;
}

bool Autopilot::touched() const
{
    const auto now = values();
    for (size_t i = 0; i < applied.size(); ++i) if (std::abs (now[i] - applied[i]) > 0.001f) return true;
    return false;
}

void Autopilot::set (const char* name, float value)
{
    auto* p = state.getParameter (name);
    p->beginChangeGesture();
    p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().getRange().clipValue (value)));
    p->endChangeGesture();
}

void Autopilot::start (double rate, std::function<Settings()> settings, std::function<Portrait()> reference, std::function<void()> whenApplied)
{
    if (running() || rate <= 0) return;
    readSettings = std::move (settings); readReference = std::move (reference); onApply = std::move (whenApplied);
    applied.clear();
    character = readSettings().tube;
    solvedLoudness = silence;
    wasPlaying = ended = solvedOnce = false;
    still = 0;
    capture.start (rate);
    phase = Phase::listening;
    text = fr ("Play your track, ideally from the chorus or the drop.");
    startTimerHz (10);
}

void Autopilot::stop()
{
    if (! running()) return;
    halt = true;
    pool.removeAllJobs (true, 5000);
    halt = false; ready = false;
    finish (following() ? text : fr ("Auto Mode stopped, nothing changed."));
}

void Autopilot::finish (const juce::String& t)
{
    stopTimer();
    phase = Phase::idle;
    capture.stop();
    text = t;
}

void Autopilot::undo()
{
    if (running()) stop();
    const auto old = std::exchange (previous, {});
    const auto& all = state.processor.getParameters();
    for (int i = 0; i < (int) old.size(); ++i)
        if (std::abs (all[i]->getValue() - old[(size_t) i]) > 1.0e-6f)
        {
            all[i]->beginChangeGesture();
            all[i]->setValueNotifyingHost (old[(size_t) i]);
            all[i]->endChangeGesture();
        }
    text = fr ("Your previous settings are back.");
}

void Autopilot::solve()
{
    phase = Phase::solving;
    ready = false;
    solvedLoudness = capture.loudness();
    text = fr ("Working out your settings...");
    applied = values(); // un réglage touché pendant le calcul doit être respecté
    pool.addJob ([this, settings = [this] { auto s = readSettings(); s.tube = character; return s; }(), reference = readReference(), goal = state.getRawParameterValue (id::target)->load(), mode = juce::roundToInt (state.getRawParameterValue (id::mode)->load())]
    {
        const auto x = capture.excerpt();
        verdict = AutoMaster (x, halt).solve (settings, goal, reference.valid ? &reference : nullptr, mode);
        ready = true;
    });
}

void Autopilot::apply (const Verdict& v)
{
    if (! solvedOnce) previous = values();
    solvedOnce = true;
    const auto& s = v.settings;
    for (auto* name : { id::eqOn, id::glueOn, id::imageOn }) set (name, 1);
    set (id::input, s.inputDb);
    set (id::cut, s.cutHz);
    for (size_t b = 0; b < 4; ++b) { set (id::eqHz[b], s.eqHz[b]); set (id::eqDb[b], s.eqDb[b]); }
    set (id::threshold, s.threshold);
    set (id::weight, s.tube.weight); set (id::forward, s.tube.forward); set (id::tubeAir, s.tube.air);
    set (id::mono, s.monoHz); set (id::widthMid, s.widthMid); set (id::widthHigh, s.widthHigh); set (id::open, s.open);
    set (id::clip, s.clip);
    set (id::push, s.pushDb);
    applied = values();
    onApply();

    juce::StringArray done;
    const char* names[] { "low", "mud", "presence", "air" };
    for (size_t b = 0; b < 4; ++b) if (std::abs (s.eqDb[b]) > 0.25f) done.add (fr (names[b]) + (s.eqDb[b] > 0 ? " +" : " ") + juce::String (s.eqDb[b], 1));
    if (const auto& t = s.tube; t.on && (t.weight < character.weight - 0.2f || t.forward < character.forward - 0.2f || t.air < character.air - 0.2f)) done.add (fr ("lighter tube"));
    if (s.open > 0.04f || s.widthMid > 1.04f || s.widthHigh > 1.04f) done.add (fr ("wider stereo"));
    else if (s.widthMid < 0.96f || s.widthHigh < 0.96f) done.add (fr ("narrower stereo"));
    const auto gain = v.lufs - v.portrait.lufs;
    text = (gain > 0.5f ? "Level: +" + juce::String (gain, 1) + " dB" : fr ("Already loud, level kept")) + " (loud section " + juce::String (v.lufs, 1) + " LUFS). "
         + (v.matched ? fr ("Matched to reference. ") : juce::String()) + (done.isEmpty() ? fr ("Tone and stereo already good.") : fr ("Changes: ") + done.joinIntoString (", ") + ".");
    if (v.strained) text += " Stopped " + juce::String (v.wantedLufs - v.lufs, 1) + fr (" dB short of the target: louder would make the limiter pump.");
}

void Autopilot::tick()
{
    if (! running()) return;

    // Logic peut cesser d'appeler le plugin à l'arrêt : sans nouveau bloc, la lecture est finie aussi.
    const auto now = blocks.load();
    still = now == lastBlocks ? still + 1 : 0;
    lastBlocks = now;
    const auto isPlaying = playing.load() && still < 8;
    if (isPlaying) wasPlaying = true;
    else if (wasPlaying) ended = true;

    switch (phase)
    {
        case Phase::idle: break;

        case Phase::listening:
            if (isPlaying) text = fr ("Listening to your track...");
            if (capture.heard() >= Capture::kept || (ended && capture.heard() >= fewestChunks)) solve();
            else if (ended) finish (fr ("Too short: let it play for at least ten seconds."));
            break;

        case Phase::solving:
            if (! ready) break;
            if (! verdict.ok) { finish (fr ("Not enough music heard to set anything.")); break; }
            if (touched()) { finish (fr ("You took over: Auto Mode cancelled.")); break; }
            apply (verdict);
            phase = Phase::following;
            break;

        case Phase::following:
            if (ended || touched()) finish (text);
            else if (capture.loudness() > solvedLoudness + 1.5f) solve();
            break;
    }
}
}
