# Contributing

Read [docs/architecture.md](docs/architecture.md) first.

## Layout

| Directory | Contents | May depend on |
|---|---|---|
| `src/dsp` | Instruments, effects and the DSP toolkit, in plain C++20 | pffft, behind `spectral/Fft.h` |
| `src/sampled` | The instrument that plays recorded sounds, and sound packs | dsp, sfizz |
| `src/modulation` | LFOs, macros and the like that move any setting | devices |
| `src/base`, `src/notation` | Error type; the text form of notes and time | nothing |
| `src/platform` | JUCE and Tracktion Engine, compiled once | |
| `src/model` | Projects: what this application adds to Tracktion's edit | platform, notation, dsp |
| `src/audio` | Audio files: beats, tempo, key, and stretching them | model, dsp |
| `src/devices` | Hosts the DSP library's instruments and effects in the engine | dsp, sampled, model |
| `src/modulation` | LFOs, envelopes, followers and macros that move other settings | model, devices |
| `src/library` | Presets, and the index of the user's sounds | devices, modulation |
| `src/plugins` | Third-party plugins: finding, examining, loading, their parameters and presets; hosts CLAP | model |
| `src/commands` | Every way of reading or changing a project | model, audio, devices, modulation, library, engine, plugins |
| `src/ai` | Proposals: changes that wait for the user's decision | commands |
| `src/mcp` | The server for AI agents and `daw-mcp`. `src/mcp/protocol` uses no JUCE | ai |
| `src/engine` | Engine setup, playback hooks and rendering | model, audio, devices, modulation, plugins |
| `src/host` | `daw-headless`, a project without a window for agents and tests | mcp, engine |
| `src/ui` | The interface: theme, controls, and a folder for each view | commands, engine, JUCE |
| `src/app` | The program: windows, files, settings | ui |
| `tests` | Mirrors `src` | |

## Rules

**One way to change a project.** Every change goes through a command. The interface,
scripts and AI agents call the same ones. If something can only be done with the mouse,
it isn't finished.

**The audio thread** never allocates, locks, waits, does file IO or logs. The model
belongs to the message thread.

**Fix causes.** When something misbehaves, find out why before changing code. A
workaround needs a comment saying what it works around and what would let it go.

**Test behavior.** Assert on rendered audio, note times and project state rather than on
calls. A bug fix comes with a test that fails without it.

**Keep files focused.** A file much beyond 500 lines usually holds more than one idea.

**Comments** explain why, or a constraint the code can't show. Don't restate the code.

**Third-party code** must be under a permissive license (MIT, BSD, ISC, Apache, Boost,
public domain). GPL projects may be studied for ideas, but don't copy from them or keep
one open while writing the same feature.

## Style

Four spaces, braces on their own line, a space before call parentheses: `foo (bar)`.
Types are `PascalCase`; functions and variables are `camelCase`. Names are written out.

**Spelling** is American everywhere: texts, comments, names in code, files and docs.
`python3 tools/spelling/american.py` changes what isn't, and the test `american_spelling` fails if
something is left. The words are in `tools/spelling/american.txt`. A name that JUCE or the engine chose
goes under `[theirs]` there; a word the test asks about goes under `[words]`, or under `[american]` if it
is fine. Where code has to name an old spelling itself, it writes `formerly ("...")`, which the script
leaves alone.

Commit messages have an imperative subject under 72 characters and a body that says why.

## Working on plugin hosting

`daw_plugin_check` puts plugins that are installed on your machine through what a song asks of them:

```bash
build/tests/daw_plugin_check --scan
build/tests/daw_plugin_check 'Surge XT' --window
```

The tests use only the two small plugins in `tests/plugins`. Never add plugins of others to the repository.

## Working on instruments and effects

The DSP library builds on its own in a few seconds:

```bash
cmake -S . -B build-dsp -G Ninja -DDAW_DSP_ONLY=ON
ninja -C build-dsp daw_dsp_tests && build-dsp/tests/dsp/daw_dsp_tests
```

`src/dsp/Processor.h` is the contract. Each device has its own folder in
`src/dsp/devices` and a test file in `tests/dsp` that calls `checkCommon` and then tests
its sound against numbers.
