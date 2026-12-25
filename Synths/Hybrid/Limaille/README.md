# Limaille

Limaille is an original hybrid synthesizer for macOS, with its own engine, interface, wavetables and sounds. Each oscillator reads a wavetable, a sample, a multisampled instrument, a cloud of grains or a spectral analysis. Wavetables, impulse responses and factory sounds are computed by formula, except one: the Grand Piano is a real recording ([credits](#grand-piano)). The 160 presets were made for it.

![Limaille, oscillator page](../../../docs/screenshots/limaille.png)

Audio Unit and VST3. Early version: the presets were balanced with measurements, so trust your ears for the last touch.

## Install

There is no binary download. You need Xcode command line tools and CMake. From the root of the repository:

```bash
./scripts/install.sh Limaille
```

The script builds, signs and installs the plugin for your user, then runs Apple's `auval` check. Restart your host if it does not show up.

## Presets

| Family | What is there |
|---|---|
| Pluck, Lead, Chords, Bass, Arp | festival and progressive house sounds: stacked saws, snapping filters, delays in time with the song, pumping basses |
| Piano | six dance pianos built on a recorded grand: bright, hard, octaves, with a saw, short stab, soft |
| Keys | electric pianos, organs, warm and lo-fi keys |
| 8-Bit | pulses, stepped triangle, coarse noise, very fast arpeggios, drums |
| Layers | six sets of sounds that are meant to be stacked |
| Pad, Rhythm, Sequence, Drums, FX, Texture | the rest of a track, from beds to risers |

A preset is named after its use and its sound: `Pluck - Bright Saw`, `Bass - Deep Sub`, `Lead - Trance Super Saw`. Names changed in 0.7: older projects, ratings and favorites follow by themselves, and no setting moves. The first time you rate a preset, the previous marks are kept in `Marks before 0.7.xml`.

### Stacking presets

The sets are Festival, Electro, House, Bass, Progressive and Big Room. Search the name of a set and "layer" in the browser to see its three or four parts, among Attack, Body, Piano, Wide, Sub and 8-Bit.

1. Make one track per part, load one preset on each, and give all of them the same notes.
2. Try the 8-Bit part one octave higher: it is the thin square wave that makes the stack sparkle.
3. In Logic Pro, select the tracks and create a Summing Track Stack to control them together.

Default levels are set for the whole set, so a part played alone is quieter than other presets. Sub parts are mono.

### Grand Piano

The sounds come from [Salamander Grand Piano](https://github.com/sfzinstruments/SalamanderGrandPiano) by Alexander Holm, under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). They were modified for Limaille: 4 of 16 velocities kept, trimmed, shortened with a fade, microphones aligned and recentered, retuned, levels evened, converted to 16 bits. See [the full credits](assets/piano/LICENSES.md).

The recording is 18 MB in each format, and takes about 260 MB of memory once a preset uses it, shared between the tracks of a same process. Nothing is loaded otherwise. Notes last 1 to 6 seconds depending on the key.

## Following tutorials

The Osc page reads from left to right like most wavetable synths: sub and noise, oscillators A, B and C, filters, with envelopes, LFOs and macros underneath and the voicing next to the keyboard. Inside an oscillator, from top to bottom: engine and output, wave, Oct / Sem / Fin / Crs, drawing, Phase and Rand, WT Pos / Unison / Detune / Blend / Pan, the two warps and Level. Settings that are particular to Limaille come last.

| A tutorial says | In Limaille |
|---|---|
| Pick a wavetable | Click the wave, or its name: pick a category, then a shape with its drawing. Search, at the top of the menu, finds one by name or by kind ("sync", "voice", "8-bit"). The arrows go to the next one. The sub has one button per shape |
| WT Pos, or frame | WT Pos, the large knob under the wave. A table is a row of up to 64 shapes: the drawing shows them one behind the other, the first in front, and the bright one is playing. The knob gives its number. It is dimmed when the table has a single shape |
| Add a reverb, a distortion, a compressor... | FX page: click an empty slot, then pick a category and an effect, or type its name in Search |
| Hyper, dimension | Widener |
| Distortion with a filter before or after | Pre Filter and Post Filter: left for a low pass, right for a high pass |
| OTT, multiband compression | Compressor, Multiband, then turn Upward up |
| FM from sub, FM from B, PD, AM, RM | Warp menu, then FM, then From Sub, From Osc B... Each warp has its own source |
| Bend + / -, Asym + / -, Sync | Warp menu, Bend or Sync |
| 6 dB low pass with resonance | Filter type, Ladder, Ladder 6 |
| Send A, B, C, N or S into a filter | The letters beside the filter curve |
| Mono, legato, portamento | Bottom right |
| Shape an envelope by hand | Drag its points: attack, hold, decay and sustain, release. The small points bend the slopes, Alt-drag on the top point sets Hold, a double-click resets a point |
| LFO in envelope mode, BPM, rise | LFO mode Envelope, BPM switch, Rise |

Two synths never sound exactly the same with the same numbers: copy the settings, then finish by ear.

## Using it

- Window size: the percentage button at the top gives seven sizes, from 50 to 200 %. The size is kept for this Mac, and the window opens smaller if the screen needs it.
- Drag a source (Env, LFO, M1 to M8, or the chips next to the keyboard) onto any knob. While you drag, the controls that can take it light up in orange. An orange ring of filings then shows how far it reaches.
- Drag the small orange dot of a modulated knob up or down to change the depth, or Alt-drag the knob. Right-click it to bypass, invert the range or remove a link.
- LFO: double-click to add or remove a point, drag a line to bend it, hold Shift to leave the grid.
- Sounds: choose an engine at the top of an oscillator, then a factory sound, or drop a WAV, AIFF, FLAC or SFZ file on it. The left half loads it as a sound, the right half turns it into a wavetable. Drag the markers to set start, end and loop.
- Slices play from C2 upwards, one per key.
- Filter button (Spectral): click to add a point, double-click to remove it. The curve filters the sound from 20 Hz to 20 kHz.
- FX: click an empty slot to add an effect, or the name of an effect to change it. The menu is sorted by category and has a Search. Main rack and Bus racks switch between the racks. Drag its dots onto another slot to change the order, click them to duplicate or move it, and use the cross to remove it. After a splitter, each effect can work on one band only.
- Play: choose Keys, Arp or Clip. Both banks have 12 slots; right-click a slot to copy, paste or clear it.
- Arp: hold a chord. Drag across a lane to draw velocities, lengths, chances, shifts and repeats. The Key lane plays one held note instead of the shape.
- Clip: a key launches the clip and transposes it, C3 plays it as written. Follow song plays it with the host instead. Drop a MIDI file on the roll, or press Record and play.
- Wavetable editor: the pen next to a table. Draw a cycle, set its harmonics or type a formula, then choose how frames blend. The drawn table is stored in the project and in presets.
- Save keeps the current sound in `~/Library/Audio/Presets/dAwb/Limaille`, one file per preset.
- Browser: click the preset name. Search, tags and categories narrow the list, one click loads a sound, the up and down keys go through it, Esc closes. Favorites, ratings, tags and notes work on factory presets and on yours; they live in `Marks.xml` next to your presets. The arrows beside the name follow the current filters.
- The keyboard at the bottom plays with the mouse and shows the notes received. Computer keys are left to the host, so Musical Typing in Logic Pro plays each note once.
- Undo and redo cover knobs, links, drawings, patterns, tables and preset changes, 100 steps back (Cmd-Z and Shift-Cmd-Z when the host lets them through). Automation from the host is not recorded as a step.
- MPE (Global page): choose the main channel your controller uses, usually 1, and the same note bend range as the controller, usually 48. Pitch Bend and Aftertouch then follow each note, and the Slide source reads CC 74.
- Oscillator oversampling (Global page): 2x or 4x cleans up strong warps on high notes. Off by default. Both settings stay as you set them when you change preset.

## Controls

| Page | What is there |
|---|---|
| Osc | 3 oscillators, each Wavetable (49 tables: Basic, Analog, FM, Digital, Vocal, 8-Bit, Kick and Zap), Sample, Multisample, Granular (up to 256 grains) or Spectral; 2 warps out of 15, 1 to 16 unison voices, sub, noise, 2 filters out of 26 types |
| Mix | level, pan, width and route of every source; sends of the filters and of the direct sound to the main rack and the two buses |
| FX | main rack of 8 slots, two bus racks of 4: reverb, convolver, delay, distortion, compressor (single band or multiband), chorus, flanger, phaser, EQ, filter, frequency shifter, widener, utility, and three splitters |
| Matrix | 32 links: source, amount, target, second source, curve, bypass, bipolar |
| Play | arpeggiator, clips with piano roll and macro lanes, key and scale, transpose, key and velocity range of each oscillator |
| Global | poly, mono or legato, portamento, bend range, drift, filters in series, MPE, oscillator oversampling |
| Always visible | 4 envelopes (Env 1 is the volume), 10 LFOs, 8 macros, keyboard |

## Formulas

`x` is the position in the cycle (0 to 1), `t` the position in the table (0 to 1). Example: `sine(x) + 0.3*t*sine(3*x)`. The Ideas menu has others to start from.

## Architecture

`Engine.h` does not depend on JUCE. Voices render in chunks of 32 samples, unison in groups of 4 lanes. `Spec.h` is the only list of parameters: the engine, the host, the matrix and the presets all read it. Local lists in it only grow at the end, because their position is the saved address of a modulation target.

`Effects.h` holds the effects and racks, `FxSpec.h` their knobs, modes and ranges. A slot has eight generic knobs whose meaning depends on the effect in it, so moving an effect moves its values and its modulation links. Memory and impulse responses are made outside the audio thread. An effect that is off is not computed.

`Material.h` prepares recordings (octave versions, attacks, spectral analysis), `Sampled.h` plays them, `Factory.h` computes the factory sounds. `Import.cpp` reads files on a background thread; the audio thread only follows a pointer, and an old sound is freed once the engine has moved on. Presets and projects store the path of a file, not its content.

`Score.h` describes patterns and clips and their text form, `Player.h` turns keys and the host clock into notes between the keyboard and the voices. It remembers every note it starts, so a stop, a loop or a tempo change always releases it. `Sketch.h` and `Formula.h` make the drawn tables.

`Oversample.h` holds the half-band filters. Only wavetables and the sub run faster; recordings and noise keep the normal rate. `History.h` stores what each gesture changed, before and after. `Catalog.h` joins the factory list, the user files and their marks; two open copies of the plugin can write to the same marks. `Names.h` maps the preset names used before 0.7 to the current ones.

The plugin's name and codes are set once, in `CMakeLists.txt`.

Limits: modulation of an effect follows the last note played. The distortion delays its band by 48 samples. Spectral uses at most 4 unison voices and the first 30 seconds; other engines load up to 5 minutes. Recordings accept the Wavefold, FM, PD, AM and RM warps, Spectral only Wavefold, AM and RM. Of SFZ, zones, tuning, volume, pan, loops, round robin and random are read; its envelopes, filters and release samples are not.

A missing file keeps its reference and plays silence. It is also searched next to the preset and in `~/Library/Audio/Presets/dAwb/Limaille/Samples`; click its name to locate it.

With MPE on, the arpeggiator and clips play without per-note expression. The MPE setup messages some controllers send are ignored: set the main channel and range by hand.

## License

AGPLv3, see [LICENSE.md](../../../LICENSE.md), except the piano recordings in `assets/piano`, under CC BY 3.0. Built with [JUCE](https://juce.com).
