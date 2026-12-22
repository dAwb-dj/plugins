# Limaille

A hybrid synthesizer built around wavetables. Version 0.1 is the playable core: oscillators, filters, modulation. Every wavetable is computed by formula in `source/Tables.h` and every preset was made for this plugin.

## Using it

- Drag a source (Env, LFO, M1 to M8, or the chips next to the keyboard) onto any knob. An orange ring of filings shows how far it reaches.
- Alt-drag a modulated knob to change the depth. Right-click it to bypass, invert the range or remove a link.
- LFO: double-click to add or remove a point, drag a line to bend it, hold Shift to leave the grid.

## Controls

| Page | What is there |
|---|---|
| Osc | 3 wavetable oscillators (16 tables, 2 warps each, 1 to 16 unison voices), sub, noise, 2 filters |
| Mix | level, pan, width and route of every source; level, mix and drive of the filters |
| Matrix | 32 links: source, amount, target, second source, curve, bypass, bipolar |
| Global | poly, mono or legato, glide, bend range, drift, filters in series |
| Always visible | 4 envelopes (Env 1 is the volume), 10 LFOs, 8 macros, keyboard |

## Architecture

`Engine.h` does not depend on JUCE. Voices render in chunks of 32 samples, unison in groups of 4 lanes. `Spec.h` is the only list of parameters: the engine, the host, the matrix and the presets all read it. Local lists in it only grow at the end, because their position is the saved address of a modulation target.

Next steps have a place: a new sound source goes beside `WavetableOscillator` in `Voice::sources`; effects and buses go after the voice sum in `Engine::render`, with an `FX` tab in `Editor::pageNames`. The plugin's name and codes are set once, in `CMakeLists.txt`.

Not there yet: effects, buses, sample, granular and spectral sources, arpeggiator, clips, wavetable editor and import, user preset files, MPE, oversampling.
