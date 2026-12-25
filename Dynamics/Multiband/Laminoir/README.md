# Laminoir

Three-band upward and downward compressor in the spirit of "OTT": what is too loud gets pushed down, what is too quiet gets pulled up. Zero latency.

| Control | What it does |
|---|---|
| Depth | amount of the whole effect, from 0 (dynamics untouched) to 100 % |
| Time | reaction speed: below 100 % snappier, above smoother |
| Input / Output | gain before and after processing |
| Crossovers | the two band splits: drag them on the spectrum, or double-click the frequency to type it (low/mid 40 to 600 Hz, mid/high 1 to 12 kHz) |
| Solo | per band, to hear it alone; not saved with the project |
| Upward | per band, amount of upward compression (quiet parts) |
| Downward | per band, amount of downward compression (loud parts) |
| Gain | per band, level after processing |
| Floor / Ceiling | the two level markers of each band, drag them; double-click to reset |

On the spectrum, the filled area is the output, the grey line the input, and the colored curve the gain applied right now (above 0 dB the band is being lifted). In each band card, the segments show the band's input level and the white line its level after compression. At the bottom, input and output peaks.

The percentage button at the top sets the window size: seven sizes, from 50 to 200 %. The size is kept for this Mac, and the window opens smaller if the screen needs it.

## Presets

The menu at the top offers settings grouped by use, defined in `source/Presets.h`. To save your own, use your host's preset menu.

## Code

`PressEngine.h` the audio processing (no JUCE), `Spectrum.h` the spectrum analysis, `Presets.h` the presets, `Processor` the host glue, `Editor` the interface, in the shared style of `shared/ui/Style.h`.
