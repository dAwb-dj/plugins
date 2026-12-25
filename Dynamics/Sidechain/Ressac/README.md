# Ressac

Rhythmic volume ducking: carves the signal on every beat or every kick, without a compressor.

| Control | What it does |
|---|---|
| Trigger | Sync (song tempo), Audio (sidechain input) or MIDI (the "Ressac MIDI" variant) |
| Curve | 16 recovery shapes |
| Rate | 1/1 to 1/16, with triplets and dotted values |
| Length | how much of each cycle the curve takes; also by dragging sideways on the waveform |
| Offset | moves the dip earlier or later (Sync mode) |
| Attack | how long the fall into each dip takes; longer is softer, raise it if you hear a click |
| Mix | depth of the dip; also by dragging up or down on the waveform |
| Lows only / Cutoff | only ducks below the chosen frequency |
| Threshold | kick level that triggers the dip (Audio mode) |

Offset, Lows only, Cutoff and Threshold sit behind the **Settings** button.

The percentage button at the top sets the window size: seven sizes, from 50 to 200 %. The size is kept for this Mac, and the window opens smaller if the screen needs it.

## Presets

The menu at the top lists the factory presets, grouped by use; the arrows step through them. They live in `source/Presets.h`. To save your own, use your host's preset menu.

## In Logic Pro

- **Ressac**: audio insert, on any track. In Audio mode, pick the kick track in the Side Chain menu at the top of the plugin window.
- **Ressac MIDI**: on a software instrument track, under AU MIDI-controlled Effects. Choose the audio to process in the Side Chain menu.

In Sync mode, ducking only happens while the transport is playing.

## Code

`Curves.h` the shapes, `DuckEngine.h` the audio processing (no JUCE), `Processor` the host glue, `Editor` the interface.
