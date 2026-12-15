# Contributing

Thanks for wanting to make these plugins better. Everything happens on GitHub.

## Report a problem or suggest an idea

Open an [issue](https://github.com/dAwb-dj/plugins/issues). Say which plugin and version (shown next to its name), your host (Logic Pro, Ableton Live…), your macOS version, and what you expected versus what happened. A short audio example or a screenshot helps a lot.

## Propose a change

1. Fork the repository and create a branch.
2. Build and test: `scripts/build.sh` (or `scripts/test.sh` for the audio engines only).
3. Keep the change focused on one plugin or one topic, and describe what it changes and how it sounds.
4. Open a pull request. It is reviewed before being merged; nothing goes in without review.

## Guidelines

- Interface text is in English and uses the shared look of `shared/ui/Style.h`.
- Never change parameter IDs: users' projects and automation depend on them.
- Factory presets live in `source/Presets.h`, grouped by use, with short, explicit names.
- When a change ships, bump `PLUGIN_VERSION` in that plugin's `CMakeLists.txt`.
- Audio engines (`*Engine.h`) stay free of JUCE so they can be tested on their own.

By contributing, you agree that your work is released under the [AGPLv3](LICENSE.md).
