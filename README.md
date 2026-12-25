# dAwb Plugins

Free, open-source audio plugins for music production, made in Logic Pro for people who would rather spend their money on music than on plugins.

| Plugin | Version | What it does | Color |
|---|---|---|---|
| [Ressac](Dynamics/Sidechain/Ressac) | 0.3.0 | Rhythmic sidechain ducking, tempo-synced, from a kick or from MIDI | blue |
| [Laminoir](Dynamics/Multiband/Laminoir) | 0.5.0 | Three-band upward/downward compressor in the spirit of OTT | amber |
| [Vernis](Mastering/Chain/Vernis) | 0.9.0 | Mastering chain with Auto Mode, LUFS target and reference matching | emerald |
| [Luette](Vocal/Chain/Luette) | 0.7.0 | Vocal chain: cleanup, de-ess, compression, tone, color, Auto Mode, reverb times at your tempo | pink |
| [Limaille](Synths/Hybrid/Limaille) | 0.9.2 | Hybrid synthesizer: wavetable, sample, granular and spectral, with effects, arpeggiator and clips, early version | steel |

Formats: AU and VST3, macOS 12 or later. Every plugin ships with factory presets grouped by use. The percentage button at the top sets the window size, from 50 to 200 %. The plugins are still pre-1.0: settings may change between versions.

| ![Ressac](docs/screenshots/ressac.png) | ![Laminoir](docs/screenshots/laminoir.png) |
|---|---|
| ![Vernis](docs/screenshots/vernis.png) | ![Luette](docs/screenshots/luette.png) |

## Build

You need Apple's Command Line Tools (`xcode-select --install`) and CMake 3.22 or later (`brew install cmake`).

```bash
git clone https://github.com/dAwb-dj/plugins.git dAwbPlugins
cd dAwbPlugins
scripts/build.sh
scripts/install.sh all
```

`scripts/build.sh` runs the engine tests and builds every plugin. It installs nothing and runs at low priority on half the cores. JUCE 9.0.7 is used from `external/JUCE` if present, otherwise CMake downloads it on the first build.

`scripts/test.sh` runs only the audio engine tests; it needs nothing but the compiler.

`scripts/install.sh Vernis` builds one plugin, installs that one only to `~/Library/Audio/Plug-Ins` and validates it with `auval`. You can name several, or `all`. The copies it replaces are kept in `build/replaced`.

To build a single plugin without installing it: `cmake --build build/cmake --target Vernis_AU` (or `_VST3`).

## Layout

```
Dynamics/Sidechain/Ressac/      rhythmic ducking
Dynamics/Multiband/Laminoir/    multiband compressor
Mastering/Chain/Vernis/         mastering chain
Vocal/Chain/Luette/             vocal chain
Synths/Hybrid/Limaille/         hybrid synthesizer
shared/dsp/                     reusable audio building blocks (no dependencies)
shared/ui/                      shared look (Style.h) and preset menu (Presets.h)
cmake/                          common build settings
scripts/                        build, install, test
```

Each plugin has `source/`, `tests/`, its own `CMakeLists.txt` and a README describing every control. The audio engines (`*Engine.h`) do not depend on JUCE and are tested on their own.

## Design

All plugins share one look, defined in `shared/ui/Style.h`: dark rounded cards, raised knobs with glowing arcs, segmented meters at the bottom, and a title bar with the plugin's emblem, name, version and role. Each plugin has its own dominant color through its `Theme`.

## Contributing

Issues and pull requests are welcome: see [CONTRIBUTING.md](CONTRIBUTING.md).

## License

[GNU AGPLv3](LICENSE.md). The plugins are built with [JUCE](https://juce.com), used under its AGPLv3 license. Any modified version you distribute must also be released under the AGPLv3 with its source code.

The piano recordings of Limaille are derived from Salamander Grand Piano by Alexander Holm and stay under [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/): see [credits and changes](Synths/Hybrid/Limaille/assets/piano/LICENSES.md).
