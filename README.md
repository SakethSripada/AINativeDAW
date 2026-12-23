# AINativeDAW

A desktop digital audio workstation in which every operation is available to both
the person using it and an AI agent, through the same command layer.

**Status:** early development. The engine host and the pattern model work and are
tested. There is no usable application yet.

It is built on [JUCE](https://github.com/juce-framework/JUCE) and
[Tracktion Engine](https://github.com/Tracktion/tracktion_engine).

## Building

Requires CMake 3.28, Ninja and a C++20 compiler. Dependencies are downloaded at
pinned commits when you configure.

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

On Debian or Ubuntu, install these first:

```bash
sudo apt install build-essential cmake ninja-build libasound2-dev libjack-jackd2-dev \
  libfreetype-dev libfontconfig1-dev libgl1-mesa-dev libx11-dev libxcomposite-dev \
  libxcursor-dev libxext-dev libxi-dev libxinerama-dev libxrandr-dev libxrender-dev
```
