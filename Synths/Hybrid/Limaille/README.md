# Limaille

A hybrid synthesizer built around wavetables. Every wavetable and impulse response is computed by formula, and the 44 presets were made for this plugin.

## Using it

- Drag a source (Env, LFO, M1 to M8, or the chips next to the keyboard) onto any knob. An orange ring of filings shows how far it reaches.
- Alt-drag a modulated knob to change the depth. Right-click it to bypass, invert the range or remove a link.
- LFO: double-click to add or remove a point, drag a line to bend it, hold Shift to leave the grid.
- FX: pick an effect in an empty slot. Drag its dots onto another slot to change the order, click them to duplicate, move or remove it. After a splitter, each effect can work on one band only.
- Save keeps the current sound in `~/Library/Audio/Presets/dAwb/Limaille`, one file per preset. Click the preset name to load it back.

## Controls

| Page | What is there |
|---|---|
| Osc | 3 wavetable oscillators (16 tables, 2 warps each, 1 to 16 unison voices), sub, noise, 2 filters |
| Mix | level, pan, width and route of every source; sends of the filters and of the direct sound to the main rack and the two buses |
| FX | main rack of 8 slots, two bus racks of 4: reverb, convolver, delay, distortion, compressor (one or three bands), chorus, flanger, phaser, EQ, filter, frequency shifter, widener, utility, and three splitters |
| Matrix | 32 links: source, amount, target, second source, curve, bypass, bipolar |
| Global | poly, mono or legato, glide, bend range, drift, filters in series |
| Always visible | 4 envelopes (Env 1 is the volume), 10 LFOs, 8 macros, keyboard |

## Architecture

`Engine.h` does not depend on JUCE. Voices render in chunks of 32 samples, unison in groups of 4 lanes. `Spec.h` is the only list of parameters: the engine, the host, the matrix and the presets all read it. Local lists in it only grow at the end, because their position is the saved address of a modulation target.

`Effects.h` holds the effects and racks, `FxSpec.h` their knobs, modes and ranges. A slot has eight generic knobs whose meaning depends on the effect in it, so moving an effect moves its values and its modulation links. Memory and impulse responses are made outside the audio thread. An effect that is off is not computed.

A new sound source goes beside `WavetableOscillator` in `Voice::sources`. The plugin's name and codes are set once, in `CMakeLists.txt`.

Limits: modulation of an effect follows the last note played. The distortion delays its band by 48 samples.

Not there yet: sample, granular and spectral sources, arpeggiator, clips, wavetable editor and import, MPE, oversampled oscillators.
