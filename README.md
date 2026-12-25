# FH ShuffleFX

A slot machine for effects: pull the lever and one to eight reels land on a colourful, good-sounding effect chain - chain recipes per style, a listening check on every shuffle, colour modules (grain, tone, lo-fi, motion) next to time, gate, filter, drive, delay and reverb, all editable.

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/Z6C22C3YPM)

![FH ShuffleFX](docs/screenshot.png)

Part of [Faderhaus](https://github.com/Faderhaus-vst), the free open-source plugin suite for Windows. The easiest way to install it is the Faderhaus app.

## Build

Requirements: Windows 10/11, Visual Studio 2022 (Desktop development with C++), CMake 3.22 or newer, Git.

```
git clone --recursive https://github.com/Faderhaus-vst/fh-shufflefx.git
cd fh-shufflefx
cmake -S . -B build -A x64
cmake --build build --config Release
```

The `--recursive` matters: JUCE and the other libraries come in as git submodules (JUCE and Catch2 are fetched by CMake instead). The built files land under `build\..._artefacts\Release\`.

## License

FH ShuffleFX is licensed under the [GNU Affero General Public License v3.0](LICENSE).

Third-party code:

- [JUCE](https://github.com/juce-framework/JUCE) (AGPLv3 / commercial dual licence), fetched by CMake at configure time. JUCE bundles the Steinberg VST3 SDK (MIT).
- [Catch2](https://github.com/catchorg/Catch2) (BSL-1.0), fetched by CMake for the tests.

## Contributing

Issues welcome; this repo is maintained by the owner, pull requests may not be merged.
