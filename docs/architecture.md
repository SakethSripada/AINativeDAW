# Architecture

A desktop DAW in C++20 in which the interface, scripts and AI agents all drive the project
through the same commands. [Tracktion Engine](https://github.com/Tracktion/tracktion_engine)
provides playback, mixing, recording, tempo, plugin hosting and rendering, on top of
[JUCE](https://juce.com). This project adds the pattern model, the command layer, the
instruments and effects, and the interface.

```
  interface      scripts      agents (MCP)
       \            |            /
                commands               one registry, one undo history
                    |
              model, devices           patterns, clips, refs; built-in instruments and effects
                    |
        Tracktion Engine and JUCE      playback graph, plugins, audio devices
                    |
                   dsp                 signal processing, no dependencies
```

## Commands

`src/commands` is the only way to change a project.

- A **command** is a struct declared once with its arguments, documentation and a working
  example (`TrackCommands.h`). A **property** is a value on an object, such as `t3.vol`.
  Both are listed in the `Registry`. Script parsing, error messages, help and tests are
  generated from it.
- A **session** runs commands. Each script or interface action is one transaction: it
  becomes one named undo step and one revision, or it leaves no trace. The session records
  what changed and who changed it, so an agent can ask what happened since it last looked
  and can't overwrite the user's newer edits unnoticed.
- The interface calls commands with typed arguments through `Session::perform`. Agents send
  a script, a short text with one call or assignment per line:

  ```
  k = track.add('Kick')
  k.vol = -4dB
  c = clip.add(k, at=1, len=8bar, notes='1 2.75 | 1 2.5')
  ```

- A drag in the interface is a **gesture**: `beginGesture`, any number of `updateGesture`
  and then `commitGesture` or `cancelGesture`. Each update starts again from the state
  before the drag, so views show it live and it ends as one undo step or as nothing.
- `read` answers questions about the project as compact text rather than JSON. A
  sixteen-step hi-hat costs an agent a few tokens instead of several hundred.

To add a feature, add its command or property first. The tests in
`tests/commands/session_test.cpp` then run its example, undo it and redo it without further
work.

## Model

A project is a Tracktion `Edit`. Its state is one `ValueTree`, which is also what is saved.

- **Refs** (`t3`, `pat2`, `c14`, `d7`) are permanent short names. They are stored in the
  project and never reused.
- A **pattern** belongs to a track, or to a group, where it holds notes for every track
  inside. This is how drums are written across several channels.
- Every note **clip** places a pattern on the timeline. It is an empty Tracktion clip on
  each track involved. The engine's playback hook (`EngineHost.cpp`) fetches the notes from
  the pattern when playback is built, so editing a pattern changes all its clips and nothing
  is copied.
- A **section** (`s2`) names a part of the song, from its start to the start of the next one.
  Copying, moving or deleting a section takes the clips and automation inside it along.
- Times in notes and patterns are whole ticks, 3840 to a beat.

Tracktion's parameter setters bypass undo, so commands set parameters through
`setParameter` in `Transaction.h`.

## Interface

Views read a `Scene`, a plain copy of the project that is brought up to date from what each
step changed, and share one selection. A timeline or an editor is one component that paints
itself and finds what is under the pointer from its layout; there are no components for
clips or notes. One `FrameClock` in each window moves playheads and meters.

A built-in device can have a view of its own, a `DeviceView` that `CreateDeviceView.cpp`
knows; without one it gets a list of its parameters. Drawings read what the audio thread
publishes through the device's meters and `AudioTap`, only while they are showing. The engine
owns the windows of plugins (`PluginWindow.h`) and closes them before it deletes the plugin.

`theme/Theme.h` holds colours, sizes and radii, and `theme/Surface.h` the shapes made of them:
raised things to press, sunk things that hold a value, sheets with gutters between them. Views
draw only with these. What is drawn by the hundred is copied from small pictures in a bounded
cache (`ImageCache.h`), and `PixelGrid` keeps lines on whole pixels at 125 and 150 %.

`daw_ui_bench` times painting with 100 tracks and 5000 clips, and `daw_ui_bench shots
<folder>` draws the views and a page with every control to images, neither of which needs a
display. `daw_ui_bench kit` times single shapes.

`Review` shows a proposal by running it on copies of the project and comparing the scenes, so
what is marked is what accepting would do. New tracks appear only in the panel, because the
arrangement has no row for them yet.

To compare by ear, `Comparison` plays a second copy of the project in the same audio callback.
`OutputStage`, the last thing each copy goes through, publishes the position of the one and
corrects the other, fades between them, and matches their loudness. This takes the processing
of both, and a plugin that can only be loaded once can't be heard. Versions with other tempos
can't be compared.

## Threads

| Thread | Does |
|---|---|
| Message | Every read and write of the model, plugin creation, building playback |
| Audio | Processing only: no allocation, locks, file access or model access |
| Workers | Rendering, file decoding, analysis, network. They hand results to the message thread |

A worker may wait for the message thread, so the message thread must never wait for a worker
that uses the engine.

## Instruments and effects

`src/dsp` has no dependency on JUCE or Tracktion. A device implements `Processor.h` and
describes its parameters in one table. `src/devices` holds the catalog and a single adapter,
`DevicePlugin`, that hosts all of them in the engine. The commands, help and saved projects
follow from the table, so a new device needs a line in `Catalog.cpp` and nothing else outside
its folder except, if it wants one, a custom view. The tests that every device must pass are
in `tests/dsp/DeviceTests.h`.

Slides, per-note pan and fine pitch have no standard MIDI form. For the built-in
instruments they travel as controllers that MIDI leaves undefined (`NoteExpression.h`).

## Recording

`src/library` finds sounds and presets. `SoundLibrary` reads the user's folders on a worker and
keeps an index of names, types, tempos and keys, which the browser and agents search in memory.
Sounds are heard through `SoundPlayer`, which is apart from the project's playback.

`src/recording` connects keyboards and audio inputs to tracks and records them. The engine
does the recording but would also add clips of its own to the project. The recorder takes
those back out, keeps the notes and files, and adds them through a session like any other
change, as one undo step. That also happens when a recording ends by itself, for example
because the sound card was unplugged. Recorded files are never deleted.

## Third-party plugins

`src/plugins` finds plugins, runs the scan in a second process, and translates between a
parameter's position and the text the plugin shows for it. Commands use that text, as in
`d1.cutoff = 800Hz`. Many plugins read text wrongly, so a value is only accepted if the
plugin then displays what was asked for. If it doesn't, the position is found by searching.

A plugin that is missing or fails to load keeps its place and its settings in the project.

## Project files

A project is Tracktion's edit written as XML, with a format version. Paths are absolute in
memory and relative in the file when they point inside the project's folder, so the folder
can be moved. The file is written beside the old one and then swapped with it. The version
before goes to `Backups` beside the project: the newest five, and the newest of each of five
more days.

Unsaved work is copied once a minute to `Recovery` beside the application's settings, never over
the project. The copy is taken on the message thread (about 8 ms for 100 tracks and 2,000 clips)
and written on a worker. It goes when the project is saved or closed; one that is left behind is
offered at the next start, and deleted after 30 days. Each running program locks a folder of its
own in there, so a second one doesn't offer the work of the first.

Exports render a copy of the project, so playback and editing continue. A file for a track is
rendered with the groups it is in and everything that feeds it through sends and sidechains,
silenced (`src/engine/StemTracks.h`), so without devices on the master and in groups that react
to level, the files add up to the mix. Files for tracks leave the master's devices out.

## Dependencies

| Library | Licence | Use |
|---|---|---|
| JUCE | AGPLv3 or commercial | Windows, drawing, audio devices, plugin formats |
| Tracktion Engine | GPLv3 or commercial | Playback engine |
| pffft | FFTPACK licence (BSD style) | Fourier transforms |
| Signalsmith Stretch (inside Tracktion) | MIT | Time stretching |
| Asio | BSL-1.0 | Local sockets and named pipes for agents |
| nlohmann/json | MIT | The agent protocol |
| IBM Plex Sans | OFL 1.1 | Interface font |
| Lucide | ISC, some icons MIT | Interface icons |
| Catch2 | BSL-1.0 | Tests |

JUCE and Tracktion are pinned to a commit in `cmake/Dependencies.cmake`, because Tracktion
follows JUCE's development branch. Changes we need inside Tracktion are in
`cmake/patches/tracktion.patch`, which is applied when you configure. Keep them few, mark each
with "DAW:" and say why.
