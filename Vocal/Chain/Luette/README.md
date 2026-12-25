# Luette

A complete vocal chain, in this order: cleanup, de-ess, compression, tone, color. Adapts to the voice, the mic and the room in one click.

## Using it in Logic

Suggested order: **Gain**, **Pitch Correction**, **Luette**, then sends to delay and reverb buses.

1. On a mono track, choose **Mono → Stereo** if you use Double.
2. Click **Auto Mode**, then play a sung passage with at least one real pause. It needs about 8 seconds of voice; the pause teaches it the background noise. An AU plugin cannot start Logic's playback itself.
3. Adjust by ear, and dial in the Color section: it is the only one Auto Mode leaves alone.
4. Compare with **Hear Original**, at the same perceived loudness.

To start from a preset instead: pick it, then click **Calibrate Only**, which sets only level, low cut, S frequency, gate and denoise. Presets never change those; they do replace the EQ, compression and de-ess set by Auto Mode.

Listen again if the singer, the mic, the room or the Gain plugin change.

## Reverb Times

Luette adds no reverb or delay: keep them on buses. **Reverb Times**, top right, shows the settings that fit your song's tempo, read from the host (press play once so it knows the tempo and time signature):

| Reverb | Pre-delay | Tail ends on |
|---|---|---|
| Room | 1/128 note | 1 beat |
| Plate | 1/64 note | 2 beats |
| Hall | 1/32 note | 1 bar |
| Huge | 1/16 note | 2 bars |

Decay is the tail minus the pre-delay, so pre-delay plus decay lasts exactly the note and the tail dies on the beat. Delay times: 1/4, dotted 1/8, 1/8, 1/8 triplet, 1/16 and 1/2. Click any value to copy it, then paste it into ChromaVerb, Space Designer or your delay. These are starting points: adjust by ear.

## Controls

| Section | Controls | What it does |
|---|---|---|
| Compression | Amount, Attack | two compressors, a fast one then a slow one; lost level is made up, the dial shows the reduction |
| Tone | Body, Mud, Presence, Highs | knobs or drag the dots; double-click to reset; the yellow dot sets the de-esser and the yellow zone shows what it removes live |
| Cleanup | Low Cut | rumble below the voice |
| | Gate, Range | fades gently between phrases, -15 dB by default, down to -60 dB |
| | Denoise | removes the learned noise, even under the voice; above 80 % the tone can turn metallic |
| | De-ess, S Freq | cuts a band around S and SH sounds without touching the air above |
| Color | Warmth | harmonics on the body of the voice only, same amount at any level; Tube, Tape and Console give about the same amount for the same setting (about 1.5 % at full) |
| | Impact | three bands, compressed from above and lifted from below: dense and upfront |
| | Brightness, Air | lift the top when it is weak, spare the S sounds, add no harmonics |
| | Double | a detuned copy on each side |
| Bottom | Input, Output | the vocal should come in between the two markers (about -18 LUFS) |

The percentage button at the top sets the window size: seven sizes, from 50 to 200 %. The size is kept for this Mac, and the window opens smaller if the screen needs it.

The gear in the Cleanup and Compression headers opens advanced settings, over the card's display:

| Gear | Controls | What it does |
|---|---|---|
| Cleanup | Lookahead | the gate hears ahead and is already open when a soft syllable starts (3 ms by default) |
| | Attack, Hold, Release, Hysteresis | how fast it opens, how long it waits, how slowly it fades, how far below the threshold it closes |
| | Listen De-ess, Listen Denoise | hear only what they remove; ignored in an offline bounce |
| Compression | Peak Release | how fast the peak stage lets go |
| | Parallel | Vintage only: share of compressed sound blended with the dry vocal |
| | Ceiling | maximum output level of the final limiter |

Presets never change Input, Output, gate (and its advanced settings), denoise, low cut, S frequency or Ceiling.
Color is never applied while the gate is closed, so it does not lift noise.
Output never goes above the Ceiling (-1 dB by default): a look-ahead limiter lowers the gain before peaks instead of clipping them.
Hear Original is for listening only: an offline bounce always contains the processed vocal.

Latency: about 6 ms without denoise (3 ms of which is the gate's lookahead), 27 ms with it, compensated by the host. To record through it, set Denoise to 0.

## Code

`VoiceEngine.h` the audio chain; `Denoiser.h`, `Dynamics.h`, `Shine.h` and `Twin.h` its building blocks; `VoiceAnalysis.h` the voice and noise analysis; all without JUCE. `Assistant` the calibration, `Presets.h` the presets, `Processor` the host glue, `Views` and `Editor` the interface.

`tests/Snapshot.cpp` runs phrases through every preset: `say -o voice.aiff "…"`, then `LuetteSnapshot image.png voice.aiff`.
