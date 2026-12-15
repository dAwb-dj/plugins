#include "Reference.h"

namespace vernis
{
void Reference::setRate (double newRate)
{
    juce::File again;
    {
        const juce::ScopedLock l (infoLock);
        if (juce::exactlyEqual (newRate, rate)) return;
        rate = newRate;
        again = source;
    }
    if (again != juce::File()) load (again);
}

void Reference::load (const juce::File& f)
{
    double at;
    const auto ticket = ++latest;
    {
        const juce::ScopedLock l (infoLock);
        source = f;
        details = {};
        details.name = f.getFileNameWithoutExtension();
        details.loading = true;
        at = rate;
    }
    if (at > 0) pool.addJob ([this, f, at, ticket] { loadNow (f, at, ticket); });
}

void Reference::clear()
{
    ++latest;
    { const juce::ScopedLock l (infoLock); source = juce::File(); details = {}; }
    std::unique_ptr<Track> old;
    { const juce::SpinLock::ScopedLockType l (trackLock); std::swap (old, track); }
    currentLufs = silence;
}

Reference::Info Reference::info() const { const juce::ScopedLock l (infoLock); return details; }
juce::File Reference::file() const { const juce::ScopedLock l (infoLock); return source; }

void Reference::loadNow (juce::File f, double targetRate, int ticket)
{
    const auto fail = [&] (const char* why)
    {
        const juce::ScopedLock l (infoLock);
        if (ticket == latest) { details.loading = false; details.problem = juce::String::fromUTF8 (why); }
    };

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
    if (reader == nullptr) return fail (f.existsAsFile() ? "Format illisible ou fichier protégé" : "Fichier introuvable");
    if (reader->lengthInSamples <= 0 || (double) reader->lengthInSamples > reader->sampleRate * 900) return fail ("15 minutes maximum");

    juce::AudioBuffer<float> raw (2, (int) reader->lengthInSamples);
    reader->read (&raw, 0, raw.getNumSamples(), 0, true, true); // un fichier mono est copié sur les deux canaux

    auto fresh = std::make_unique<Track>();
    if (juce::exactlyEqual (reader->sampleRate, targetRate)) fresh->audio = std::move (raw);
    else
    {
        const auto ratio = reader->sampleRate / targetRate;
        fresh->audio.setSize (2, (int) (raw.getNumSamples() / ratio));
        for (int c = 0; c < 2; ++c)
            juce::WindowedSincInterpolator().process (ratio, raw.getReadPointer (c), fresh->audio.getWritePointer (c), fresh->audio.getNumSamples(), raw.getNumSamples(), 0);
        raw.setSize (0, 0);
    }

    auto meter = std::make_unique<LoudnessMeter>();
    meter->prepare (targetRate);
    TruePeak truePeak;
    float peak = 0, best = silence;
    const auto total = fresh->audio.getNumSamples();
    for (int i = 0; i < total; ++i)
    {
        const float v[2] { fresh->audio.getSample (0, i), fresh->audio.getSample (1, i) };
        meter->process (v[0], v[1]);
        peak = std::max (peak, truePeak.process (v));
        if ((i & 4095) == 0)
        {
            if (ticket != latest) return;
            if (meter->shortTerm() > best + 0.3f) { best = meter->shortTerm(); fresh->loudest = std::max (0, i - (int) (3 * targetRate)); }
        }
    }

    const auto lufs = meter->integrated();
    Portrait portrait;
    {
        const auto from = fresh->loudest, to = juce::jmin (total, from + (int) (24 * targetRate));
        Excerpt e { { fresh->audio.getReadPointer (0, from), fresh->audio.getReadPointer (0) + to }, { fresh->audio.getReadPointer (1, from), fresh->audio.getReadPointer (1) + to }, targetRate };
        portrait = paint (e);
    }
    {
        const juce::SpinLock::ScopedLockType l (trackLock);
        if (ticket != latest) return;
        std::swap (track, fresh);
        position = track->loudest;
    }
    currentLufs = lufs;
    const juce::ScopedLock l (infoLock);
    if (ticket == latest) { details.loading = false; details.lufs = lufs; details.peakDb = toDb (peak); details.portrait = portrait; }
}

void Reference::read (float* left, float* right, int samples)
{
    const juce::SpinLock::ScopedTryLockType l (trackLock);
    const auto total = l.isLocked() && track != nullptr ? track->audio.getNumSamples() : 0;
    if (total == 0) { std::fill (left, left + samples, 0.0f); std::fill (right, right + samples, 0.0f); return; }
    if (wantsRestart.exchange (false)) position = track->loudest;
    for (int i = 0; i < samples; ++i)
    {
        if (position >= total) position = 0;
        left[i] = track->audio.getSample (0, position);
        right[i] = track->audio.getSample (1, position++);
    }
}
}
