// Joue chaque preset, vérifie la sauvegarde et les liaisons, puis enregistre une image de chaque page.
// Argument : préfixe des images à écrire.
#include "../source/Processor.h"
#include "../source/Editor.h"
#include <iostream>

using namespace limaille;
constexpr double sr = 48000; constexpr int block = 512;

/** Sonie la plus forte sur 400 ms (pondération K de la norme BS.1770, coefficients pour 48 kHz) : l'oreille plutôt que la seule énergie, sinon les basses semblent trop fortes. */
static float loudness (const juce::AudioBuffer<float>& in)
{
    const auto n = in.getNumSamples(); std::vector<double> power ((size_t) n, 0.0);
    for (int c = 0; c < 2; ++c)
    {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0, z1 = 0, z2 = 0;
        for (int i = 0; i < n; ++i)
        {
            const double x = in.getSample (c, i), y = 1.53512485958697 * x - 2.69169618940638 * x1 + 1.19839281085285 * x2 + 1.69065929318241 * y1 - 0.73248077421585 * y2;
            const auto z = y - 2 * y1 + y2 + 1.99004745483398 * z1 - 0.99007225036621 * z2; x2 = x1; x1 = x; y2 = y1; y1 = y; z2 = z1; z1 = z; power[(size_t) i] += z * z;
        }
    }
    auto most = 1.0e-9; for (int start = 0; start + 19200 <= n; start += 4800) { auto sum = 0.0; for (int i = 0; i < 19200; ++i) sum += power[(size_t) (start + i)]; most = std::max (most, sum / 19200); }
    return (float) (-0.691 + 10 * std::log10 (most));
}

/** Le portrait d'un son : ce que l'oreille retient d'une note. Sert à comparer les attaques et à trouver les presets trop proches. */
struct Portrait
{
    float attack = 0, fall = 0, bright = 0, later = 0, side = 0; std::vector<float> map; // map : 12 moments x 20 bandes, en dB
    Portrait (const juce::AudioBuffer<float>& in)
    {
        constexpr int size = 2048; static const Fft fft (size); const auto n = in.getNumSamples(); std::vector<float> loud; auto top = 1.0e-9f; auto best = 0;
        for (int at = 0; at + 96 <= n; at += 96) { auto e = 0.0f; for (int i = 0; i < 96; ++i) { const auto l = in.getSample (0, at + i), r = in.getSample (1, at + i); e += l * l + r * r; } loud.push_back (std::sqrt (e / 192)); }
        std::vector<float> even (loud.size()); for (size_t i = 0; i < loud.size(); ++i) { auto e = 0.0f; auto k = 0; for (auto j = i; j < juce::jmin (loud.size(), i + 5); ++j, ++k) e += loud[j]; even[i] = e / (float) k; if (even[i] > top) { top = even[i]; best = (int) i; } }
        for (int i = 0; i <= best; ++i) if (even[(size_t) i] > 0.7f * top) { attack = (float) i * 0.002f; break; }
        fall = (float) even.size() * 0.002f; for (auto i = (size_t) best; i < even.size(); ++i) if (even[i] < 0.1f * top) { fall = (float) i * 0.002f; break; }
        const auto look = [&] (int from, std::vector<float>* bands)
        {
            std::vector<float> re (size), im (size); for (int i = 0; i < size; ++i) { const auto w = 0.5f - 0.5f * std::cos (6.2831853f * (float) i / size); const auto k = from + i; re[(size_t) i] = k < n ? w * in.getSample (0, k) : 0; im[(size_t) i] = k < n ? w * in.getSample (1, k) : 0; }
            fft.run (re.data(), im.data(), -1); auto sum = 1.0e-12, weighed = 0.0; std::vector<double> e (20, 1.0e-10);
            for (int k = 2; k < size / 2; ++k) { const double p = re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k] + re[(size_t) (size - k)] * re[(size_t) (size - k)] + im[(size_t) (size - k)] * im[(size_t) (size - k)], hz = k * sr / size; sum += p; weighed += p * hz; e[(size_t) juce::jlimit (0, 19, (int) (2.2 * std::log2 (hz / 40)))] += p; }
            if (bands != nullptr) for (auto x : e) bands->push_back ((float) (10 * std::log10 (x))); return (float) (weighed / sum);
        };
        bright = look (best * 96, nullptr); later = look (best * 96 + 9600, nullptr); for (int m = 0; m < 12; ++m) look ((int) (std::pow (m / 11.0, 1.7) * juce::jmin (n - size, 81600)), &map);
        auto a = 1.0e-9f, b = 1.0e-9f; for (int i = 0; i < n; ++i) { const auto l = in.getSample (0, i), r = in.getSample (1, i); a += (l + r) * (l + r); b += (l - r) * (l - r); } side = b / (a + b);
        const auto high = *std::max_element (map.begin(), map.end()); for (auto& x : map) x = juce::jmax (-48.0f, x - high);
    }
    float distance (const Portrait& o) const { auto d = 0.0f; for (size_t i = 0; i < map.size(); ++i) d += (map[i] - o.map[i]) * (map[i] - o.map[i]); return std::sqrt (d / (float) map.size()); }
};

/** Une note tenue est-elle une seule note ? Part d'énergie hors des harmoniques de la note, en dB, et écart de hauteur en cents, entre deux instants. */
struct Held
{
    float off = -99, cents = 0; std::vector<std::pair<float, float>> strangers; // fréquence, dB
    Held (const juce::AudioBuffer<float>& in, double rate, double hz, double from, int lowest = 0) // « lowest » : octave de l'oscillateur le plus grave, qui donne la vraie fondamentale
    {
        constexpr int size = 32768; static const Fft fft (size); std::vector<float> re (size), im (size); const auto at = (int) (from * rate);
        for (int i = 0; i < size; ++i) { const auto t = 6.283185307 * i / size; const auto w = (float) (0.35875 - 0.48829 * std::cos (t) + 0.14128 * std::cos (2 * t) - 0.01168 * std::cos (3 * t)); const auto k = at + i; if (k < in.getNumSamples()) { re[(size_t) i] = w * in.getSample (0, k); im[(size_t) i] = w * in.getSample (1, k); } }
        fft.run (re.data(), im.data(), -1); const auto bin = rate / size; std::vector<double> p (size / 2);
        for (int k = 1; k < size / 2; ++k) p[(size_t) k] = (double) re[(size_t) k] * re[(size_t) k] + (double) im[(size_t) k] * im[(size_t) k] + (double) re[(size_t) (size - k)] * re[(size_t) (size - k)] + (double) im[(size_t) (size - k)] * im[(size_t) (size - k)];
        // La hauteur réelle : celle dont les harmoniques recueillent le plus d'énergie, à un demi-ton près.
        const auto comb = [&] (double f) { auto s = 0.0; for (int h = 1; h <= 12 && h * f < 0.45 * rate; ++h) s += std::sqrt (p[(size_t) std::lround (h * f / bin)]); return s; };
        auto best = -1.0; for (auto c = -100; c <= 100; c += 2) if (const auto s = comb (hz * std::exp2 (c / 1200.0 + lowest)); s > best) { best = s; cents = (float) c; }
        const auto f0 = hz * std::exp2 (cents / 1200.0 + lowest); auto good = 1.0e-15, bad = 1.0e-15; std::vector<double> alien (p.size(), 0.0);
        for (int k = 3; k < size / 2; ++k)
        {
            const auto f = k * bin; const auto r = f / f0; if (f < 25) continue; const auto h = r < 0.75 ? std::exp2 (std::round (std::log2 (r))) : std::round (r); const auto apart = std::abs (f - h * f0);
            if (r > 12) continue; const auto near = apart < 20 || std::abs (1200 * std::log2 (r / h)) < 60; (near ? good : bad) += p[(size_t) k]; if (! near) alien[(size_t) k] = p[(size_t) k];
        }
        off = (float) (10 * std::log10 (bad / (good + bad)));
        for (int n = 0; n < 4; ++n) { const auto k = (int) (std::max_element (alien.begin(), alien.end()) - alien.begin()); if (alien[(size_t) k] <= 0) break; strangers.emplace_back ((float) (k * bin), (float) (10 * std::log10 (alien[(size_t) k] / (good + bad)))); for (int j = std::max (0, k - 6); j < std::min ((int) alien.size(), k + 7); ++j) alien[(size_t) j] = 0; }
    }
};

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; auto failures = 0;
    const auto check = [&] (bool ok, const juce::String& what) { std::cout << (ok ? "OK     " : "ECHEC  ") << what << std::endl; failures += ! ok; };
    Processor p; shared::PresetBank bank (p.state, factoryPresets()); p.setPlayConfigDetails (0, 2, sr, block);
    auto force = 100; const auto play = [&] (std::initializer_list<int> notes, double held, double after, juce::AudioBuffer<float>* keep = nullptr, std::function<void()> each = {})
    {
        juce::AudioBuffer<float> io (2, block); const auto total = (int) ((held + after) * sr / block), up = (int) (held * sr / block); if (keep != nullptr) keep->setSize (2, total * block);
        for (int b = 0; b < total; ++b)
        {
            juce::MidiBuffer midi; if (b == 0) for (const auto n : notes) midi.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) force), 0); if (b == up) for (const auto n : notes) midi.addEvent (juce::MidiMessage::noteOff (1, n), 17);
            p.processBlock (io, midi); if (keep != nullptr) for (int c = 0; c < 2; ++c) keep->copyFrom (c, b * block, io, c, 0, block); if (each) each();
        }
    };
    const auto named = [] (const char* n) { for (size_t i = 0; i < factoryPresets().size(); ++i) if (juce::String (factoryPresets()[i].name) == n) return (int) i; return 0; }; const auto growl = named ("Bass - Growl");
    // Une note tenue, seule, comme un hôte la joue : fréquence et blocs de toute taille.
    const auto lowest = [&] { auto o = 0; for (int k = 0; k < oscCount; ++k) if (p.plain (oscParam (k, osc::on)) > 0.5f) o = juce::jmin (o, (int) p.plain (oscParam (k, osc::oct))); return p.plain (subAt + sub::on) > 0.5f ? juce::jmin (o, (int) p.plain (subAt + sub::oct)) : o; };
    const auto hold = [&] (int key, int velocity, double rate, double seconds, bool uneven)
    {
        juce::AudioBuffer<float> all (2, (int) (seconds * rate)); all.clear(); p.prepareToPlay (rate, 1024); juce::Random dice (7);
        for (int at = 0; at < all.getNumSamples();) { const auto n = juce::jmin (all.getNumSamples() - at, uneven ? 1 + dice.nextInt (1024) : 512); juce::AudioBuffer<float> io (all.getArrayOfWritePointers(), 2, at, n); juce::MidiBuffer m; if (at == 0) m.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) velocity), 0); p.processBlock (io, m); at += n; }
        return all;
    };
    if (const auto* folder = std::getenv ("SNAP_LISTEN"))
    {
        // Extraits à écouter : « preset|note,début,durée,force;... » par ligne, temps à 126 à la minute.
        for (const auto& line : juce::StringArray::fromLines (juce::File (juce::String (folder) + "/phrases.txt").loadFileAsString()))
        {
            const auto parts = juce::StringArray::fromTokens (line, "|", ""); if (parts.size() < 3) continue; bank.apply (named (parts[1].toRawUTF8())); if (juce::String (bank.list()[(size_t) bank.current()].name) != parts[1]) { std::cout << "ECHEC  inconnu " << parts[1] << std::endl; return 1; }
            struct Event { int at, note, force; }; std::vector<Event> all; auto end = 0; constexpr double rate = 48000; const auto beat = rate * 60 / 126; for (const auto& n : juce::StringArray::fromTokens (parts[2], ";", "")) { const auto v = juce::StringArray::fromTokens (n, ",", ""); if (v.size() < 4) continue; const auto at = (int) (v[1].getDoubleValue() * beat), off = at + (int) (v[2].getDoubleValue() * beat); all.push_back ({ at, v[0].getIntValue(), v[3].getIntValue() }); all.push_back ({ off, v[0].getIntValue(), 0 }); end = juce::jmax (end, off); }
            p.prepareToPlay (rate, 256); for (int wait = 0; wait < 400 && p.sources.arrivals() == 0; ++wait) juce::Thread::sleep (1); juce::AudioBuffer<float> out (2, (end + (int) (2.5 * rate)) / 256 * 256); out.clear();
            for (int at = 0; at < out.getNumSamples(); at += 256) { juce::AudioBuffer<float> io (out.getArrayOfWritePointers(), 2, at, 256); juce::MidiBuffer m; for (const auto pass : { 0, 1 }) for (const auto& e : all) if ((e.force > 0) == (pass == 1) && e.at >= at && e.at < at + 256) m.addEvent (e.force > 0 ? juce::MidiMessage::noteOn (1, e.note, (juce::uint8) e.force) : juce::MidiMessage::noteOff (1, e.note), e.at - at); p.processBlock (io, m); }
            const auto peak = out.getMagnitude (0, out.getNumSamples()); if (peak > 0.89f) out.applyGain (0.89f / peak); juce::File f (juce::String (folder) + "/" + parts[0] + ".wav"); f.deleteFile(); std::unique_ptr<juce::OutputStream> to = f.createOutputStream(); if (auto w = juce::WavAudioFormat().createWriterFor (to, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
            std::cout << "EXTRAIT " << parts[0] << " " << parts[1] << " crete " << juce::Decibels::gainToDecibels (peak) << std::endl;
        }
        return 0;
    }
    if (const auto* only = std::getenv ("SNAP_HOLD"))
    {
        // Diagnostic : une note tenue dix secondes, à trois instants, avec les parties du son coupées une à une.
        const juce::String wanted (only); const auto rate = std::getenv ("SNAP_RATE") != nullptr ? juce::String (std::getenv ("SNAP_RATE")).getDoubleValue() : 44100.0; const auto wordy = wanted != "all";
        for (int i = 0; i < (int) factoryPresets().size(); ++i)
        {
            const juce::String name (factoryPresets()[(size_t) i].name), kind (factoryPresets()[(size_t) i].category); if (wordy && name != wanted) continue;
            const auto listen = [&] (int key, const juce::String& what)
            {
                const auto out = hold (key, 100, rate, 4, false); const auto hz = 440 * std::exp2 ((key - 69) / 12.0); juce::String t;
                for (const auto from : { 0.02, 0.3, 1.0, 3.0 }) { const Held h (out, rate, hz, from, lowest()); t << "  " << juce::String (h.cents, 0).paddedLeft (' ', 4) << " ct " << juce::String (h.off, 1).paddedLeft (' ', 5) << " dB"; if (from > 0.9) for (const auto& [f, d] : h.strangers) t << " [" << juce::String (12 * std::log2 (f / hz), 2) << " st " << juce::String (d, 0) << "]"; }
                std::cout << "TENUE " << kind.paddedRight (' ', 9) << name.paddedRight (' ', 34) << key << " " << what.paddedRight (' ', 10) << t << std::endl;
            };
            const auto key = kind == "Bass" ? 40 : 60; bank.apply (i); listen (key, "tel quel"); if (! wordy) continue;
            for (const auto k : { 48, 57, 72, 84 }) { bank.apply (i); listen (k, "tel quel"); }
            bank.apply (i); for (int u = 0; u < fxCount; ++u) p.setUnit (u, Fx::none); listen (key, "sans effet");
            bank.apply (i); for (int s = 0; s < slotCount; ++s) p.change (slotParam (s, slot::on), 0); listen (key, "sans lien");
            for (int u = 0; u < fxCount; ++u) p.setUnit (u, Fx::none); listen (key, "sans rien");
        }
        return 0;
    }
    {
        // Une note tenue reste une note : à toute hauteur, à toute force, blocs de toute taille, juste après un autre preset encore en train de sonner.
        juce::StringArray doubled; auto tried = 0; const auto brief = [] (int i) { for (const auto& [id, v] : factoryPresets()[(size_t) i].values) if (juce::String (id) == "e1_sustain") return v < 0.05f; return false; }; // un son bref ne se tient pas
        for (int i = 0; i < (int) factoryPresets().size(); ++i)
        {
            const juce::String name (factoryPresets()[(size_t) i].name), kind (factoryPresets()[(size_t) i].category); const auto chip = kind == "8-Bit" || name.endsWith ("- 8-Bit");
            if (name.contains ("FX") || name.contains ("Snare") || name.contains ("Kick") || name.contains ("Arp") || (brief (i) && kind != "Piano") || name.contains ("Stab") || ! (chip || kind == "Lead" || kind == "Chords" || kind == "Bass" || kind == "Pad" || kind == "Keys" || kind == "Piano")) continue;
            const auto listen = [&] (int key, int velocity, double rate, double seconds)
            {
                bank.apply (growl); play ({ 43, 50 }, 0.2, 0); bank.apply (i); const auto out = hold (key, velocity, rate, seconds, true); ++tried;
                for (const auto from : { 0.3, seconds - 0.8 }) if (const Held h (out, rate, 440 * std::exp2 ((key - 69) / 12.0), from, lowest()); h.off > (chip ? -20.0f : -14.0f)) doubled.add (name + " " + juce::String (key) + "/" + juce::String (velocity) + " a " + juce::String (from, 1) + " s " + juce::String (h.off, 1) + " dB");
            };
            const auto low = kind == "Bass" ? -12 : 0; listen (60 + low, 100, 44100, chip ? 10 : 3); if (chip) for (const auto key : { 48, 67, 76, 84 }) { listen (key, 127, 44100, 2); listen (key, 40, 48000, 2); }
        }
        check (tried > 60 && doubled.isEmpty(), juce::String (tried) + " notes tenues : aucune ne se dedouble " + doubled.joinIntoString (", "));
    }
    {
        // Le piano enregistré, sans effet : aucune touche ni aucune force ne saute par rapport à sa voisine, tout est juste et tient en mono.
        Processor q; q.setPlayConfigDetails (0, 2, sr, block);
        const auto strike = [&q] (int key, int force) { juce::AudioBuffer<float> all (2, 112 * 512); all.clear(); q.prepareToPlay (48000, 512); for (int at = 0; at < all.getNumSamples(); at += 512) { juce::AudioBuffer<float> io (all.getArrayOfWritePointers(), 2, at, 512); juce::MidiBuffer m; if (at == 0) m.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) force), 0); q.processBlock (io, m); } return all; };
        q.change (srcParam (0, src::kind), (float) (int) Kind::multisample); q.setSound (0, "factory:Grand Piano"); q.change (indexOf ("velocity"), 0); q.change (indexOf ("a_rand"), 0); q.change (indexOf ("e1_release"), 0.05f);
        const auto began = juce::Time::getMillisecondCounterHiRes(); q.prepareToPlay (sr, block); std::cout << "       Piano lu en " << juce::roundToInt (juce::Time::getMillisecondCounterHiRes() - began) << " ms" << std::endl; q.adopt(); q.prepareToPlay (sr, block); const auto* m = q.sources.material (0); check (m != nullptr && m->zones.size() == 105, "Piano charge : " + juce::String (m == nullptr ? 0 : (int) m->zones.size()) + " zones " + q.sources.problem (0));
        if (m != nullptr)
        {
            auto echoes = 0; auto step = 0.0f, change = 0.0f, side = 0.0f, thin = 0.0f, off = 0.0f, late = 0.0f; juce::String worst; std::map<int, float> levels[4]; const int forces[] { 40, 70, 95, 120 };
            for (int f = 0; f < 4; ++f) for (int key = 21; key <= 108; ++key)
            {
                const auto out = strike (key, forces[f]); const auto n = 24000; const auto *l = out.getReadPointer (0), *r = out.getReadPointer (1); auto ll = 0.0, rr = 0.0, mm = 0.0, top = 0.0; for (int i = 0; i < n; ++i) { ll += l[i] * l[i]; rr += r[i] * r[i]; mm += 0.25 * (l[i] + r[i]) * (l[i] + r[i]); top = juce::jmax (top, (double) std::abs (l[i])); }
                { std::vector<float> e; auto last = 0.0f; for (int at = 0; at + 240 <= out.getNumSamples(); at += 240) { auto sum = 1.0e-9f; for (int k = 0; k < 240; ++k) { const auto x = l[at + k] + r[at + k], d = x - 0.9f * last; last = x; sum += d * d; } e.push_back (10 * std::log10 (sum)); } for (size_t at = 8; at < e.size(); ++at) if (e[at] > *std::max_element (e.begin(), e.end()) - 30 && e[at] > *std::max_element (e.begin() + (long) at - 8, e.begin() + (long) at) + 4) { ++echoes; break; } }
                levels[f][key] = (float) (10 * std::log10 ((ll + rr) / 2 / n)); const auto lean = (float) std::abs (10 * std::log10 (ll / rr)), loss = (float) (10 * std::log10 ((ll + rr) / 2 / mm)); side = juce::jmax (side, lean); thin = juce::jmax (thin, loss);
                auto first = 0; while (first < n && std::abs (l[first]) < 0.1 * top) ++first; late = juce::jmax (late, first / 48.0f);
                if (key > 21) { const auto d = std::abs (levels[f][key] - levels[f][key - 1]); if (d > 3) worst << " " << key << "/" << forces[f] << ":" << juce::String (d, 1); step = juce::jmax (step, d); }
                if (f > 0) change = juce::jmax (change, std::abs (levels[f][key] - levels[f - 1][key]));
                if (key >= 45 && key <= 96) { const Held h (out, 48000, 440 * std::exp2 ((key - 69) / 12.0), 0.1, 0); off = juce::jmax (off, (float) std::abs (h.cents)); }
            }
            check (step < 5 && change < 4 && side < 3.5f && thin < 2.5f && off < 10 && late < 14 && echoes == 0, "Raccords du piano : " + juce::String (echoes) + " touches a double attaque, " + juce::String (step, 1) + " dB entre touches, " + juce::String (change, 1) + " dB entre forces, " + juce::String (side, 1) + " dB entre cotes, " + juce::String (thin, 1) + " dB perdus en mono, " + juce::String (off, 1) + " cents, attaque en " + juce::String (late, 1) + " ms" + worst);
        }
    }
    {
        // Une touche, une note : une seule voix et une seule attaque sur toute la banque, sans effet ni machine à notes (arpège, clip, rythme).
        Processor q; q.setPlayConfigDetails (0, 2, 48000, 240); shared::PresetBank list (q.state, factoryPresets()); juce::StringArray many, twice; auto counted = 0;
        for (int i = 0; i < (int) factoryPresets().size(); ++i)
        {
            const juce::String title (factoryPresets()[(size_t) i].name), kind (factoryPresets()[(size_t) i].category); list.apply (i); if ((int) q.plain (playAt + play::mode) != 0) continue;
            for (int u = 0; u < fxCount; ++u) q.setUnit (u, Fx::none); ++counted;
            const auto run = [&] (int key, int strength, int again) // « again » : un second départ identique, tant de blocs de 5 ms plus tard, comme si la note arrivait par deux chemins
            {
                q.prepareToPlay (48000, 240); juce::AudioBuffer<float> io (2, 240); std::vector<float> e; auto last = 0.0f; auto late = 0;
                for (int b = 0; b < 200; ++b)
                {
                    juce::MidiBuffer m; if (b == 0 || b == again) m.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) strength), 0); if (b == 0 && again == 0) m.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) strength), 0);
                    if (b == 120) m.addEvent (juce::MidiMessage::noteOff (1, key), 0); q.processBlock (io, m); if (b == 60) late = q.display().voices.load();
                    auto sum = 1.0e-9f; for (int k = 0; k < 240; ++k) { const auto x = io.getSample (0, k) + io.getSample (1, k), d = x - 0.9f * last; last = x; sum += d * d; } e.push_back (10 * std::log10 (sum));
                }
                const auto top = *std::max_element (e.begin(), e.end()); auto hits = 0; for (int b = 13; b < 120; ++b) if (e[(size_t) b] > top - 24 && e[(size_t) b] > *std::max_element (e.begin() + b - 12, e.begin() + b) + 6) { ++hits; b += 12; } return std::pair (late, hits);
            };
            const auto moving = kind == "Rhythm" || kind == "Drums" || kind == "FX" || kind == "Texture" || title.contains ("Arp") || title.contains ("Sidechain"); const auto key = kind == "Bass" ? 40 : 60;
            for (const auto strength : { 30, 100, 127 }) { const auto [n, hits] = run (key, strength, -1); if (n > 1) many.addIfNotAlreadyThere (title); if (hits > 0 && ! moving) twice.addIfNotAlreadyThere (title); }
            for (const auto again : { 0, 1, 4 }) if (run (key, 100, again).first > 1) many.addIfNotAlreadyThere (title + " (depart double)");
        }
        check (counted > 130 && many.isEmpty(), juce::String (counted) + " presets : une touche, une seule voix, meme si le depart arrive deux fois " + juce::String (many.size()) + " " + many.joinIntoString (", ").substring (0, 300)); check (twice.isEmpty(), "Une touche, une seule attaque " + twice.joinIntoString (", "));
        std::unique_ptr<juce::AudioProcessorEditor> window (q.createEditor()); juce::String heard; auto focus = false; for (auto* c : dynamic_cast<Editor&> (*window).scene().getChildren()) if (auto* k = dynamic_cast<juce::MidiKeyboardComponent*> (c)) { focus = k->getWantsKeyboardFocus() || k->getMouseClickGrabsKeyboardFocus(); for (const auto letter : juce::String ("azqsedwrftgyhujkolpm;")) if (k->keyPressed (juce::KeyPress (letter, 0, 0))) heard << juce::String::charToString (letter); }
        check (heard.isEmpty() && ! focus, "Le clavier dessine laisse les lettres de l'ordinateur a l'hote " + heard);
    }
    for (const auto& e : bank.errors()) check (false, e);
    { std::map<juce::String, int> n; for (const auto& x : factoryPresets()) ++n[x.category]; juce::String t; for (const auto& [k, v] : n) t << " " << k << " " << v; check (factoryPresets().size() >= 150 && n["Pluck"] >= 24 && n["8-Bit"] >= 14, juce::String ((int) factoryPresets().size()) + " presets :" + t); }
    for (const auto& preset : factoryPresets())
    {
        std::map<juce::String, float> v; for (const auto& [id, x] : preset.values) v[id] = x;
        for (int s = 0; s < slotCount; ++s) if (v[specs()[(size_t) slotParam (s, slot::source)].id] > 0 && paramAt ((int) v[specs()[(size_t) slotParam (s, slot::target)].id]) < 0) check (false, juce::String (preset.name) + " : liaison sans cible");
        for (const auto& [k, t] : preset.texts) if (const juce::String text (t); text.startsWith ("factory:") && soundNamed (text.substring (8).toStdString()) < 0) check (false, juce::String (preset.name) + " : son inconnu");
    }
    for (int i = 0; i < (int) factoryPresets().size(); ++i)
    {
        const auto& preset = factoryPresets()[(size_t) i]; bank.apply (i); p.prepareToPlay (sr, block); // Cinq fois : les phases d'un unisson se tirent au hasard, et une seule note peut tomber deux décibels à côté.
        const juce::String kind (preset.category); auto power = 0.0; std::vector<float> tops; for (int take = 0; take < 5; ++take)
        {
        juce::AudioBuffer<float> out; p.prepareToPlay (sr, block);
        if (kind == "Bass") play ({ 48 }, 1.5, 0.5, &out); else if (kind == "FX") play ({ 60, 64, 67 }, 4, 0.5, &out); else if (kind == "Sequence") play ({ 60 }, 3.8, 0.5, &out); else if (kind == "Arp") play ({ 48, 55, 60, 63 }, 3.5, 0.5, &out); else if (kind == "Drums") play ({ 48, 50 }, 1.5, 0.5, &out); // une montée se juge entière
        else if (kind == "Layers") play ({ 60 }, 1.5, 0.5, &out); else play ({ 60, 64, 67 }, 1.5, 0.5, &out);
        tops.push_back (juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples()))); power += std::pow (10.0, loudness (out) / 10) / 5;
        }
        std::sort (tops.begin(), tops.end()); const auto peak = tops[2]; const auto lufs = (float) (10 * std::log10 (power));
        // Les ensembles se jouent à plusieurs : chaque rôle a son niveau, pour que leur somme retrouve celui d'un preset seul.
        const juce::String title (preset.name); auto goal = -18.0f; if (kind == "Layers") { goal = title.endsWith ("8-Bit") ? -26.0f : title.endsWith ("Attack") ? -25.0f : title.endsWith ("Body") || title.endsWith ("Piano") ? -20.0f : -22.5f; }
        const auto slack = kind == "Drums" || title.endsWith ("Snare") || title.endsWith ("Kick") ? 4.0f : kind == "FX" || kind == "Texture" || kind == "Arp" || kind == "Sequence" || kind == "8-Bit" || kind == "Rhythm" ? 2.2f : 1.6f;
        check (bank.matches (i) && peak < -0.5f && (i == 0 || std::abs (lufs - goal) < slack), title.paddedRight (' ', 34) + " crete " + juce::String (peak, 1) + " dB, sonie " + juce::String (lufs, 1) + " LUFS, visee " + juce::String (goal, 1));
    }
    {
        // Un projet, un preset enregistré et des notes d'avant les nouveaux noms : tout se retrouve, aucun réglage ne bouge.
        juce::StringArray lost; for (const auto& r : renamed) if (juce::String (factoryPresets()[(size_t) named (r.now)].name) != r.now) lost.add (r.now); check (lost.isEmpty(), juce::String ((int) std::size (renamed)) + " anciens noms menent a un preset " + lost.joinIntoString (", "));
        const auto harp = named ("Pluck - Harp"); bank.apply (harp); auto old = p.state.copyState(); old.setProperty ("preset", "Wire Harp", nullptr); old.setProperty ("sample1", "factory:Plucked Wire", nullptr); old.setProperty ("sample2", "factory:Struck Tin", nullptr);
        juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary (*old.createXml(), m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); shared::PresetBank other (q.state, factoryPresets());
        check (other.current() == harp && other.matches (harp) && q.nameOfSound (0) == "Plucked String", "Projet d'avant la 0.7 : preset et sons retrouves sous leur nouveau nom"); auto known = true; for (const auto& f : factorySounds) known = known && soundNamed (f.was) == soundNamed (f.name); check (known, "Anciens noms des sons reconnus");
        check (tableNames.size() == 49 && tableNames[21] == "Square", "Tables ajoutees a la fin"); std::set<int> shown; for (const auto& g : tableGroups) for (const auto t : g.tables) shown.insert (t); check (shown.size() == tableNames.size(), "Chaque table a sa place dans le menu");
        Library::root = juce::File::createTempFile ("marks"); Library::folder().createDirectory(); const auto before = juce::String ("<MARKS><PRESET id=\"factory:Parade Wide\" favorite=\"1\" stars=\"4\" tags=\"Layer,Parade,Wide\" note=\"Bien\"/></MARKS>"); Catalog::marksFile().replaceWithText (before);
        Catalog c; c.scan(); const auto* e = c.find ("factory:House Layer - Wide"); const auto kept = e != nullptr && e->favourite && e->stars == 4 && e->remark == "Bien" && e->tags.contains ("House"); const auto untouched = Catalog::marksFile().loadFileAsString() == before;
        const auto wrote = c.mark ("factory:House Layer - Wide", [] (Catalog::Entry& x) { x.stars = 5; }); Catalog d; d.scan(); const auto* f = d.find ("factory:House Layer - Wide");
        check (kept && untouched && wrote && f != nullptr && f->stars == 5 && f->favourite && Library::folder().getChildFile ("Marks before 0.7.xml").loadFileAsString() == before, "Notes et favoris suivent les nouveaux noms, l'ancien fichier est garde"); Library::root.deleteRecursively(); Library::root = juce::File();
    }
    {
        // Presets trop proches : une même note, un même accent, et des portraits comparés deux à deux dans chaque famille.
        std::vector<Portrait> faces; const auto& list = factoryPresets(); juce::StringArray twins; const auto wordy = std::getenv ("SNAP_PORTRAIT") != nullptr;
        for (int i = 0; i < (int) list.size(); ++i)
        {
            juce::AudioBuffer<float> out, soft; bank.apply (i); p.prepareToPlay (sr, block); const auto key = juce::String (list[(size_t) i].category) == "Bass" ? 36 : 60; play ({ key }, 0.9, 1.1, &out); faces.emplace_back (out); if (! wordy) continue;
            force = 45; p.prepareToPlay (sr, block); play ({ key }, 0.9, 1.1, &soft); force = 100; const Portrait q (soft); const auto& f = faces.back(); const auto db = juce::Decibels::gainToDecibels (soft.getRMSLevel (0, 0, 24000) / juce::jmax (1.0e-9f, out.getRMSLevel (0, 0, 24000)));
            std::cout << "PORTRAIT " << juce::String (list[(size_t) i].category).paddedRight (' ', 9) << juce::String (list[(size_t) i].name).paddedRight (' ', 34) << " attaque " << juce::String (1000 * f.attack, 0).paddedLeft (' ', 4) << " ms, chute 20 dB " << juce::String (f.fall, 2) << " s, eclat " << juce::String (f.bright, 0).paddedLeft (' ', 5) << " puis " << juce::String (f.later, 0).paddedLeft (' ', 5) << " Hz, doux " << juce::String (db, 1) << " dB " << juce::String (q.bright, 0) << " Hz, cotes " << juce::String (100 * f.side, 0) << " %" << std::endl;
        }
        for (size_t i = 0; i < faces.size(); ++i) for (size_t j = i + 1; j < faces.size(); ++j) if (const auto d = faces[i].distance (faces[j]); d < 3.5f && list[i].category == list[j].category && ! juce::String (list[i].name).endsWith (" Sub")) twins.add (juce::String (list[i].name) + " / " + list[j].name + " " + juce::String (d, 1));
        check (twins.isEmpty(), "Aucun preset trop proche d'un autre " + twins.joinIntoString (", "));
    }
    {
        // Les ensembles : joués ensemble, à l'unisson puis la couche 8 bits une octave plus haut. Rien ne sature, le grave ne s'annule pas, le sub reste au centre.
        std::map<juce::String, std::vector<int>> sets; for (int i = 0; i < (int) factoryPresets().size(); ++i) if (juce::String (factoryPresets()[(size_t) i].category) == "Layers") sets[juce::String (factoryPresets()[(size_t) i].name).upToFirstOccurrenceOf (" Layer - ", false, false)].push_back (i);
        auto pixels = 0; const auto deep = [] (const juce::AudioBuffer<float>& b, bool sides) { auto e = 1.0e-12, x = 0.0, y = 0.0; for (int i = 0; i < b.getNumSamples(); ++i) { const double v = sides ? b.getSample (0, i) - b.getSample (1, i) : b.getSample (0, i) + b.getSample (1, i); x += 0.02 * (v - x); y += 0.02 * (x - y); e += y * y; } return e; };
        for (const auto& [word, members] : sets) for (const auto up : { 0, 12 })
        {
            juce::AudioBuffer<float> all; auto apart = 0.0; juce::String roles; auto centred = true;
            for (const auto i : members)
            {
                const juce::String role (juce::String (factoryPresets()[(size_t) i].name).fromFirstOccurrenceOf (" - ", false, false)); juce::AudioBuffer<float> one; bank.apply (i); p.prepareToPlay (sr, block); play ({ (word == "Bass" ? 48 : 60) + (role == "8-Bit" ? up : 0) }, 1.5, 0.5, &one); if (up == 0) { roles << " " << role; pixels += role == "8-Bit"; }
                if (role == "Sub") centred = deep (one, true) < 1.0e-4 * deep (one, false); apart += deep (one, false); if (all.getNumSamples() == 0) all.makeCopyOf (one); else for (int c = 0; c < 2; ++c) all.addFrom (c, 0, one, c, 0, one.getNumSamples());
            }
            const auto peak = juce::Decibels::gainToDecibels (all.getMagnitude (0, all.getNumSamples())), lufs = loudness (all); const auto kept = 10 * std::log10 (deep (all, false) / apart);
            check (members.size() >= 3 && peak < -0.5f && std::abs (lufs + 16.5f) < 2.5f && kept > -1.5 && centred, "Ensemble " + word + (up ? ", couche 8 bits a l'octave" : roles) + " : crete " + juce::String (peak, 1) + " dB, sonie " + juce::String (lufs, 1) + " LUFS, grave garde " + juce::String (kept, 1) + " dB");
        }
        check (sets.size() >= 6 && pixels >= 4, "Six ensembles au moins, dont quatre avec une couche 8 bits");
    }
    {
        // Tous les presets, morceau en route : notes lâchées, puis arrêt. Plus aucune voix ne doit tenir.
        struct Song final : juce::AudioPlayHead { double ppq = 0; bool runs = true; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (runs); i.setBpm (130.0); i.setPpqPosition (ppq); return i; } } song; p.setPlayHead (&song); juce::StringArray hung;
        for (int i = 0; i < (int) factoryPresets().size(); ++i)
        {
            bank.apply (i); p.prepareToPlay (sr, block); juce::AudioBuffer<float> io (2, block); song.runs = true;
            for (int b = 0; b < 200; ++b) { juce::MidiBuffer m; if (b == 0) for (const auto n : { 48, 60, 64 }) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 3); if (b == 150) for (const auto n : { 48, 60, 64 }) m.addEvent (juce::MidiMessage::noteOff (1, n), 40); song.runs = b < 170; song.ppq = std::fmod (b * block / sr * 130 / 60, 2.7); p.processBlock (io, m); }
            juce::MidiBuffer none; for (int b = 0; b < 1200 && p.display().voices.load() > 0; ++b) p.processBlock (io, none); if (p.display().voices.load() > 0) hung.add (factoryPresets()[(size_t) i].name);
        }
        check (hung.isEmpty(), "Aucun preset ne garde de note apres l'arret " + hung.joinIntoString (", ")); p.setPlayHead (nullptr);
    }
    {
        bank.apply (growl); juce::MemoryBlock m; p.getStateInformation (m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); shared::PresetBank other (q.state, factoryPresets());
        check (other.current() == growl && other.matches (growl) && q.shape (0).text() == p.shape (0).text(), "Sauvegarde : reglages, matrice et dessins retrouves");
        bank.apply (0); check (p.shape (0).points.size() == 3 && p.macroName (0) == "Macro 1", "Un preset sans dessin efface celui du precedent");
        const auto target = specs()[(size_t) indexOf ("f1_cut")].target; const auto s = p.connect (source::lfo1, target, 0.3f); check (s == 0 && (int) p.plain (slotParam (0, slot::target)) == target, "Liaison creee"); p.disconnect (s); check (bank.matches (0), "Liaison retiree sans trace");
    }
    {
        // Un pluck retiré de la banque en 0.6 : le projet qui s'en sert garde ses réglages, son nom et son son, à l'échantillon près.
        const shared::PresetList gone { Sound ("Pluck", "Dotted Spark").set ({ { "a_pos", 0.667f }, { "a_uni", 3 }, { "a_detune", 9 }, { "b_on", 1 }, { "b_pos", 1 }, { "b_level", 0.35f }, { "b_oct", 1 }, { "e1_decay", 0.3f }, { "e1_sustain", 0 }, { "e1_release", 0.2f }, { "e2_decay", 0.13f }, { "f1_on", 1 }, { "f1_cut", 420 }, { "volume", 3.5f } }).link (source::env1 + 1, "f1_cut", 0.48f).link (source::macro1, "e2_decay", 0.2f).macro (1, "Longer").fx (Fx::delay, { { "Feedback", 0.45f } }, 0.24f, 1) };
        shared::PresetBank past (p.state, gone); past.apply (0); juce::MemoryBlock m; p.getStateInformation (m); juce::AudioBuffer<float> before (2, 0), after; p.prepareToPlay (sr, block); p.setStateInformation (m.getData(), (int) m.getSize());
        const auto sound = [&] (Processor& x) { x.setPlayConfigDetails (0, 2, sr, block); x.prepareToPlay (sr, block); juce::AudioBuffer<float> all (2, 60 * block), io (2, block); for (int b = 0; b < 60; ++b) { juce::MidiBuffer n; if (b == 0) n.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); x.processBlock (io, n); for (int c = 0; c < 2; ++c) all.copyFrom (c, b * block, io, c, 0, block); } return all; };
        Processor q, r; q.setStateInformation (m.getData(), (int) m.getSize()); shared::PresetBank now (q.state, factoryPresets()); r.setStateInformation (m.getData(), (int) m.getSize()); auto same = true; for (int i = 0; i < (int) specs().size(); ++i) same &= juce::exactlyEqual (p.parameter (i).getValue(), q.parameter (i).getValue());
        before = sound (r); after = sound (q); auto apart = 0.0f; for (int c = 0; c < 2; ++c) for (int i = 0; i < before.getNumSamples(); ++i) apart = juce::jmax (apart, std::abs (before.getSample (c, i) - after.getSample (c, i)));
        check (same && now.current() == -1 && q.state.state.getProperty ("preset").toString() == "Dotted Spark" && q.macroName (0) == "Longer" && juce::exactlyEqual (apart, 0.0f) && before.getMagnitude (0, before.getNumSamples()) > 0.05f, "Un projet garde le son d'un preset retire de la banque"); bank.apply (0);
    }
    {
        // Effets posés, déplacés, copiés : réglages et liaisons suivent.
        bank.apply (0); p.setUnit (0, Fx::delay); p.setUnit (1, Fx::reverb); p.setUnit (2, Fx::chorus); const auto aim = specs()[(size_t) fxParam (0, fx::knob + 3)].target; const auto s = p.connect (source::macro1, aim, 0.5f);
        p.change (fxParam (0, fx::knob + 3), 0.9f); p.moveUnit (0, 2); const auto landed = p.kind (0) == Fx::reverb && p.kind (1) == Fx::chorus && p.kind (2) == Fx::delay && std::abs (p.plain (fxParam (2, fx::knob + 3)) - 0.9f) < 1.0e-4f;
        check (landed && paramAt ((int) p.plain (slotParam (s, slot::target))) == fxParam (2, fx::knob + 3), "Effet deplace : l'ordre, les reglages et la liaison suivent");
        p.copyUnit (0); check (p.kind (0) == Fx::reverb && p.kind (1) == Fx::reverb && p.kind (2) == Fx::chorus && p.kind (3) == Fx::delay && paramAt ((int) p.plain (slotParam (s, slot::target))) == fxParam (3, fx::knob + 3), "Effet duplique juste apres l'original");
        p.moveUnit (3, 8); check (p.kind (8) == Fx::delay && p.kind (3) == Fx::none, "Effet envoye dans le bus A"); p.setUnit (8, Fx::none); check (p.plain (slotParam (s, slot::source)) < 0.5f, "Effet retire : sa liaison aussi");
        p.setUnit (4, Fx::splitTwo); p.setUnit (5, Fx::eq); check (p.splitBefore (5) == Fx::splitTwo && p.splitBefore (4) == Fx::none, "Bandes proposees apres un separateur");
        p.setUnit (6, Fx::delay); check (p.parameter (fxParam (6, fx::knob)).getCurrentValueAsText() == "1/8 D" && std::abs (p.fxValue (6, 0, "1/4") - 6 / 15.0f) < 1.0e-4f && p.title (fxParam (6, fx::knob + 3)) == "Feedback" && p.family (fxParam (6, 0)) == "Main 7 Delay", "Noms et valeurs des boutons lisibles");
    }
    {
        // Presets de l'utilisateur, dans un dossier provisoire.
        Library::root = juce::File::createTempFile ("limaille-presets"); Library library; bank.apply (10); p.change (indexOf ("a_detune"), 41); p.setMacroName (0, "Mine"); p.setShape (1, Shape::parse ("0,0.2,0;1,0.9,0")); const auto file = Library::fileFor ("Lead", "Essai: a/b");
        const auto saved = Library::save (p, file); library.scan(); check (saved && library.items.size() == 1 && library.items[0].category == "Lead" && library.matches (p, library.items[0].file), "Preset enregistre et retrouve : " + (library.items.empty() ? juce::String() : library.items[0].name));
        bank.apply (0); check (! library.matches (p, library.items[0].file), "Un autre son ne lui ressemble pas"); const auto loaded = Library::load (p, library.items[0].file);
        check (loaded && library.matches (p, library.items[0].file) && std::abs (p.plain (indexOf ("a_detune")) - 41) < 0.01f && p.macroName (0) == "Mine" && p.kind (1) == Fx::reverb, "Preset recharge : reglages, effets, dessins et noms de macros");
        juce::MemoryBlock m; p.getStateInformation (m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); Library again; check (again.matches (q, library.items[0].file), "Le projet rouvert retrouve ce preset");
        const auto bad = Library::root.getChildFile ("casse" + Library::extension()); bad.replaceWithText ("<rien"); check (! Library::load (p, bad), "Fichier abime refuse sans rien changer");
        // Un état de la version 0.1, sans effets ni départs, se recharge avec les valeurs neutres.
        auto old = p.state.copyState(); for (int i = old.getNumChildren(); --i >= 0;) { const auto id = old.getChild (i)["id"].toString(); if (id.startsWith ("x") || id.startsWith ("send_") || id.startsWith ("bus_")) old.removeChild (i, nullptr); } p.state.replaceState (old);
        check (p.kind (0) == Fx::none && std::abs (p.plain (sendParam (0, send::main)) - 1) < 1.0e-4f && p.plain (sendParam (0, send::busA)) < 1.0e-4f, "Un projet de la version 0.1 s'ouvre sans effets, le son au rack principal");
        Library::root.deleteRecursively(); Library::root = juce::File();
    }
    {
        // Import : fichiers fabriqués ici, dans un dossier provisoire.
        const auto dir = juce::File::createTempFile ("limaille-import"); dir.createDirectory();
        const auto tone = [&] (const juce::File& f, double hz, double rate, int samples, int bits, const juce::StringPairArray& facts, int harmonics = 1)
        {
            juce::AudioBuffer<float> b (1, samples); for (int i = 0; i < samples; ++i) { auto v = 0.0; for (int h = 1; h <= harmonics; ++h) v += std::sin (juce::MathConstants<double>::twoPi * hz * h * i / rate) / h; b.setSample (0, i, (float) (0.4 * v)); }
            f.getParentDirectory().createDirectory(); std::unique_ptr<juce::AudioFormat> format; if (f.hasFileExtension ("wav")) format = std::make_unique<juce::WavAudioFormat>(); else if (f.hasFileExtension ("flac")) format = std::make_unique<juce::FlacAudioFormat>(); else format = std::make_unique<juce::AiffAudioFormat>();
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (f); std::unordered_map<juce::String, juce::String> marks; for (const auto& k : facts.getAllKeys()) marks[k] = facts[k];
            const auto w = format->createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (1).withBitsPerSample (bits).withMetadataValues (marks)); return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, samples);
        };
        const auto pitch = [&] (int note) { juce::AudioBuffer<float> o; play ({ note }, 0.6, 0.1, &o); const auto* d = o.getReadPointer (0); auto first = -1.0, last = 0.0; auto n = 0; for (int i = 9600; i < 26400; ++i) if (d[i - 1] < 0 && d[i] >= 0) { const auto t = i - d[i] / (double) (d[i] - d[i - 1]); if (first < 0) first = t; else ++n; last = t; } return n > 0 ? n * sr / (last - first) : 0.0; };
        const auto near = [] (double a, double b) { return std::abs (1200 * std::log2 (juce::jmax (1.0, a) / b)) < 6; }; const auto ready = [&] { p.prepareToPlay (sr, block); p.adopt(); p.prepareToPlay (sr, block); };
        juce::StringPairArray facts; facts.set ("MidiUnityNote", "57"); facts.set ("NumSampleLoops", "1"); facts.set ("Loop0Start", "11025"); facts.set ("Loop0End", "33074"); facts.set ("Loop0Type", "0");
        const auto wav = dir.getChildFile ("Marked.wav"), aiff = dir.getChildFile ("Plain Tone.aif"), flac = dir.getChildFile ("Small.flac"); check (tone (wav, 220, 44100, 44100, 24, facts) && tone (aiff, 330, 48000, 48000, 16, {}) && tone (flac, 440, 48000, 48000, 16, {}), "Fichiers d'essai WAV 24 bits, AIFF et FLAC ecrits");
        bank.apply (0); p.openFile (0, wav, false); ready(); check (p.engineOf (0) == Kind::sample && p.plain (srcParam (0, src::root)) == 57.0f && p.plain (srcParam (0, src::loop)) == 1.0f && std::abs (p.plain (srcParam (0, src::loopStart)) - 0.25f) < 0.001f && std::abs (p.plain (srcParam (0, src::loopEnd)) - 0.75f) < 0.001f, "WAV : note et boucle du fichier reprises");
        check (near (pitch (69), 440), "WAV joue une octave plus haut");
        p.openFile (0, aiff, false); ready(); check (p.plain (srcParam (0, src::root)) == 64.0f, "AIFF sans note : hauteur entendue, " + p.parameter (srcParam (0, src::root)).getCurrentValueAsText()); p.openFile (0, flac, false); ready(); check (p.plain (srcParam (0, src::root)) == 69.0f && near (pitch (69), 440), "FLAC lu");

        // Sauvegarde, réouverture, disparition, retour à côté du preset.
        p.openFile (0, wav, false); ready(); juce::MemoryBlock m; p.getStateInformation (m); { Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); q.setPlayConfigDetails (0, 2, sr, block); q.prepareToPlay (sr, block); check (q.engineOf (0) == Kind::sample && q.sources.material (0) != nullptr && ! q.sources.failed (0), "Projet rouvert : le fichier est retrouve"); }
        const auto away = dir.getChildFile ("Elsewhere"); away.createDirectory(); wav.moveFileTo (away.getChildFile ("Marked.wav"));
        {
            Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); q.setPlayConfigDetails (0, 2, sr, block); q.prepareToPlay (sr, block); juce::AudioBuffer<float> io (2, block); juce::MidiBuffer midi; midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); q.processBlock (io, midi);
            check (q.sources.failed (0) && q.sources.problem (0) == "Missing: Marked.wav" && q.soundOf (0).endsWith ("Marked.wav") && io.getMagnitude (0, block) == 0.0f, "Fichier absent : silence, message, reference gardee");
            juce::MemoryBlock again; q.getStateInformation (again); Processor r; r.setStateInformation (again.getData(), (int) again.getSize()); check (r.soundOf (0) == q.soundOf (0), "Enregistrer sans le fichier ne perd pas sa reference");
        }
        { p.state.state.setProperty ("userPreset", away.getChildFile ("Mine.limaille").getFullPathName(), nullptr); p.prepareToPlay (sr, block); p.setSound (0, import::refer (dir.getChildFile ("Marked.wav"))); ready(); check (! p.sources.failed (0) && p.sources.material (0) != nullptr, "Fichier retrouve a cote du preset"); p.state.state.removeProperty ("userPreset", nullptr); }
        const auto broken = dir.getChildFile ("Broken.wav"); broken.replaceWithText ("RIFF not really"); p.openFile (0, broken, false); ready(); check (p.sources.failed (0) && p.sources.problem (0) == "Cannot read Broken.wav", "Fichier abime : " + p.sources.problem (0));

        // SFZ : héritage, définitions, noms de notes, espaces, fins de région.
        tone (dir.getChildFile ("Kit Parts/Low One.wav"), 220, 48000, 48000, 16, {}); tone (dir.getChildFile ("Kit Parts/High.wav"), 440, 48000, 48000, 16, {}); tone (dir.getChildFile ("Kit Parts/Loud.wav"), 660, 48000, 48000, 16, {});
        const auto sfz = dir.getChildFile ("Kit.sfz"); sfz.replaceWithText ("// essai\n#define $TOP 127\n<control> default_path=Kit Parts\\\n<global> ampeg_release=0.3\n<group> hikey=59 pitch_keycenter=a3\n<region> sample=Low One.wav volume=-3 lokey=0\n/* autre\n groupe */ <group> lokey=c4 hikey=$TOP pitch_keycenter=69\n<region> sample=High.wav hivel=80\n<region> sample=Loud.wav lovel=81 pitch_keycenter=76 tune=0\n<region> sample=Loud.wav trigger=release\n<region> sample=Gone.wav\n");
        p.openFile (0, sfz, false); ready(); const auto kit = p.sources.hold (0); check (p.engineOf (0) == Kind::multisample && kit != nullptr && kit->zones.size() == 3 && kit->note == "1 sample is missing", "SFZ : trois zones lues, " + juce::String (kit != nullptr ? kit->note : std::string ("rien")));
        if (kit != nullptr) check (near (pitch (57), 220) && near (pitch (69), 440.0 * 660 / 659.2551), "SFZ : chaque zone a sa hauteur");
        const auto silly = dir.getChildFile ("Silly.sfz"); silly.replaceWithText ("<region> key="); p.openFile (0, silly, false); ready(); check (p.sources.failed (0), "SFZ sans zone : " + p.sources.problem (0));

        // Tables d'ondes.
        const auto frames = dir.getChildFile ("Frames.wav"); tone (frames, 48000.0 / 2048, 48000, 2048 * 8, 24, {}, 5); p.openFile (0, frames, true); ready(); check (p.engineOf (0) == Kind::wavetable && p.sources.holdTable (0) != nullptr && p.sources.holdTable (0)->frameCount() == 8 && near (pitch (69), 440), "Table de 8 images importee et juste");
        const auto voice = dir.getChildFile ("Voice.wav"); tone (voice, 147, 44100, 60000, 24, {}, 12); p.openFile (0, voice, true); ready(); check (p.sources.holdTable (0) != nullptr && near (pitch (69), 440), "Son quelconque change en table : juste, " + juce::String (pitch (69), 1) + " Hz");
        check (p.nameOfSound (0) == "Voice" && ! bank.matches (0), "Table importee : nom affiche"); bank.apply (0); check (p.waveOf (0).isEmpty() && bank.matches (0), "Un preset d'usine remplace la table importee");

        // Vieux projet : la 0.2 ne connaissait pas ces réglages.
        bank.apply (growl); auto old = p.state.copyState(); juce::StringArray fresh; for (int i = srcAt; i < fxAt; ++i) fresh.add (specs()[(size_t) i].id); for (int i = old.getNumChildren(); --i >= 0;) if (fresh.contains (old.getChild (i)["id"].toString())) old.removeChild (i, nullptr);
        p.setEngine (1, Kind::spectral); p.state.replaceState (old); auto plain = true; for (int i = srcAt; i < fxAt; ++i) plain &= std::abs (p.plain (i) - specs()[(size_t) i].def) < 1.0e-4f; check (plain && bank.matches (growl), "Un projet de la version 0.2 s'ouvre avec ses tables d'ondes");

        // La 0.3 ne connaissait ni la page Play ni ses zones : on part d'un preset d'arpège pour voir les valeurs neutres revenir.
        { auto arp = -1; for (int i = 0; i < (int) factoryPresets().size(); ++i) if (juce::String (factoryPresets()[(size_t) i].name) == "Arp - Bright Pluck") arp = i;
          bank.apply (growl); auto past = p.state.copyState(); juce::StringArray added; for (int i = playAt; i < slotAt; ++i) added.add (specs()[(size_t) i].id); auto removed = 0; for (int i = past.getNumChildren(); --i >= 0;) if (added.contains (past.getChild (i)["id"].toString())) { past.removeChild (i, nullptr); ++removed; }
          for (int n = 1; n <= 12; ++n) { past.removeProperty ("arp" + juce::String (n), nullptr); past.removeProperty ("clip" + juce::String (n), nullptr); } for (int n = 1; n <= 3; ++n) past.removeProperty ("drawn" + juce::String (n), nullptr);
          bank.apply (arp); const auto wasArp = p.playMode() == PlayMode::arp; juce::MemoryBlock data; if (const auto xml = past.createXml()) juce::AudioProcessor::copyXmlToBinary (*xml, data); p.setStateInformation (data.getData(), (int) data.getSize());
          auto neutral = true; for (int i = playAt; i < slotAt; ++i) neutral &= std::abs (p.plain (i) - specs()[(size_t) i].def) < 1.0e-4f; check (wasArp && removed == slotAt - playAt && neutral && p.playMode() == PlayMode::keys && p.arp (0).text() == Arp().text() && p.phrase (0).notes.empty() && bank.matches (growl), "Un projet de la version 0.3 s'ouvre en jeu direct, sans motif ni zone"); }
        dir.deleteRecursively();
    }
    {
        // MPE dans le plugin entier : canal principal 1, une note par canal.
        bank.apply (0); p.change (indexOf ("mpe"), 1); p.prepareToPlay (sr, block); juce::AudioBuffer<float> io (2, block); const auto send = [&] (std::initializer_list<juce::MidiMessage> all, int blocks) { for (int i = 0; i < blocks; ++i) { juce::MidiBuffer m; if (i == 0) for (const auto& x : all) m.addEvent (x, 0); p.processBlock (io, m); } };
        send ({ juce::MidiMessage::noteOn (2, 60, (juce::uint8) 100), juce::MidiMessage::noteOn (3, 60, (juce::uint8) 100), juce::MidiMessage::pitchWheel (3, 12000), juce::MidiMessage::controllerEvent (3, 74, 90) }, 20); const auto two = p.display().voices.load();
        send ({ juce::MidiMessage::noteOff (2, 60) }, 200); const auto one = p.display().voices.load(); send ({ juce::MidiMessage::controllerEvent (1, 64, 127), juce::MidiMessage::noteOff (3, 60) }, 200); const auto pedalled = p.display().voices.load(); send ({ juce::MidiMessage::controllerEvent (1, 64, 0) }, 200);
        check (two == 2 && one == 1 && pedalled == 1 && p.display().voices.load() == 0, "MPE : deux doigts sur la meme touche, pedale du canal principal, tout s'eteint " + juce::String (two) + juce::String (one) + juce::String (pedalled) + juce::String (p.display().voices.load()));
        for (const auto mode : { 1, 2 }) { p.change (playAt + play::mode, (float) mode); send ({ juce::MidiMessage::noteOn (2, 60, (juce::uint8) 100), juce::MidiMessage::noteOn (3, 64, (juce::uint8) 100) }, 40); send ({ juce::MidiMessage::noteOff (2, 60), juce::MidiMessage::noteOff (3, 64) }, 400); check (p.display().voices.load() == 0, "MPE avec l'arpegiateur ou un clip : aucune note coincee"); }
        shared::PresetBank gentle (p.state, factoryPresets(), { deviceSettings[0], deviceSettings[1], deviceSettings[2] }); p.change (indexOf ("quality"), 2); gentle.apply (growl); check (p.plain (indexOf ("mpe")) == 1.0f && p.plain (indexOf ("quality")) == 2.0f && gentle.matches (growl), "Changer de preset garde MPE et le surechantillonnage");
        Library::root = juce::File::createTempFile ("limaille-kept"); const auto file = Library::fileFor ("Lead", "Kept"); Library::save (p, file); p.change (indexOf ("mpe"), 0); p.change (indexOf ("quality"), 0); const auto fine = Library::load (p, file); Library l; check (fine && p.plain (indexOf ("mpe")) == 0.0f && p.plain (indexOf ("quality")) == 0.0f && l.matches (p, file), "Un preset de l'utilisateur ne change pas ces reglages non plus");
        // Un projet de la 0.4 ne connaissait pas ces réglages.
        bank.apply (growl); auto past = p.state.copyState(); for (int i = past.getNumChildren(); --i >= 0;) for (const auto* id : deviceSettings) if (past.getChild (i)["id"].toString() == id) { past.removeChild (i, nullptr); break; }
        p.change (indexOf ("mpe"), 2); p.change (indexOf ("quality"), 1); juce::MemoryBlock data; if (const auto xml = past.createXml()) juce::AudioProcessor::copyXmlToBinary (*xml, data); p.setStateInformation (data.getData(), (int) data.getSize());
        check (p.plain (indexOf ("mpe")) == 0.0f && p.plain (indexOf ("quality")) == 0.0f && p.plain (indexOf ("note_bend")) == 48.0f && bank.matches (growl), "Un projet de la version 0.4 s'ouvre sans MPE ni surechantillonnage");
    }
    {
        // Annuler et rétablir.
        auto& h = p.history; const auto cut = indexOf ("f1_cut"); const auto rest = [&] { juce::Thread::sleep (320); h.tick (false); }; juce::MemoryBlock blank; bank.apply (0); p.getStateInformation (blank); p.setStateInformation (blank.getData(), (int) blank.getSize()); check (! h.canUndo() && ! h.canRedo(), "Projet ouvert : rien a annuler");
        const auto was = p.plain (cut); auto& knob = p.parameter (cut); knob.beginChangeGesture(); for (const auto v : { 0.2f, 0.3f, 0.4f }) knob.setValueNotifyingHost (v); knob.endChangeGesture(); rest(); const auto now = p.plain (cut); check (h.canUndo() && h.undoName() == p.title (cut), "Un geste sur un bouton : un pas, " + h.undoName());
        p.undo(); const auto back = p.plain (cut) == was && h.canRedo() && ! h.canUndo(); p.undo (true); check (back && p.plain (cut) == now, "Annuler puis retablir un bouton, valeur exacte"); p.undo();
        knob.setValueNotifyingHost (0.9f); rest(); check (! h.canUndo(), "L'automation de l'hote n'entre pas dans l'historique"); p.change (cut, was); rest();
        p.setShape (0, Shape::parse ("0,0.2,0;1,0.9,0")); rest(); const auto drawn = p.shape (0).text(); p.setMacroName (1, "Heat"); rest(); p.undo(); const auto named = p.macroName (1) == "Macro 2" && p.shape (0).text() == drawn; p.undo(); check (named && p.shape (0).text() != drawn, "Dessin et nom de macro s'annulent un par un"); p.undo (true); check (p.shape (0).text() == drawn, "Dessin retabli");
        std::vector<float> before; for (int i = 0; i < (int) specs().size(); ++i) before.push_back (p.parameter (i).getValue()); const auto label = p.state.state.getProperty ("preset"); h.whole ("Preset", [&] { bank.apply (12); }); check (h.undoName() == "Preset" && bank.matches (12), "Charger un preset : un seul pas");
        p.undo(); const auto same = p.shape (0).text() == drawn && p.state.state.getProperty ("preset") == label; auto off = 0.0f; for (size_t i = 0; i < before.size(); ++i) off = juce::jmax (off, std::abs (p.parameter ((int) i).getValue() - before[i]));
        check (same && off < 1.0e-5f, "Annuler un preset rend le son qu'on avait, dessins compris, ecart " + juce::String (off, 6)); p.undo (true); check (bank.matches (12), "Preset retabli");
        for (int i = 0; i < 130; ++i) { knob.beginChangeGesture(); knob.setValueNotifyingHost ((float) (i % 7) / 7 + 0.01f); knob.endChangeGesture(); h.tick (false); juce::Thread::sleep (i % 26 == 0 ? 320 : 0); } rest(); auto steps = 0; while (h.canUndo() && steps < 500) { p.undo(); ++steps; } check (steps > 2 && steps <= 100, "Historique borne, " + juce::String (steps) + " pas");
        p.setStateInformation (blank.getData(), (int) blank.getSize()); check (! h.canUndo() && ! h.canRedo(), "Ouvrir un projet vide l'historique");
    }
    {
        // Catalogue : chaque preset d'usine est décrit, recherche, favoris, notes, fichier partagé.
        Library::root = juce::File::createTempFile ("limaille-marks"); Catalog c; c.scan(); juce::StringArray bare; for (const auto& e : c.all) if (e.tags.isEmpty()) bare.add (e.name); auto known = 0; for (const auto& d : described) for (const auto& e : c.all) known += e.name == d.name; check (bare.isEmpty() && known == (int) std::size (described) && c.all.size() == factoryPresets().size(), "Tous les presets d'usine ont des tags " + bare.joinIntoString (", "));
        const auto count = [&] { return (int) c.visible().size(); }; c.filter.text = "BASS deep"; const auto deep = count(); c.filter.text = "reese"; const auto one = count(); c.filter = {}; c.filter.tags.add ("vocal"); const auto vocal = count(); c.filter.category = "Pad"; const auto pads = count(); c.filter = {}; check (deep >= 3 && one == 1 && vocal > pads && pads >= 2 && count() == (int) c.all.size(), "Recherche, tags et categories se croisent");
        const auto id = c.all[3].id; check (c.mark (id, [] (auto& e) { e.favourite = true; e.stars = 4; e.remark = juce::String::fromUTF8 ("Refrain, \xc3\xa9t\xc3\xa9 <2>"); }), "Marques ecrites"); Catalog other; other.scan(); const auto* e = other.find (id); check (e != nullptr && e->favourite && e->stars == 4 && e->remark.contains ("<2>"), "Marques relues par un autre exemplaire");
        other.mark (other.all[5].id, [] (auto& x) { x.stars = 2; }); c.mark (c.all[6].id, [] (auto& x) { x.stars = 5; }); other.scan(); check (other.find (c.all[5].id)->stars == 2 && other.find (c.all[6].id)->stars == 5 && other.find (id)->stars == 4, "Deux exemplaires ouverts n'effacent pas leurs marques"); c.filter.text = "ete"; check (count() == 1, "Recherche dans les remarques, sans accent"); c.filter = {}; c.filter.favourites = true; check (count() == 1, "Favoris seuls"); c.filter = {}; c.filter.order = Catalog::Order::stars; check (c.all[(size_t) c.visible()[0]].stars == 5, "Tri par note");
        Catalog::marksFile().replaceWithText ("<MARKS><oops"); Catalog third; third.scan(); check (Library::root.getChildFile ("Marks damaged.xml").existsAsFile() && third.mark (id, [] (auto& x) { x.stars = 1; }), "Fichier de marques abime : mis de cote, jamais ecrase"); Library::root.deleteRecursively(); Library::root = juce::File();
    }
    if (argc < 2) return failures != 0;
    View::forced = true; bank.apply (1); p.prepareToPlay (sr, block); std::unique_ptr<juce::AudioProcessorEditor> e (p.createEditor()); auto& editor = dynamic_cast<Editor&> (*e); editor.size().set (1, false);
    const auto shot = [&] (int page, const char* name)
    {
        editor.show (page); editor.tick(); editor.refreshPreset(); const auto image = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f);
        const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[1]) + name + ".png"); file.deleteFile(); juce::FileOutputStream stream (file); juce::PNGImageFormat().writeImageToStream (image, stream);
    };
    for (const auto& [preset, page, name] : { std::tuple { named ("Bass - Reese"), 0, "-osc" }, { named ("Bass - Reese"), 1, "-mix" }, { named ("Bass - Reese"), 2, "-fx" }, { named ("Bass - Reese"), 3, "-matrix" }, { 1, 5, "-global" }, { growl, 0, "-growl" }, { named ("Pluck - Wide Super Saw"), 0, "-pluck" }, { named ("Pad - Drone and Rain"), 0, "-ember" }, { named ("Pad - Drone and Rain"), 1, "-ember-mix" }, { named ("Pad - Drone and Rain"), 2, "-ember-fx" } })
    { p.state.state.removeProperty ("userPreset", nullptr); bank.apply (preset); p.prepareToPlay (sr, block); play ({ 48, 55, 64 }, 5, 0, nullptr); juce::AudioBuffer<float> io (2, block); juce::MidiBuffer m; p.processBlock (io, m); shot (page, name); p.reset(); p.keyboard.reset(); }
    bank.apply (growl); p.setUnit (8, Fx::convolver); p.setUnit (9, Fx::eq); p.setUnit (12, Fx::splitThree); p.setUnit (13, Fx::phaser); p.setUnit (14, Fx::widener); editor.show (2); editor.showBuses (true); shot (2, "-bus");
    {
        // Les gestes de l'interface, appelés comme le ferait JUCE au bout d'un clic ou d'un dépôt. Le trajet réel de la souris n'est pas couvert ici.
        std::vector<FxCard*> cards; std::vector<Control*> controls; juce::Component* panel = nullptr;
        const std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* f = dynamic_cast<FxCard*> (k)) cards.push_back (f); if (auto* q = dynamic_cast<Control*> (k)) controls.push_back (q); if (dynamic_cast<SavePanel*> (k) != nullptr) panel = k; walk (*k); } };
        const auto box = [] (juce::Component& in, const char* title) -> juce::ComboBox* { for (auto* k : in.getChildren()) if (auto* b = dynamic_cast<juce::ComboBox*> (k); b != nullptr && b->getTitle() == title) return b; return nullptr; };
        bank.apply (0); editor.show (2); editor.showBuses (false); walk (editor); check (cards.size() == (size_t) fxCount && panel != nullptr, "Seize places d'effet dans la fenetre");
        const auto look = [&] (FxCard& c, const char* t) { c.openList (c.getLocalBounds()); auto* l = c.list(); l->search.setText (t, false); l->search.onTextChange(); return l->ids(); }; const auto first = look (*cards[0], ""); auto groups = 0; for (const auto& r : cards[0]->list()->rows()) groups += r.kind == SearchMenu::Row::Kind::group;
        check (first.size() == (size_t) Fx::count - 1 && groups == 5, "Menu des effets : cinq categories, tous les effets"); check (look (*cards[0], "ott") == std::vector<int> { (int) Fx::compressor } && look (*cards[0], "hyper") == std::vector<int> { (int) Fx::widener } && look (*cards[0], "bitcrush") == std::vector<int> { (int) Fx::distortion } && look (*cards[0], "conv") == std::vector<int> { (int) Fx::convolver }, "Recherche d'effet : noms, modes et mots des tutos");
        look (*cards[0], "delay"); cards[0]->list()->keyPressed (juce::KeyPress (juce::KeyPress::returnKey), nullptr); look (*cards[1], "reverb"); cards[1]->list()->keyPressed (juce::KeyPress (juce::KeyPress::returnKey), nullptr); editor.tick();
        box (*cards[1], "Mode")->setSelectedId (3, juce::sendNotificationSync); check (p.kind (0) == Fx::delay && p.kind (1) == Fx::reverb && p.plain (fxParam (1, fx::mode)) == 2.0f, "Menus Effet et Mode : le choix arrive au moteur");
        const juce::DragAndDropTarget::SourceDetails lifted (juce::var ("unit 0"), cards[0], {}); const auto takes = cards[1]->isInterestedInDragSource (lifted); cards[1]->itemDropped (lifted); editor.tick();
        check (takes && p.kind (0) == Fx::reverb && p.kind (1) == Fx::delay && cards[0]->findChildWithID ("type") != nullptr && dynamic_cast<DropButton&> (*cards[0]->findChildWithID ("type")).shown() == "Reverb", "Depot d'un effet sur un autre : l'ordre change, les menus suivent");
        controls.clear(); walk (*cards[1]); auto* knob = controls.empty() ? nullptr : controls[0]; const juce::DragAndDropTarget::SourceDetails chip (juce::var (source::lfo1), cards[0], {});
        check (knob != nullptr && knob->isInterestedInDragSource (chip) && ! knob->isInterestedInDragSource (lifted) && ! cards[1]->isInterestedInDragSource (chip), "Un bouton accepte une modulation, une place accepte un effet, jamais l'inverse");
        if (knob != nullptr) { knob->itemDropped (chip); auto found = false; for (int s = 0; s < slotCount; ++s) found |= (int) p.plain (slotParam (s, slot::source)) == source::lfo1 && paramAt ((int) p.plain (slotParam (s, slot::target))) == fxParam (1, fx::knob); check (found, "Depot du LFO 1 sur un bouton d'effet : liaison creee");
            // Le point orange règle la quantité.
            editor.invite (true); editor.invite (false); editor.tick(); juce::Component* dot = nullptr; for (auto* k : knob->getChildren()) if (k->getTitle() == "Modulation depth") dot = k; auto s = 0; while ((int) p.plain (slotParam (s, slot::source)) != source::lfo1) ++s; const auto was = p.plain (slotParam (s, slot::amount));
            const auto hand = [&] (juce::Point<float> x) { const auto t = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), x, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, dot, dot, t, { 6, 6 }, t, 1, true); }; const auto there = dot != nullptr && dot->isVisible() && knob->getLocalBounds().contains (dot->getBounds());
            if (dot != nullptr) { dot->mouseDown (hand ({ 6, 6 })); dot->mouseDrag (hand ({ 6, -54 })); dot->mouseUp (hand ({ 6, -54 })); } check (there && std::abs (p.plain (slotParam (s, slot::amount)) - was - 0.4f) < 0.01f, "Point de modulation : visible sur le bouton lie, le tirer regle la quantite"); p.disconnect (s); editor.tick(); check (dot != nullptr && ! dot->isVisible(), "Liaison retiree : le point disparait"); }
        Library::root = juce::File::createTempFile ("limaille-panel"); editor.openSave(); Library made; juce::TextEditor* name = nullptr; juce::TextButton* save = nullptr;
        for (auto* k : panel->getChildren()) { if (auto* t = dynamic_cast<juce::TextEditor*> (k)) name = t; if (auto* b = dynamic_cast<juce::TextButton*> (k); b != nullptr && b->getButtonText() == "Save") save = b; }
        name->setText ("From panel", juce::sendNotificationSync); save->onClick(); made.scan(); check (made.items.size() == 1 && made.items[0].name == "From panel" && ! panel->isVisible(), "Panneau Save : le fichier est ecrit et le panneau se ferme");
        Library::root.deleteRecursively(); Library::root = juce::File();
    }
    {
        // 0.8 : clic sur l'onde, flèches, menu des déformations, envois vers les filtres, taille de la fenêtre.
        const auto all = [&] (auto* kind) { using T = std::remove_pointer_t<decltype (kind)>; std::vector<T*> found; const std::function<void (juce::Component&)> walk = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* t = dynamic_cast<T*> (k)) found.push_back (t); walk (*k); } }; walk (editor); return found; };
        const auto at = [&] (int k) { return p.plain (oscParam (0, k)); }; bank.apply (0); editor.show (0); editor.tick();
        auto pickers = all ((Picker*) nullptr); auto warps = all ((WarpMenu*) nullptr); auto waves = all ((WaveView*) nullptr); auto boxes = all ((RouteBox*) nullptr); check (pickers.size() == 3 && warps.size() == 6 && waves.size() == 3 && boxes.size() == 10, "Page Osc : ondes, deformations et envois presents");
        std::set<int> met; for (size_t i = 0; i < tableNames.size(); ++i) { pickers[0]->step (1); met.insert ((int) at (osc::table)); } check (met.size() == tableNames.size(), "Fleches : toutes les ondes defilent, puis retour au debut");
        {
            // Le menu des ondes : les catégories, puis leurs formes à côté ; la recherche réunit le tout.
            using Kind = SearchMenu::Row::Kind; pickers[0]->clicked(); auto* w = pickers[0]->list(); const auto tally = [&] (Kind k) { auto n = 0; for (const auto& q : w->rows()) n += q.kind == k; return n; }; check (w != nullptr && w->getParentComponent() == &editor.scene() && tally (Kind::group) == (int) tableGroups.size() && tally (Kind::item) == 0 && tally (Kind::action) == 1 && w->ids().size() == tableNames.size(), "Menu des ondes : une ligne par categorie, " + juce::String (tally (Kind::group)));
            const auto t0 = juce::Time::getCurrentTime(); const auto hand = [&] (juce::Point<int> x) { const auto f = x.toFloat(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), f, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, w, w, t0, f, t0, 1, false); }; const auto placeOf = [&] (Kind k, int id) { for (const auto& q : w->rows()) if (q.kind == k && (k == Kind::item ? q.item->id : q.index) == id) return q.area.getCentre(); return juce::Point<int> (-1, -1); };
            auto tidy = true, drawn = true; for (int g = 0; g < (int) tableGroups.size(); ++g) { w->mouseMove (hand ({ 5, 5 })); w->mouseDown (hand (placeOf (Kind::group, g))); tidy = tidy && tally (Kind::item) == (int) tableGroups[(size_t) g].tables.size(); for (const auto& q : w->rows()) { tidy = tidy && w->getLocalBounds().contains (q.area); for (const auto& o : w->rows()) tidy = tidy && (&o == &q || ! o.area.intersects (q.area)); drawn = drawn && (q.kind != Kind::item || ! q.item->drawing.isEmpty()); } } check (tidy && drawn, "Menu des ondes : chaque categorie ouvre ses formes dessinees, sans deborder");
            w->mouseDown (hand (placeOf (Kind::group, 0))); w->mouseDown (hand (placeOf (Kind::item, 20))); check ((int) at (osc::table) == 20 && w->getParentComponent() == nullptr, "Cliquer sur une onde la choisit et referme le menu");
            pickers[0]->clicked(); const auto found = [&] (const char* t) { w->search.setText (juce::String::fromUTF8 (t), false); w->search.onTextChange(); return w->ids(); }; const auto has = [] (const std::vector<int>& v, int t) { return std::find (v.begin(), v.end(), t) != v.end(); };
            check (found ("fm").size() >= 6 && has (found ("SYNC sq"), 30) && found ("sync sq").size() == 1 && has (found ("carr\xc3\xa9"), 21) && has (found ("chiptune"), 17) && has (found ("8 bit"), 16) && found ("zzz").empty(), "Recherche d'onde : nom, categorie, deux mots, accents, mots voisins"); found ("s"); check (tally (Kind::item) == 16, "Longue liste : seize lignes, le reste a la molette");
            const auto key = [&] (int code) { w->keyPressed (juce::KeyPress (code), nullptr); }; found ("square"); key (juce::KeyPress::returnKey); const auto entered = (int) at (osc::table) == 21 && w->getParentComponent() == nullptr;
            pickers[0]->clicked(); const auto anew = w->search.isEmpty() && tally (Kind::group) == (int) tableGroups.size(); found ("fm"); key (juce::KeyPress::downKey); key (juce::KeyPress::downKey); const auto walked = (int) at (osc::table); key (juce::KeyPress::returnKey); check (anew && entered && walked == 33 && (int) at (osc::table) == 33 && w->getParentComponent() == nullptr, "Menu des ondes : Entree prend le bon nom, les fleches font essayer");
            // Le numéro de WT Pos suit la table.
            const auto wt = [&]() -> juce::Slider* { for (auto* c : all ((juce::Slider*) nullptr)) if (c->getName() == "WT Pos") return c; return nullptr; }; const auto wait = [&] (int t) { p.change (oscParam (0, osc::table), (float) t); p.prepareToPlay (sr, block); editor.tick(); };
            wait (47); p.change (oscParam (0, osc::pos), 1); editor.tick(); const auto last = wt()->getTextFromValue (1), third = wt()->getTextFromValue (wt()->getValueFromText ("3")); wait (20); const auto alone = wt()->getTextFromValue (1); wait (1); const auto many = wt()->getTextFromValue (1); check (last == "8" && third == "3" && alone == "1" && many == juce::String (WaveView::shapesOf (p, 0)) && many.getIntValue() > 8, "WT Pos : le numero de la forme, " + last + ", " + alone + ", " + many); bank.apply (0); editor.tick();
        }
        auto grid = all ((ShapeGrid*) nullptr); check (grid.size() == 1 && grid[0]->getNumChildComponents() == (int) subNames.size(), "Sub : un bouton par forme");
        auto right = true; for (int i = 0; i < grid[0]->getNumChildComponents(); ++i) { auto* b = dynamic_cast<juce::Button*> (grid[0]->getChildComponent (i)); b->onClick(); right &= (int) p.plain (subAt + sub::shape) == subOrder[i] && b->getToggleState() && b->getTooltip() == juce::String (subNames[(size_t) subOrder[i]]); } check (right, "Sub : cliquer sur un dessin choisit la forme et l'allume");
        {
            auto& v = *all ((EnvelopeView*) nullptr)[0]; const auto env1 = [&] (int k) { return p.plain (envParam (0, k)); }; const auto hand = [&] (juce::Point<float> x, juce::Point<float> from, bool alt = false) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), x, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | (alt ? juce::ModifierKeys::altModifier : 0)), 1.0f, 0, 0, 0, 0, &v, &v, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, x != from); };
            const auto drag = [&] (int h, juce::Point<float> by, bool alt = false) { const auto a = *v.placeOf (h); v.mouseDown (hand (a, a, alt)); v.mouseDrag (hand (a + by * 0.5f, a, alt)); v.mouseDrag (hand (a + by, a, alt)); const auto now = v.placeOf (h); v.mouseUp (hand (a + by, a, alt)); return now ? now->getDistanceFrom (a + by) : 1000.0f; };
            using E = EnvelopeView; auto off = drag (E::corner, { 0, 40 }); check (env1 (env::sustain) < 0.9f && std::abs (env1 (env::decay) - 0.6f) < 0.001f && off < 1, "Enveloppe : tirer le coin vers le bas baisse Sustain seul");
            off = drag (E::corner, { -30, 0 }); check (env1 (env::decay) < 0.6f && off < 1, "Enveloppe : le tirer de cote change Decay, le point suit la main"); off = drag (E::peak, { 25, 0 }); check (env1 (env::attack) > 0.005f && env1 (env::hold) == 0 && off < 1, "Enveloppe : le point du haut regle Attack");
            drag (E::peak, { 20, 0 }, true); check (env1 (env::hold) > 0.001f && v.placeOf (E::plateau), "Enveloppe : Alt sur le point du haut sort Hold"); off = drag (E::plateau, { 10, 0 }); check (off < 1, "Enveloppe : Hold a ensuite son point");
            off = drag (E::finish, { 40, 0 }); check (env1 (env::release) > 0.15f, "Enveloppe : le dernier point regle Release"); const auto bent = env1 (env::decayCurve); off = drag (E::decayBend, { 0, -8 }); check (env1 (env::decayCurve) < bent && off < 1, "Enveloppe : le petit point courbe la chute");
            off = drag (E::finish, { 2000, 0 }); check (v.placeOf (E::finish)->x <= (float) v.getWidth() && env1 (env::release) <= 15, "Enveloppe : la courbe reste dans son cadre, meme tiree tres loin");
            p.change (envParam (0, env::sustain), 0.3f); check (std::abs (v.placeOf (E::corner)->y - (8 + 0.7f * ((float) v.getHeight() - 16))) < 0.5f, "Enveloppe : les boutons deplacent les points"); const auto c = *v.placeOf (E::corner); v.mouseDoubleClick (hand (c, c)); check (env1 (env::sustain) == 1 && std::abs (env1 (env::decay) - 0.6f) < 0.001f, "Enveloppe : double-clic remet le point a sa place"); bank.apply (0);
        }
        auto opened = 0; waves[0]->onClick = [&] { ++opened; }; const auto now = juce::Time::getCurrentTime(); const auto mouse = [&] (juce::Point<float> x, juce::Point<float> from) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), x, juce::ModifierKeys::leftButtonModifier, 1.0f, 0, 0, 0, 0, waves[0], waves[0], now, from, now, 1, x != from); };
        const auto before = at (osc::pos); waves[0]->mouseDown (mouse ({ 50, 80 }, { 50, 80 })); waves[0]->mouseUp (mouse ({ 50, 80 }, { 50, 80 })); const auto still = at (osc::pos) == before; waves[0]->mouseDown (mouse ({ 50, 80 }, { 50, 80 })); waves[0]->mouseDrag (mouse ({ 50, 20 }, { 50, 80 })); waves[0]->mouseUp (mouse ({ 50, 20 }, { 50, 80 }));
        check (opened == 1 && still && at (osc::pos) > before + 0.2f, "Cliquer sur l'onde ouvre le menu, tirer change WT Pos");
        warps[0]->choose (Warp::fm, 3); warps[1]->choose (Warp::bendPlus, 0); check (warps[0]->text() == "FM (Sub)" && warps[1]->text() == "Bend +" && at (osc::from) == 3, "Menu Warp : FM depuis le sub, puis Bend +");
        bank.apply (0); warps[0]->choose (Warp::fm, 1); p.change (oscParam (0, osc::warp2), (float) (int) Warp::pd); check (warps[1]->text() == "PD (B)", "La seconde deformation suit la source de la premiere"); warps[0]->choose (Warp::fm, 4); check (warps[0]->text() == "FM (Noise)" && warps[1]->text() == "PD (B)", "Changer la premiere source ne touche pas a la seconde");
        bank.apply (0); RouteBox *one = boxes[0], *two = boxes[5]; const auto route = [&] { return (Route) (int) at (osc::route); }; const auto first = route(); two->clicked(); const auto both = route(); one->clicked(); const auto second = route(); two->clicked(); const auto none = route(); one->clicked();
        check (first == Route::filter1 && both == Route::both && second == Route::filter2 && none == Route::direct && route() == Route::filter1, "Cases A des filtres : 1, les deux, 2, aucun, 1");
        auto fits = true; for (const auto z : { 0.5f, 0.75f, 1.25f, 1.5f, 2.0f }) { editor.size().set (z, false); const auto shownAt = editor.getLocalArea (&editor.scene(), editor.scene().getLocalBounds()); fits = fits && std::abs (shownAt.getWidth() - editor.getWidth()) <= 1 && std::abs (shownAt.getHeight() - editor.getHeight()) <= 1 && editor.scene().getWidth() == Editor::wide; } check (fits, "Tailles de 50 a 200 % : tout le contenu suit la fenetre");
        auto kept = true; for (const auto z : { 0.5f, 0.6f, 0.75f, 0.9545f, 1.01f, 1.25f, 1.7f, 2.0f }) { editor.size().set (z, false); for (auto* v : all ((View*) nullptr)) if (v->isShowing() || v->isVisible()) { const auto dirty = editor.getLocalArea (v, v->getLocalBounds().reduced (View::rim).toFloat()).getSmallestIntegerContainer(); kept = kept && v->getLocalBounds().toFloat().expanded (0.01f).contains (v->getLocalArea (&editor, dirty.toFloat())); } } check (kept, "Vues animees : la zone redessinee ne deborde sur rien, a toute taille");
        const juce::Rectangle<int> laptop (0, 37, 1512, 868), desk (0, 25, 2560, 1330); auto& z = editor.size(); check (z.sizeFor (laptop, 0) == 0.9f && z.sizeFor (laptop, 2) == 0.9f && z.sizeFor (desk, 0) == 1.25f && z.sizeFor (desk, 0.5f) == 0.5f && z.sizeFor (desk, 0.96f) == 1.0f && ! editor.isResizable(), "Tailles fixes : la plus grande qui tient, une ancienne taille libre rejoint la plus proche");
        Zoom::folder = juce::File::createTempFile ("limaille-zoom"); z.set (0.75f, true); { std::unique_ptr<juce::AudioProcessorEditor> again (p.createEditor()); check (std::abs (dynamic_cast<Editor&> (*again).size().now() - 0.75f) < 0.01f, "Taille retenue a la prochaine ouverture"); } Zoom::folder.deleteRecursively(); Zoom::folder = juce::File(); z.set (1, false); bank.apply (0);
    }
    {
        // Un moteur différent par oscillateur, deux états par moteur.
        bank.apply (0); for (int o = 0; o < oscCount; ++o) p.change (oscParam (o, osc::on), 1); const auto run = [&] (const char* name) { p.prepareToPlay (sr, block); p.adopt(); p.prepareToPlay (sr, block); editor.show (0); editor.tick(); play ({ 60, 64 }, 0.7, 0, nullptr); juce::AudioBuffer<float> io (2, block); juce::MidiBuffer m; p.processBlock (io, m); shot (0, name); p.reset(); p.keyboard.reset(); };
        p.setEngine (0, Kind::sample); p.setEngine (1, Kind::granular); p.setEngine (2, Kind::spectral); p.setSound (0, "factory:Choir"); run ("-engines");
        p.setSound (0, "factory:Drum Kit"); p.setEngine (1, Kind::multisample); p.setSieve (2, Shape::parse ("0,1,0;0.4,1,0;0.5,0.15,0;0.7,0.8,0.3;1,0,0")); p.change (srcParam (2, src::sieve), 1); p.change (srcParam (0, src::slices), 5);
        const std::function<void (juce::Component&)> press = [&] (juce::Component& c) { for (auto* k : c.getChildren()) { if (auto* b = dynamic_cast<juce::TextButton*> (k); b != nullptr && b->getButtonText() == "Sieve" && b->isVisible()) { b->setToggleState (true, juce::dontSendNotification); b->onClick(); } press (*k); } }; editor.show (0); editor.tick(); press (editor); run ("-engines2");
        p.setSound (1, "~/nowhere/Lost Piano.sfz"); p.setSound (0, ""); run ("-missing");
    }
    {
        // Arpégiateur, clips et tables dessinées, avec les gestes de la souris envoyés directement aux vues.
        const auto mouse = [] (juce::Component& c, juce::Point<float> p, juce::Point<float> from, int mods = juce::ModifierKeys::leftButtonModifier)
        { const auto now = juce::Time::getCurrentTime(); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (mods), 1.0f, 0, 0, 0, 0, &c, &c, now, from, now, 1, p != from); };
        const auto drag = [&] (juce::Component& c, juce::Point<float> a, juce::Point<float> b, int mods = juce::ModifierKeys::leftButtonModifier) { c.mouseDown (mouse (c, a, a, mods)); if (a != b) for (int i = 1; i <= 8; ++i) c.mouseDrag (mouse (c, a + (b - a) * ((float) i / 8), a, mods)); c.mouseUp (mouse (c, b, a, mods)); };
        struct Song final : juce::AudioPlayHead { double ppq = 0; bool runs = true; juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (runs); i.setBpm (120.0); i.setPpqPosition (ppq); return i; } } song;
        bank.apply (0); p.prepareToPlay (sr, block); editor.show (4); editor.tick(); auto* cards = editor.patterns(); check (cards != nullptr, "Page Play ouverte"); cards->edit (false); editor.tick(); auto& grid = cards->grid(); auto& roll = cards->roll();
        drag (grid, grid.cell (ArpView::velocity, 0, 16).getTopLeft().translated (4, 2), grid.cell (ArpView::velocity, 15, 16).getBottomRight().translated (-4, -2)); const auto a = p.arp (0); check (a.steps[0].velocity > 0.9f && a.steps[15].velocity < 0.1f && std::abs (a.steps[8].velocity - 0.5f) < 0.2f, "Motif : une rampe de velocite dessinee d'un geste");
        drag (grid, grid.cell (ArpView::play, 3, 16).getCentre(), grid.cell (ArpView::play, 3, 16).getCentre()); drag (grid, grid.cell (ArpView::ratchet, 2, 16).getCentre(), grid.cell (ArpView::ratchet, 2, 16).getCentre()); check (! p.arp (0).steps[3].on && p.arp (0).steps[2].ratchet == 2, "Motif : pas eteint, repetition");
        cards->edit (true); editor.tick(); auto c = p.phrase (0); drag (roll, { roll.xOf (1.02, c), roll.yOf (60) + 3 }, { roll.xOf (1.98, c), roll.yOf (60) + 3 }); c = p.phrase (0); check (c.notes.size() == 1 && c.notes[0].start == 1.0f && c.notes[0].note == 60 && std::abs (c.notes[0].length - 1) < 0.01f, "Piano roll : note posee et etiree, " + juce::String (c.notes.empty() ? 0.0f : c.notes[0].length));
        drag (roll, { roll.xOf (1.3, c), roll.yOf (60) + 3 }, { roll.xOf (0.3, c), roll.yOf (67) + 3 }); c = p.phrase (0); check (c.notes.size() == 1 && c.notes[0].start == 0.0f && c.notes[0].note == 67, "Piano roll : note deplacee d'un temps et d'une quinte");
        drag (roll, { roll.xOf (3.02, c), roll.yOf (55) + 3 }, { roll.xOf (3.02, c), roll.yOf (55) + 3 }); drag (roll, { roll.xOf (2.5, c), roll.yOf (50) }, { roll.xOf (3.9, c), roll.yOf (58) }, juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier); roll.keyPressed (juce::KeyPress (juce::KeyPress::backspaceKey)); check (p.phrase (0).notes.size() == 1, "Piano roll : selection effacee au clavier");
        roll.lane = 1; drag (roll, { roll.xOf (0, c) + 1, roll.strip().getBottom() - 2 }, { roll.xOf (0, c) + 1, roll.strip().getBottom() - 2 }); drag (roll, { roll.xOf (4, c) - 1, roll.strip().getY() + 2 }, { roll.xOf (4, c) - 1, roll.strip().getY() + 2 }); check (p.phrase (0).lanes[0].size() == 2, "Piste d'automation : deux points");
        {   // Le plugin entier : clip en boucle avec macro, bouclage, arrêt, état rouvert.
            p.setPlayHead (&song); c = p.phrase (0); c.notes = { { 0, 0.9f, 60, 0.9f }, { 1, 2.9f, 64, 0.9f } }; c.song = true; p.setPhrase (0, c); p.change (playAt + play::mode, (float) (int) PlayMode::clip); p.prepareToPlay (sr, block); juce::AudioBuffer<float> io (2, block); juce::MidiBuffer none; auto loud = 0.0f;
            for (int i = 0; i < 700; ++i) { song.ppq = std::fmod (i * block / sr * 2, 3.3); p.processBlock (io, none); loud = juce::jmax (loud, io.getMagnitude (0, block)); } song.runs = false; for (int i = 0; i < 300; ++i) p.processBlock (io, none); check (loud > 0.05f && io.getMagnitude (0, block) < 1.0e-5f && p.display().voices.load() == 0, "Clip dans le plugin : boucle de l'hote puis arret, silence complet");
            juce::MemoryBlock m; p.getStateInformation (m); Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); check (q.phrase (0).text() == p.phrase (0).text() && q.arp (0).text() == p.arp (0).text() && q.playMode() == PlayMode::clip, "Projet rouvert : motifs, clips et mode de jeu");
            // Enregistrement
            p.change (playAt + play::clip, 1); p.record (true); juce::MidiBuffer on, off; on.addEvent (juce::MidiMessage::noteOn (1, 62, (juce::uint8) 90), 100); off.addEvent (juce::MidiMessage::noteOff (1, 62), 100); for (int i = 0; i < 10; ++i) p.processBlock (io, none); p.processBlock (io, on); for (int i = 0; i < 46; ++i) p.processBlock (io, none); p.processBlock (io, off); p.record (false); const auto r = p.phrase (1); check (r.notes.size() == 1 && r.notes[0].note == 62 && r.notes[0].start < 0.001f && std::abs (r.notes[0].length - 47 * block / sr * 2) < 0.002f, "Enregistrement dans un clip vide, transport arrete"); p.setPlayHead (nullptr);
        }
        const auto dir = juce::File::createTempFile ("limaille-play"); dir.createDirectory();
        { juce::MidiFile file; file.setTicksPerQuarterNote (480); juce::MidiMessageSequence s; for (int i = 0; i < 8; ++i) { s.addEvent (juce::MidiMessage::noteOn (1, 60 + i, (juce::uint8) 80), 4 * 480 + i * 240); s.addEvent (juce::MidiMessage::noteOff (1, 60 + i), 4 * 480 + i * 240 + 200); } file.addTrack (s); const auto f = dir.getChildFile ("Line.mid"); { juce::FileOutputStream o (f); file.writeTo (o); }
          p.change (playAt + play::clip, 2); editor.tick(); cards->filesDropped ({ f.getFullPathName() }, 0, 0); const auto i = p.phrase (2); check (i.notes.size() == 8 && i.notes[0].start == 0.0f && std::abs (i.notes[7].start - 3.5f) < 1.0e-4f && i.length == 4.0f, "Fichier MIDI depose : huit croches, mesure vide retiree"); const auto bad = dir.getChildFile ("Bad.mid"); bad.replaceWithText ("nothing"); cards->openMidi (bad); check (p.phrase (2).notes.size() == 8, "Fichier MIDI abime : le clip reste"); }

        // Éditeur de tables
        bank.apply (0); p.prepareToPlay (sr, block); editor.editTable (0); editor.tick(); auto* tables = editor.tables(); check (tables != nullptr && tables->desk.table.frames.size() == 64 && p.waveOf (0).isEmpty() && bank.matches (0), "Ouvrir l'editeur ne change rien au son");
        const auto pitch = [&] { juce::AudioBuffer<float> o; play ({ 69 }, 0.6, 0.1, &o); const auto* d = o.getReadPointer (0); auto first = -1.0, last = 0.0; auto n = 0; for (int i = 9600; i < 26400; ++i) if (d[i - 1] < 0 && d[i] >= 0) { const auto t = i - d[i] / (double) (d[i] - d[i - 1]); if (first < 0) first = t; else ++n; last = t; } return n > 0 ? n * sr / (last - first) : 0.0; };
        tables->desk.table = Sketch(); tables->formula.setText ("sine(x) + 0.3*t*sine(3*x)"); tables->compute (true); p.prepareToPlay (sr, block); check (p.waveOf (0) == "drawn:Drawn table" && p.sources.holdTable (0) != nullptr && p.sources.holdTable (0)->frameCount() == 16 && std::abs (pitch() - 440) < 1, "Formule sur 16 images, jouee juste : " + juce::String (pitch(), 1) + " Hz");
        const auto third = Sketch::harmonics (tables->desk.table.frames[15]); check (std::abs (third[2] / third[0] - 0.3f) < 0.01f, "La formule donne le bon harmonique"); tables->formula.setText ("sine(x"); tables->compute (false); check (tables->message == "Missing )", "Formule fausse : message " + tables->message);
        { Sketch::Frame f = Sketch::sine(); Sketch::setHarmonic (f, 5, 0.5f); const auto h = Sketch::harmonics (f); check (std::abs (h[4] - 0.5f) < 1.0e-4f && std::abs (h[0] - 1) < 1.0e-4f && h[3] < 1.0e-4f, "Harmonique regle a la main"); }
        { Sketch s; auto b = Sketch::sine(); for (auto& v : b) v = -v; s.frames.push_back (b); s.morph = Sketch::Morph::spectral; const auto w = s.build(); auto least = 1.0f; for (int f = 0; f < w->frameCount(); ++f) { auto top = 0.0f; for (int i = 0; i < 2048; ++i) top = std::max (top, std::abs (w->frame (0, f)[i])); least = std::min (least, top); } check (w->frameCount() == 64 && least > 0.9f, "Passage par les harmoniques : 64 images, jamais de creux"); }
        const auto wav = dir.getChildFile ("Out.wav"); check (tables->write (wav) && import::table (wav).table != nullptr && import::table (wav).table->frameCount() == 16, "Table exportee en WAV puis relue"); { const auto back = import::table (wav).table; auto off = 0.0f; for (int f = 0; f < 16; ++f) for (int i = 0; i < 2048; ++i) off = std::max (off, std::abs (back->frame (0, f)[i] - p.sources.holdTable (0)->frame (0, f)[i])); check (off < 0.002f, "Aller-retour WAV : ecart " + juce::String (off, 5)); }
        juce::MemoryBlock m; p.getStateInformation (m); { Processor q; q.setStateInformation (m.getData(), (int) m.getSize()); q.setPlayConfigDetails (0, 2, sr, block); q.prepareToPlay (sr, block); check (q.sources.holdTable (0) != nullptr && q.sources.holdTable (0)->frameCount() == 16, "Projet rouvert avec sa table dessinee, " + juce::String ((int) m.getSize() / 1024) + " ko"); }
        for (const auto* bad : { "", "1", "1:", "1:AAAA", "9:!!!!" }) { Sketch s; check (! Sketch::parse (bad, s) && s.frames.size() == 1, "Table abimee refusee"); }
        tables->desk.table.morph = Sketch::Morph::spectral; editor.tick(); tables->formula.setText ("sine(x) + 0.3*t*sine(3*x)"); tables->use (1); shot (6, "-table"); tables->filesDropped ({ wav.getFullPathName() }, 0, 0); check (tables->desk.table.frames.size() == 16, "Fichier depose dans l'editeur"); bank.apply (0); check (bank.matches (0) && ! p.state.state.hasProperty ("drawn1"), "Un preset d'usine efface la table dessinee"); dir.deleteRecursively();
        editor.tick(); check (tables->desk.table.frames.size() == 64, "L'editeur suit le preset");
    }
    {
        // Images de la page Play : un motif, puis un clip, avec de quoi les remplir.
        bank.apply (0); p.change (playAt + play::mode, 1); p.change (indexOf ("key_scale"), 2); p.setArp (0, Arp::parse ("shape=2;rate=12;oct=2;swing=0.2;steps=x|0,0,0.6|0,0,0.9,0.5,1,2|-x|0,12,1|0,0,0.5,1,0.6|3,0,0.8|0,7,0.7,1.5|x|-x|0,0,0.9,0.4,1,3|0,-12,0.6|1,0,1|0,0,0.5,1,0.5|0,0,0.7|2,12,0.9,0.6,1,4")); p.prepareToPlay (sr, block);
        editor.show (4); editor.tick(); editor.patterns()->edit (false); play ({ 48, 55, 60, 63 }, 1, 0, nullptr); juce::AudioBuffer<float> io (2, block); juce::MidiBuffer m; p.processBlock (io, m); shot (4, "-arp"); p.reset(); p.keyboard.reset();
        p.change (playAt + play::mode, 2); p.setPhrase (0, Phrase::parse ("len=8;loop=1;notes=0,1.5,48,0.9|0,0.5,63,0.6|0.5,0.5,67,0.5|1.5,0.5,70,0.8|2,1,60,0.9|2.5,1.5,72,0.7|4,1.5,44,0.9|4,1,63,0.6|5,0.5,68,0.8|5.5,0.5,72,0.6|6,2,46,1|6.5,0.25,65,0.5|6.75,0.25,68,0.6|7,1,70,0.9;m1=0,0.1|3,0.8|4,0.3|8,1")); editor.tick(); editor.patterns()->edit (true); editor.patterns()->roll().centre(); editor.patterns()->roll().lane = 1; play ({ 60 }, 1.1, 0, nullptr); p.processBlock (io, m); shot (4, "-clip"); p.reset(); p.keyboard.reset();
    }
    {
        // Le navigateur, dans la fenêtre du plugin.
        Library::root = juce::File::createTempFile ("limaille-browse"); bank.apply (12); Library::save (p, Library::fileFor ("Lead", "My Siren")); { Catalog c; c.scan(); for (const auto i : { 2, 11, 17, 37 }) c.mark (c.all[(size_t) i].id, [i] (auto& x) { x.favourite = i != 17; x.stars = 2 + i % 4; }); c.mark (c.all[37].id, [] (auto& x) { x.remark = "Intro, one octave down. Try Heat at half."; }); }
        p.state.state.removeProperty ("userPreset", nullptr); bank.apply (37); editor.show (0); editor.openBrowser(); auto& b = editor.browser(); check (b.isVisible() && b.rows() == (int) factoryPresets().size() + 1 && b.chosen() != nullptr && b.chosen()->factory == 37, "Navigateur ouvert sur le preset en cours"); shot (0, "-browser");
        b.search.setText ("lead bright", juce::sendNotificationSync); b.search.onTextChange(); const auto found = b.rows(); b.pick (0); editor.tick(); check (found > 0 && found < 10 && b.chosen() != nullptr && bank.current() == b.chosen()->factory, "Recherche puis clic : le preset est charge, " + juce::String (found) + " trouves"); p.undo(); check (bank.current() == 37 && bank.matches (37), "Annuler revient au preset precedent"); p.undo (true);
        b.stars.onPick (5); b.heart.onClick(); b.remark.setText ("Loud", false); b.remark.onFocusLost(); Catalog c; c.scan(); const auto* seen = b.chosen() == nullptr ? nullptr : c.find (b.chosen()->id); check (seen != nullptr && seen->stars == 5 && seen->favourite && seen->remark == "Loud", "Note, favori et remarque gardes depuis le navigateur"); shot (0, "-browser-search");
        b.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); const auto cleared = b.isVisible() && b.search.getText().isEmpty(); b.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)); check (cleared && ! b.isVisible(), "Echap vide la recherche, puis ferme"); Library::root.deleteRecursively(); Library::root = juce::File();
    }
    bank.apply (growl); editor.show (0); editor.openSave(); shot (0, "-save");
    return failures != 0;
}
