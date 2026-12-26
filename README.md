<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/logo-dark.svg">
  <img src="docs/images/logo-light.svg" alt="Spritz" height="56">
</picture>

A desktop studio for making beats, songs, remixes and mashups.

[![The mixer under the demo song](docs/images/window.png)](https://sakethsripada.github.io/SpritzDAW/)

**[Hear the instruments, tap in a beat and take the demo song apart](https://sakethsripada.github.io/SpritzDAW/)**

- **Write**: a timeline, a step sequencer and a piano roll with scales, swing and grooves
- **Play**: wavetable and FM synths, an 808, drum kits, a sampler and a slicer, and an electric piano, organ, mallets and
  strings that are modeled instead of recorded
- **Record**: audio and MIDI in takes, with warping, pitch correction and slicing afterward
- **Mix**: groups, sends, sidechains and automation, with equalizers, compressors, delays and reverbs that show what they do
- **Plugins**: VST3, CLAP, Audio Units and LV2
- **Connect**: ASIO and WASAPI on Windows, Core Audio on a Mac, ALSA and JACK on Linux
- **Export**: WAV, AIFF, FLAC or MP3, as a mix or a file per track, at the loudness you ask for

Everything it can do is also a command, so scripts and [AI agents](docs/agents.md) can work on the open song. What they
change is in the same history as your own edits.

**Status:** early builds are out for Mac, Windows and Linux. [Download the preview](https://github.com/SakethSripada/SpritzDAW/releases/tag/preview-1).
They aren't signed yet, so your system asks before opening them the first time. The full signed version is coming soon.

## Building

On a Mac, this builds the program and puts it into the Applications folder. It names what
has to be installed first. The first build takes a while; later ones only redo what changed.

```bash
tools/mac/build.sh
```

Everywhere else, or to work on it:

Requires CMake 3.28, Ninja and a C++20 compiler. Dependencies are downloaded at
pinned commits when you configure.

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

`-DDAW_SOUND_ARCHIVE=<file>` puts the [sound packs](docs/sounds.md) into the program.
`DAW_MAC_PAINT_PARTS` (on) paints each changed part of a macOS window by itself; turn it off to compare.

The program is `build/src/app/SpritzDAW_artefacts/Release/SpritzDAW`, or in the folder of
the build type you chose.

On Debian or Ubuntu, install these first:

```bash
sudo apt install build-essential cmake ninja-build libasound2-dev libjack-jackd2-dev \
  libfreetype-dev libfontconfig1-dev libgl1-mesa-dev libx11-dev libxcomposite-dev \
  libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev libxrender-dev
```

## Documentation

- [Instruments and effects](docs/devices.md)
- [Plugins](docs/plugins.md)
- [Recorded instruments](docs/sounds.md), which need sound packs that aren't in this repository
- [Working with AI agents](docs/agents.md)
- [Architecture](docs/architecture.md)
- [Roadmap](docs/roadmap.md)
- [Releasing](docs/releasing.md)
- [Contributing](CONTRIBUTING.md)

## License

[AGPL-3.0](LICENSE). Built on [JUCE](https://github.com/juce-framework/JUCE) and [Tracktion Engine](https://github.com/Tracktion/tracktion_engine).

Playing out? [Spritz DJ](https://github.com/SakethSripada/SpritzDJ) is the DJ software from the same workshop.
