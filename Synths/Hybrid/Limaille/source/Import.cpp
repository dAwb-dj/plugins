#include "Import.h"

namespace limaille
{
using juce::File; using juce::String;
static constexpr double longest = 300;             // secondes gardées d'un fichier
static constexpr juce::int64 heaviest = 20000000;  // échantillons gardés d'un instrument, environ 320 Mo

/** Réserve commune aux exemplaires du synthé : un même fichier n'est en mémoire qu'une fois. */
class Shelf
{
public:
    static Shelf& get() { static Shelf s; return s; }
    std::shared_ptr<const Material> factory (int i)
    { const std::lock_guard<std::mutex> l (lock); auto& f = made[(size_t) i]; if (f == nullptr) f = buildSound (i); return f; }
    std::shared_ptr<const Material> find (const String& key) { const std::lock_guard<std::mutex> l (lock); const auto it = files.find (key); return it == files.end() ? nullptr : it->second.lock(); }
    void keep (const String& key, const std::shared_ptr<const Material>& m) { const std::lock_guard<std::mutex> l (lock); for (auto it = files.begin(); it != files.end();) it = it->second.expired() ? files.erase (it) : std::next (it); files[key] = m; }
private:
    std::mutex lock; std::array<std::shared_ptr<const Material>, std::size (factorySounds)> made; std::map<String, std::weak_ptr<const Material>> files;
};

namespace import
{
bool isSound (const File& f) { return f.hasFileExtension ("wav;aif;aiff;flac"); }
bool isInstrument (const File& f) { return f.hasFileExtension ("sfz"); }

String refer (const File& f)
{ const auto home = File::getSpecialLocation (File::userHomeDirectory); return f.isAChildOf (home) ? "~/" + f.getRelativePathFrom (home) : f.getFullPathName(); }

File resolve (const String& reference, const juce::Array<File>& also)
{
    if (reference.isEmpty()) return {};
    const auto home = File::getSpecialLocation (File::userHomeDirectory);
    const auto first = reference.startsWith ("~/") ? home.getChildFile (reference.substring (2)) : File::isAbsolutePath (reference) ? File (reference) : File();
    if (first.existsAsFile()) return first;
    const auto name = reference.fromLastOccurrenceOf ("/", false, false);
    for (const auto& folder : also) if (const auto f = folder.getChildFile (name); folder != File() && f.existsAsFile()) return f;
    return {};
}

struct Raw { std::shared_ptr<const Clip> clip; juce::StringPairArray facts; bool cut = false; String problem; };
static Raw read (const File& file, int versions = Clip::most)
{
    Raw out; juce::AudioFormatManager formats; formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr) { out.problem = file.existsAsFile() ? "Cannot read " + file.getFileName() : "Missing: " + file.getFileName(); return out; }
    if (reader->lengthInSamples < 2 || reader->sampleRate < 1000 || reader->numChannels == 0) { out.problem = file.getFileName() + " is empty"; return out; }
    const auto n = (int) juce::jmin (reader->lengthInSamples, (juce::int64) (longest * reader->sampleRate)); out.cut = n < reader->lengthInSamples; out.facts = reader->metadataValues;
    const auto channels = (int) juce::jmin (2u, reader->numChannels); juce::AudioBuffer<float> b (channels, n);
    if (! reader->read (&b, 0, n, 0, true, channels > 1)) { out.problem = "Cannot read " + file.getFileName(); return out; }
    std::vector<f2> v ((size_t) n); const auto* l = b.getReadPointer (0); const auto* r = b.getReadPointer (channels - 1); const auto clean = [] (float x) { return std::isfinite (x) ? juce::jlimit (-8.0f, 8.0f, x) : 0.0f; };
    for (int i = 0; i < n; ++i) v[(size_t) i] = f2 { clean (l[i]), clean (r[i]) };
    out.clip = Clip::make (v, reader->sampleRate, versions); return out;
}

/** Longueur du cycle vers « at », en échantillons, 0 si le son n'a pas de hauteur nette (différence moyenne normalisée). */
static double cycleAt (const Clip& c, int at, double& sure)
{
    const auto* d = c.data (0); const auto longestLag = (int) (c.rate / 30), shortest = juce::jmax (8, (int) (c.rate / 2500)), n = juce::jmax (longestLag, 1024); sure = 0;
    if (at < 0 || at + n + longestLag + 2 >= c.length) return 0;
    std::vector<double> gap ((size_t) longestLag + 2, 1.0); auto total = 0.0; const auto m = [d] (int i) { return (double) d[i].x + d[i].y; };
    for (int lag = 1; lag <= longestLag; ++lag) { auto sum = 0.0; for (int i = 0; i < n; i += 2) { const auto x = m (at + i) - m (at + i + lag); sum += x * x; } total += sum; gap[(size_t) lag] = total > 1.0e-9 ? sum * lag / total : 1.0; }
    for (int lag = shortest; lag < longestLag; ++lag)
        if (gap[(size_t) lag] < 0.12 && gap[(size_t) lag] <= gap[(size_t) lag + 1])
        { const auto a = gap[(size_t) lag - 1], b = gap[(size_t) lag], e = gap[(size_t) lag + 1], bend = a - 2 * b + e; sure = 1 - b; return lag + (bend > 1.0e-9 ? 0.5 * (a - e) / bend : 0.0); }
    return 0;
}

float pitchOf (const Clip& c)
{
    // Trois endroits doivent tomber d'accord, à un demi-ton près.
    std::vector<double> notes; double sure = 0; for (const auto k : { 0.15, 0.3, 0.45 }) if (const auto cycle = cycleAt (c, (int) (k * c.length), sure); cycle > 0) notes.push_back (69 + 12 * std::log2 (c.rate / cycle / 440));
    if (notes.size() < 2) return 0; std::sort (notes.begin(), notes.end()); const auto middle = notes[notes.size() / 2]; auto close = 0; for (const auto x : notes) close += std::abs (x - middle) < 0.6;
    return close >= 2 ? (float) juce::jlimit (0.0, 127.0, middle) : 0.0f;
}

static float rootFrom (const juce::StringPairArray& facts) // 0 si le fichier n'en dit rien
{ if (facts["acid root set"].getIntValue() != 0) return (float) facts["acid root note"].getIntValue(); return (float) juce::jlimit (0, 127, facts["MidiUnityNote"].getIntValue()); }
static bool loopFrom (const Raw& r, int& a, int& b)
{ if (r.facts["NumSampleLoops"].getIntValue() < 1) return false; a = r.facts["Loop0Start"].getIntValue(); b = r.facts["Loop0End"].getIntValue() + 1; return a >= 0 && b > a + 8 && b <= r.clip->length; }

Loaded sound (const File& file)
{
    const auto key = file.getFullPathName() + "|" + String (file.getLastModificationTime().toMilliseconds()) + "|" + String (file.getSize());
    if (auto known = Shelf::get().find (key)) return { known, nullptr, {} };
    auto raw = read (file); if (raw.clip == nullptr) return { nullptr, nullptr, raw.problem };
    auto m = std::make_shared<Material>(); m->name = file.getFileNameWithoutExtension().toStdString(); Zone z; z.clip = raw.clip;
    if (int a = 0, b = 0; loopFrom (raw, a, b)) { m->hasLoop = true; m->loopStart = (float) a / (float) raw.clip->length; m->loopEnd = (float) b / (float) raw.clip->length; }
    m->root = rootFrom (raw.facts); if (m->root < 1) m->root = std::round (pitchOf (*raw.clip)); if (m->root < 1) m->root = 60;
    if (raw.cut) m->note = "Only the first 5 minutes were loaded";
    m->zones.push_back (std::move (z)); m->finish(); Shelf::get().keep (key, m); return { m, nullptr, {} };
}

//==============================================================================
using Words = std::map<String, String>;
static int keyFrom (const String& t, int otherwise)
{
    const auto s = t.trim().toLowerCase(); if (s.isEmpty()) return otherwise; if (juce::CharacterFunctions::isDigit (s[0]) || s[0] == '-') return s.getIntValue();
    const auto at = String ("c d ef g a b").indexOfChar (s[0]); if (at < 0) return otherwise; const auto sharp = s[1] == '#' ? 1 : s[1] == 'b' ? -1 : 0; return at + sharp + 12 * (s.substring (sharp != 0 ? 2 : 1).getIntValue() + 1);
}
/** Texte du fichier, inclusions et définitions remplacées, commentaires retirés. */
static String textOf (const File& file, juce::StringPairArray& defines, int depth)
{
    String out; auto all = file.loadFileAsString(); for (auto a = all.indexOf ("/*"); a >= 0; a = all.indexOf ("/*")) { const auto b = all.indexOf (a, "*/"); all = all.substring (0, a) + (b < 0 ? String() : all.substring (b + 2)); }
    for (auto line : juce::StringArray::fromLines (all))
    {
        line = line.upToFirstOccurrenceOf ("//", false, false).trim();
        if (line.startsWith ("#define")) { const auto parts = juce::StringArray::fromTokens (line, " \t", ""); if (parts.size() >= 3) defines.set (parts[1], parts[2]); continue; }
        if (line.startsWith ("#include")) { if (depth < 8) out << textOf (file.getParentDirectory().getChildFile (line.fromFirstOccurrenceOf ("\"", false, false).upToLastOccurrenceOf ("\"", false, false).replaceCharacter ('\\', '/')), defines, depth + 1); continue; }
        if (line.containsChar ('$')) for (const auto& k : defines.getAllKeys()) line = line.replace (k, defines[k]);
        out << line << "\n";
    }
    return out;
}

/** Le piano livré avec le plugin : à côté du programme une fois installé, dans les sources pour les outils de test. */
File grandPianoFile()
{
   #ifdef LIMAILLE_PIANO
    return File (LIMAILLE_PIANO).getChildFile ("Grand Piano.sfz");
   #else
    return File::getSpecialLocation (File::currentExecutableFile).getParentDirectory().getSiblingFile ("Resources/Piano/Grand Piano.sfz");
   #endif
}

// « versions » : octaves préparées. Un piano, enregistré toutes les trois notes, ne se lit jamais beaucoup plus vite : deux suffisent, et la mémoire y gagne.
Loaded instrument (const File& file, int versions)
{
    if (! file.existsAsFile()) return { nullptr, nullptr, "Missing: " + file.getFileName() };
    if (file.getSize() > 16 * 1024 * 1024) return { nullptr, nullptr, file.getFileName() + " is not an SFZ instrument" };
    const auto key = file.getFullPathName() + "|" + String (file.getLastModificationTime().toMilliseconds()); if (auto known = Shelf::get().find (key)) return { known, nullptr, {} };
    juce::StringPairArray defines; const auto text = textOf (file, defines, 0);

    // Chaque niveau hérite du précédent : global, master, group, region.
    Words control, levels[4]; std::vector<Words> regions; Words* now = nullptr; auto in = -1;
    const auto close = [&] { if (in == 3) { auto w = levels[0]; for (int k = 1; k < 4; ++k) for (const auto& [a, b] : levels[k]) w[a] = b; regions.push_back (w); } };
    const auto isName = [] (juce::juce_wchar c) { return juce::CharacterFunctions::isLetterOrDigit (c) || c == '_'; };
    for (const auto& line : juce::StringArray::fromLines (text))
        for (int i = 0; i < line.length();)
        {
            if (line[i] == '<')
            {
                const auto end = line.indexOfChar (i, '>'); if (end < 0) break; const auto name = line.substring (i + 1, end); i = end + 1; close();
                static const juce::StringArray order { "global", "master", "group", "region" }; in = order.indexOf (name); if (in >= 0) { for (int k = in; k < 4; ++k) levels[k].clear(); now = &levels[in]; } else now = name == "control" ? &control : nullptr;
                continue;
            }
            auto e = i; while (e < line.length() && isName (line[e])) ++e;
            if (e == i || line[e] != '=') { i = juce::jmax (e, i + 1); continue; }
            // Une valeur peut contenir des espaces : elle va jusqu'au prochain « nom= » ou au prochain en-tête.
            auto stop = line.length(); for (int k = e + 1; k < line.length(); ++k) { if (line[k] == '<') { stop = k; break; } if (line[k] == ' ' || line[k] == '\t') { auto q = k + 1; while (q < line.length() && isName (line[q])) ++q; if (q > k + 1 && line[q] == '=') { stop = k; break; } } }
            if (now != nullptr) (*now)[line.substring (i, e).toLowerCase()] = line.substring (e + 1, stop).trim(); i = stop;
        }
    close();

    auto m = std::make_shared<Material>(); m->name = file.getFileNameWithoutExtension().toStdString(); m->instrument = true; std::map<String, Raw> clips; juce::StringArray missing; juce::int64 weight = 0; auto full = false;
    for (const auto& w : regions)
    {
        const auto has = [&] (const char* k) { return w.find (k) != w.end(); }; const auto get = [&] (const char* k, const String& otherwise = {}) { const auto it = w.find (k); return it == w.end() ? otherwise : it->second; };
        const auto trigger = get ("trigger", "attack"); if (! has ("sample") || get ("sample").startsWithChar ('*') || (trigger != "attack" && trigger != "first")) continue;
        const auto path = (control["default_path"] + get ("sample")).replaceCharacter ('\\', '/'); const auto where = File::isAbsolutePath (path) ? File (path) : file.getParentDirectory().getChildFile (path);
        if (clips.find (path) == clips.end()) { if (full) continue; auto r = read (where, versions); if (r.clip == nullptr) missing.add (where.getFileName()); else { weight += r.clip->length; full = weight > heaviest * (versions < Clip::most ? 2 : 1); } clips[path] = std::move (r); }
        const auto& raw = clips[path]; if (raw.clip == nullptr) continue;
        Zone z; z.clip = raw.clip; const auto single = keyFrom (get ("key"), -1); z.lowKey = keyFrom (get ("lokey"), single >= 0 ? single : 0); z.highKey = keyFrom (get ("hikey"), single >= 0 ? single : 127); if (z.highKey < 0) continue;
        z.lowVelocity = get ("lovel", "0").getIntValue(); z.highVelocity = get ("hivel", "127").getIntValue(); const auto marked = rootFrom (raw.facts);
        z.root = (float) keyFrom (get ("pitch_keycenter"), single >= 0 ? single : marked >= 1 ? (int) marked : 60) - get ("transpose").getFloatValue() - get ("tune", get ("pitch")).getFloatValue() / 100; z.track = get ("pitch_keytrack", "100").getFloatValue() / 100;
        z.gain = juce::Decibels::decibelsToGain (juce::jlimit (-100.0f, 24.0f, get ("volume").getFloatValue())); z.pan = juce::jlimit (-1.0f, 1.0f, get ("pan").getFloatValue() / 100);
        z.lowChance = get ("lorand", "0").getFloatValue(); z.highChance = has ("hirand") ? get ("hirand").getFloatValue() : 1.0f; if (z.highChance >= 1) z.highChance = 1.01f;
        z.turns = juce::jmax (1, get ("seq_length", "1").getIntValue()); z.turn = juce::jlimit (1, z.turns, get ("seq_position", "1").getIntValue());
        z.start = juce::jmax (0, get ("offset").getIntValue()); z.end = has ("end") ? get ("end").getIntValue() + 1 : raw.clip->length;
        int a = 0, b = 0; const auto own = loopFrom (raw, a, b); a = has ("loop_start") ? get ("loop_start").getIntValue() : has ("loopstart") ? get ("loopstart").getIntValue() : own ? a : 0; b = has ("loop_end") ? get ("loop_end").getIntValue() + 1 : has ("loopend") ? get ("loopend").getIntValue() + 1 : own ? b : raw.clip->length;
        const auto mode = get ("loop_mode", get ("loopmode", own ? "loop_continuous" : "no_loop")); z.loop = mode == "loop_continuous" || mode == "loop_sustain"; z.loopStart = juce::jmax (0, a); z.loopEnd = b; if (z.loop) z.end = juce::jmax (z.end, b);
        m->zones.push_back (std::move (z));
    }
    if (m->zones.empty()) return { nullptr, nullptr, missing.isEmpty() ? file.getFileName() + " has no playable zone" : "Missing samples: " + missing[0] + (missing.size() > 1 ? " and " + String (missing.size() - 1) + " more" : String()) };
    if (! missing.isEmpty()) m->note = (String (missing.size()) + (missing.size() == 1 ? " sample is missing" : " samples are missing")).toStdString(); else if (full) m->note = "Too large: only part of it was loaded";
    m->finish(); Shelf::get().keep (key, m); return { m, nullptr, {} };
}

bool writeTable (const File& file, const Wavetable& t)
{
    juce::AudioBuffer<float> b (1, t.frameCount() * Wavetable::size); for (int f = 0; f < t.frameCount(); ++f) b.copyFrom (0, f * Wavetable::size, t.frame (0, f), Wavetable::size);
    juce::TemporaryFile safe (file); // l'ancien fichier n'est remplacé qu'une fois le nouveau écrit en entier
    { auto out = std::make_unique<juce::FileOutputStream> (safe.getFile()); if (! out->openedOk()) return false; std::unique_ptr<juce::OutputStream> stream = std::move (out); const auto w = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (48000).withNumChannels (1).withBitsPerSample (24)); if (w == nullptr || ! w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples())) return false; }
    return safe.overwriteTargetFileWithTemporary();
}

bool isMidi (const File& f) { return f.hasFileExtension ("mid;midi"); }
String midi (const File& file, Phrase& into)
{
    juce::FileInputStream in (file); juce::MidiFile m; if (! in.openedOk()) return "Missing: " + file.getFileName(); if (file.getSize() > 8 * 1024 * 1024 || ! m.readFrom (in)) return "Cannot read " + file.getFileName();
    const auto ticks = (double) m.getTimeFormat(); if (ticks <= 0) return file.getFileName() + " counts in seconds, not beats";
    std::vector<ClipNote> notes; auto end = 0.0;
    for (int t = 0; t < m.getNumTracks(); ++t)
    {
        auto track = *m.getTrack (t); track.updateMatchedPairs();
        for (const auto* e : track) if (e->message.isNoteOn()) { const auto from = e->message.getTimeStamp() / ticks, to = e->noteOffObject != nullptr ? e->noteOffObject->message.getTimeStamp() / ticks : from + 0.25; notes.push_back ({ (float) from, (float) juce::jmax (0.02, to - from), e->message.getNoteNumber(), e->message.getFloatVelocity() }); }
    }
    if (notes.empty()) return file.getFileName() + " has no notes";
    std::stable_sort (notes.begin(), notes.end(), [] (const ClipNote& a, const ClipNote& b) { return a.start < b.start; });
    // Un fichier exporté depuis le milieu d'un morceau commence par des mesures vides : on les retire.
    const auto empty = 4 * std::floor (notes.front().start / 4); String note; if (notes.size() > (size_t) clipNotes) { notes.resize ((size_t) clipNotes); note = "Only the first " + String (clipNotes) + " notes were kept"; }
    for (auto& n : notes) { n.start -= empty; end = juce::jmax (end, (double) n.start + n.length); }
    if (end > 256) note = "Only the first 64 bars play"; into.notes = std::move (notes); into.length = (float) juce::jlimit (4.0, 256.0, 4 * std::ceil (end / 4 - 0.02)); into.tidy(); return note;
}

//==============================================================================
Loaded table (const File& file)
{
    const auto raw = read (file); if (raw.clip == nullptr) return { nullptr, nullptr, raw.problem };
    const auto& c = *raw.clip; const auto* d = c.data (0); constexpr auto size = Wavetable::size; const auto at = [&] (double x) { const auto v = readSmooth (d, c.length, x); return 0.5 * ((double) v.x + v.y); };
    if (c.length % size == 0 && c.length / size <= 256 && c.length / size >= 2) return { nullptr, std::make_shared<Wavetable> (c.length / size, [&] (int f, int i) { return at ((double) f * size + i); }), {} };
    if (c.length <= 4096) return { nullptr, std::make_shared<Wavetable> (2, [&] (int, int i) { return at ((double) i * c.length / size); }), {} };
    // Un son quelconque : un cycle à chaque étape, calé pour que la fondamentale parte toujours du même endroit.
    std::vector<double> held; auto shown = -1; auto last = c.rate / 110.0;
    const auto cut = [&] (int f)
    {
        const auto where = (c.length - 2.0 * c.rate / 30 - 1100) * f / (frameCount - 1); double sure = 0; if (const auto cycle = cycleAt (c, (int) where, sure); cycle > 0) last = cycle;
        shared::Spectrum s ((size_t) size); for (int i = 0; i < size; ++i) { const auto x = (double) i / size, tail = x < 0.1 ? 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * x / 0.1) : 1.0; const auto a = where + x * last; s[(size_t) i] = tail * at (a) + (1 - tail) * at (a + last); }
        shared::fft (s, -1); const auto turn = -std::arg (s[1]) - juce::MathConstants<double>::halfPi; for (int h = 1; h < size / 2; ++h) { s[(size_t) h] *= std::polar (1.0, turn * h); s[(size_t) (size - h)] = std::conj (s[(size_t) h]); } s[0] = 0; s[(size_t) size / 2] = 0;
        shared::fft (s, 1); held.resize ((size_t) size); for (int i = 0; i < size; ++i) held[(size_t) i] = s[(size_t) i].real();
    };
    return { nullptr, std::make_shared<Wavetable> (frameCount, [&] (int f, int i) { if (f != shown) { cut (f); shown = f; } return held[(size_t) i]; }), {} };
}
}

//==============================================================================
void Sources::ask (int o, const Wish& wish, const juce::Array<File>& folders, bool now)
{
    auto& p = places[(size_t) o];
    {
        const std::lock_guard<std::mutex> l (lock); const auto time = juce::Time::getMillisecondCounter();
        if (p.any && wish == p.asked && ! (now && p.loading) && ! (p.bad && ! p.loading && time - p.tried > 3000)) return; // un fichier absent est recherché de temps en temps
        p.any = true; p.asked = wish; p.tried = time; p.loading = true;
    }
    if (now) { load (o, wish, folders); return; }
    if (worker == nullptr) worker = std::make_unique<juce::ThreadPool> (juce::ThreadPoolOptions{}.withThreadName ("Limaille loader").withNumberOfThreads (1).withDesiredThreadPriority (juce::Thread::Priority::low));
    worker->addJob ([this, o, wish, folders] { load (o, wish, folders); });
}

void Sources::load (int o, const Wish& wish, const juce::Array<File>& folders)
{
    const std::lock_guard<std::mutex> one (work); auto& p = places[(size_t) o];
    { const std::lock_guard<std::mutex> l (lock); if (! (p.asked == wish) || ! p.loading) return; }
    Loaded got; auto wanted = false;
    if (wish.kind != Kind::wavetable && wish.sound.isNotEmpty())
    {
        wanted = true;
        if (wish.sound.startsWith ("factory:")) { if (const auto i = soundNamed (wish.sound.substring (8).toStdString()); i == grandPiano) { got = import::instrument (import::grandPianoFile(), 2); if (got.sound == nullptr) got.problem = "Grand Piano is missing: reinstall Limaille"; } else if (i >= 0) got.sound = Shelf::get().factory (i); else got.problem = "Unknown sound: " + wish.sound.substring (8); }
        else if (const auto f = import::resolve (wish.sound, folders); f == File()) got.problem = "Missing: " + wish.sound.fromLastOccurrenceOf ("/", false, false);
        else got = import::isInstrument (f) ? import::instrument (f) : import::sound (f);
        if (got.sound != nullptr && wish.kind == Kind::spectral) got.sound->analyse();
    }
    if (wish.kind == Kind::wavetable && wish.table.startsWith ("drawn:")) { wanted = true; Sketch s; if (wish.drawn != nullptr && Sketch::parse (wish.drawn->toStdString(), s)) got.table = s.build(); else got.problem = "This drawn table is damaged"; }
    else if (wish.kind == Kind::wavetable && wish.table.isNotEmpty()) { wanted = true; if (const auto f = import::resolve (wish.table, folders); f == File()) got.problem = "Missing: " + wish.table.fromLastOccurrenceOf ("/", false, false); else got = import::table (f); }

    const std::lock_guard<std::mutex> l (lock); if (! (p.asked == wish)) return; // on a changé d'avis entre-temps
    if (p.own.sound != nullptr || p.own.table != nullptr) old.emplace_back (blocks.load (std::memory_order_acquire), std::move (p.own));
    p.own = got; p.bad = wanted && got.sound == nullptr && got.table == nullptr; p.sound.store (got.sound.get(), std::memory_order_release); p.table.store (got.table.get(), std::memory_order_release); p.loading = false; ++arrived;
}

void Sources::sweep (bool idle)
{
    std::vector<Loaded> gone; // libéré hors du verrou
    const std::lock_guard<std::mutex> l (lock); const auto now = blocks.load (std::memory_order_acquire);
    for (size_t i = 0; i < old.size();) if (idle || now - old[i].first > 2) { gone.push_back (std::move (old[i].second)); old.erase (old.begin() + (long) i); } else ++i;
}
}
