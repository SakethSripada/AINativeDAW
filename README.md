# SpritzDAW

A desktop digital audio workstation for making beats, songs, remixes and mashups. It has a
timeline, a step sequencer, a piano roll and a mixer, its own synths, samplers and effects,
and plays VST3, Audio Unit and CLAP plugins.

Everything it can do is also a command, so scripts and [AI agents](docs/agents.md) can work
on the open song. What they change is in the same history as your own edits.

**Status:** early development. You can make a beat in the application or through commands,
record into it, mix it with the built-in devices or your own plugins, save it and export it.
There are no releases, so it has to be built from source.

It is built on [JUCE](https://github.com/juce-framework/JUCE) and
[Tracktion Engine](https://github.com/Tracktion/tracktion_engine).

See [docs/architecture.md](docs/architecture.md) for how it fits together,
[docs/devices.md](docs/devices.md) for the instruments and effects,
[docs/plugins.md](docs/plugins.md) for plugins of others, and
[docs/roadmap.md](docs/roadmap.md) for what is planned. Recorded instruments need
[sound packs](docs/sounds.md), which are not in this repository.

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
