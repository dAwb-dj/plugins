# Vernis

A complete mastering chain for the stereo bus, in this order: EQ, glue (bus compressor), tube EQ, stereo image, clipper, true-peak limiter. It measures loudness in LUFS and brings the track to a target.

## Using it in Logic

1. Insert Vernis last on the **Stereo Out** channel strip, and remove other compressors and limiters from it. Logic's "Master" strip does not accept effects.
2. Pick a preset close to the genre: it sets the character and the loudness target.
3. Click **Auto Mode**, then start playback in Logic (a plugin cannot start it itself), ideally on the loudest section. After 20 seconds, the chain is set.
4. Compare with **Original**, then **Reference**, with **Level Match** on.
5. Bounce with normalization off, as 24-bit WAV.

## Auto Mode

Vernis keeps the loudest passages of what it hears, then sets Input, the EQ, the glue threshold, the width, the clipper and Push. Ratio, timings, the tube EQ and the target stay as the preset set them. While playback continues it starts again if a clearly louder section arrives; it steps aside as soon as you touch a control. **Undo Auto Mode** restores your previous settings.

The **Mode** menu at the bottom chooses what Auto aims for, and the color of Vernis. Each mode is measured on released tracks of its style: **Standard** (450 tracks, all genres), **Pop** (2010s pop), **Rap**: Trap, Rage, Drill, R&B (363 tracks), **Electro**: Com / WGM, Mainstage, House, Techno (357 tracks).

- **Loudness**: the target applies to the whole track, so the loud section is placed 1.9 dB above it, the median gap measured on commercial releases. The result is never quieter than the original, never denser than the densest tracks of the mode, and the limiter never works more than 1.5 dB on average: Auto stops short of the target and says so rather than making the limiter pump.
- **Tone and width**: 40 % of the gap to the mode's usual balance (50 % for width), beyond a 0.5 dB margin, 3 dB at most; the low cut stays off. These figures come from `tests/Exam.cpp`, which damages commercial tracks and scores how close Auto brings them back.
- **Tube EQ**: it keeps its texture; the EQ compensates its effect on the balance, which stays the mode's.
- **Reference loaded**: it replaces the mode's profile for tone, width and loudness.

**Loudness Only** sets just Input and Push.

## Controls

| Stage | Controls | What it does |
|---|---|---|
| Input | Input | mix level into the chain; set to -18 LUFS by the assistant, never changed by a preset |
| 1 EQ | Low Cut, Low, Mud, Presence, Air | gentle corrections, with the knobs or by dragging the dots on the curve |
| 2 Glue | Threshold, Ratio, Attack, Release | bus compression; aim for 1 to 3 dB. Lows (< 100 Hz) barely trigger it |
| 3 Tube EQ | Amount, Weight, Dip, Forward, Air, Drive | broad passive-style tube color at constant perceived loudness; drag the dots to set frequencies |
| 4 Stereo | Mono Bass, Mids, Highs, Spread | width; the mono sum is never changed |
| 5 Loudness | Clipper, Push, Ceiling, Release | share of peaks shaved before the limiter, then final level; ceiling at -1 dB true peak |

Drag the target on the LUFS scale. "On Spotify" shows how much Spotify would turn the track down (normalization to -14 LUFS).
Original, Reference and Level Match are for listening only: an offline bounce always contains the master. For a real-time bounce, switch back to Master and turn Level Match off.

The percentage button at the top sets the window size: seven sizes, from 50 to 200 %. The size is kept for this Mac, and the window opens smaller if the screen needs it.

## Why this order

Correct first, so the compressor reacts to a clean sound. Color comes after the compressor, so its boosts do not trigger it. The clipper sits right before the limiter to also shave peaks the color creates. The limiter closes the chain.

The tube EQ curves are inspired by the published behavior of passive tube equalizers; they copy neither a specific unit nor Logic's Vintage Tube EQ.

Latency: about 5 ms, compensated by the host.

## Code

`MasterEngine.h` the audio chain, with `TubeEq.h`, `Limiter.h`, `Oversampling.h`, `Loudness.h` (ITU-R BS.1770) and `Filters.h`, all without JUCE. `Assistant` the loudness-only setup, `Portrait.h` the analysis, `AutoMaster.h` the settings solver and `Autopilot` the Auto Mode listener, `Reference` the comparison track, `Presets.h` the presets, `Processor` the host glue, `Views` and `Editor` the interface.
