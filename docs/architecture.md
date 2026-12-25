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
        model, devices, modulation     patterns, clips, refs; built-in instruments and effects; LFOs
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
- A drag that needs several commands runs them in one update with `Session::updateGestureWith`.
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

A sound can be tried without a step in the history. `Session::tryOut` makes the change in an open
undo transaction, `keepTrial` turns it into a step, and `cancelTrial` takes it back, with everything
that could be redone still there. A trial may only change its own track and what is on it. If someone
else changes the project meanwhile, the trial becomes a step ("Try ..."), and canceling it sets back
only what it changed (`TrackMemory`), so the other work stays. Conflict checks ignore trials, and saved
files and recovery copies hold the sound from before.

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
- Times in notes and patterns are whole ticks, 3840 to a beat. A beat is a quarter note in every
  meter, so a bar of 6/8 has three.

**Song time.** Tempo and meter can change anywhere in a song, so never take the first of them for all
of it. `notation::BarMap` turns bars into ticks and back; get it from `Project::bars()` or
`Scene::bars()`. `daw::songtime` (`SongTime.h`) has the tempo at a position and turns ticks into
seconds. The engine plays a glide between tempos in steps of a sixteenth, and so does everything else.

**Swing and grooves** (`Feel.h`, `notation::Groove`) say how late and how loud each step plays. A
pattern has the song's unless it has its own, and each track takes as much of it as it is told to.
They are applied when notes are played, so the written notes never change. They start again with the
bar, also in 7/8 or when a groove from 4/4 is used in 3/4.

**Audio clips** that follow the tempo have a beat map (`FileBeats.h`): markers that say which beat is
at which second of the file. The engine reads it as a tempo sequence of the file, through
`EngineBehaviour::getTemposOfFile` from our patch. A clip whose tempo is the only one in the song, at
its own pitch, plays bit for bit.

**Stretching.** `src/dsp/stretch` stretches in one of three ways (`dsp::Material`). Drums play each hit as it
was recorded and stretch only what rings after it. A voice, or anything that plays one note at a time, is cut
and overlapped where its waves fit, and its formants stay when the pitch moves. A song is split into tones and
hits, and each part is stretched in its own way. `detectMaterial` chooses, unless the clip has `stretch`.
`StretchedClips` keeps the results as files beside the application's settings, up to 4 GB, so that a stretched
clip costs no more to play than any other. A file holds the source for some seconds around what is played,
so moving, trimming and looping a clip needs no new one; where the song's tempo changes inside a clip, the
file holds the clip as it is played. Until a file is there, the engine stretches while it plays. Exports wait
for the files. Raise `madeLike` in `StretchedFile.cpp` when the same order should sound different.

**Edges and crossfades.** A clip that begins or ends in the middle of a sound fades for a moment when it is played, unless
the clip beside it goes on there (`audioclips::edgeFades`, asked for by the engine through `EngineBehaviour::getFades` from our
patch). Nothing of that is stored, so it stays right when clips move. A crossfade is stored: two fades as long as the overlap,
marked with `ids::fadesInOver` and `ids::fadesOutOver`, which `crossfade` (`ClipEdits.h`) sets again or takes back whenever clips
are put somewhere with `over=fade`.

**Rendering tracks.** `renderTracks` (`src/engine/TrackRender.h`) renders a copy of the project and listens
before the devices of a track, after them, or after its fader and groups. `track.render`, `clip.bounce` and
`track.frozen` use it. A frozen track (`ids::isFrozen`) has one clip with its sound (`ids::isFreeze`), and what rests is
marked with `ids::restsFrozen`, so that only that is woken again.

Scripts with these commands go through `RenderJobs` (`src/commands/RenderJobs.h`), so that nobody waits for a render.
The script first runs on a copy that collects what has to be recorded (`Renders`),
each with a snapshot of the project at that line; then a thread makes the files; then the script runs on the project
and takes them, as one step. It doesn't if the tracks that were recorded have changed. Without `RenderJobs`, as in
tests, the files are made while the script runs.

**Knobs of controllers** (`ControlLinks.h`, `src/recording/Knobs.h`). Links of a project name an object and a
property. Those for all projects are in `Controllers.txt` beside the settings and name a kind of thing, which is
looked for on the track being worked on. A knob waits until it passes the value, so that nothing jumps.

**Keys and scales.** There is one table of scales and chords, `src/dsp/core/MusicalScale`, for the
model and the devices. `MusicalKey` adds reading, writing and note names.

**MIDI files** (`MidiFiles.h`) carry notes, tempo, meter and names, but no slides, pan or fine tuning.
A glide is written as the sixteenths it is played in.

**The loop.** What playback goes around is kept with the project (`SongLoop.h`): the song, some bars, or
one clip. It isn't part of undo. `Transport` works out the range from clips and bars, keeps it, and does
so again after every step (`refreshLoop`). While a round plays the playhead is never moved: a loop that
lies elsewhere takes over when the round ends. An agent's loop is only borrowed (`borrowLoop`) and ends
with playback. The end of the song is the end of its last clip, rounded up to a bar; a clip that reaches
less than a quarter beat into a bar doesn't count for it.

**Templates.** File > New from template opens a project to start from; nothing asks for one when the
application starts. Those that come with it are scripts of commands in `assets/templates` and are run when they
are chosen (`src/commands/Templates.h`). "Save as template..." keeps a project file in the folder `Templates` beside
the settings. `tests/engine/templates_test.cpp` renders each and checks that every track is heard within two bars
and that the mix is level and below its ceiling.

Help > Open the demo song makes "First Light" from `assets/demo` in the same way. To change it, edit the script
and run `tests/engine/demo_song_test.cpp`, which measures every section: loudness, balance, width and peaks.

**Takes** (`ClipTakes.h`). An audio clip keeps a list of whole recordings, each with its own start, length
and settings, and a window: the part of the song that the clip fills. Choosing a take shows the recording
through that window, so shorter and longer takes don't change each other. A note clip keeps a list of
patterns.

Tracktion's parameter setters bypass undo, so commands set parameters through
`setParameter` in `Transaction.h`.

## Interface

Views read a `Scene`, a plain copy of the project that is brought up to date from what each
step changed, and share one selection. A timeline or an editor is one component that paints
itself and finds what is under the pointer from its layout; there are no components for
clips or notes.

**Motion and the clock.** Every duration stands in one table (`src/ui/support/Motion.h`). Each window
has one `FrameClock`, which moves playheads, meters and everything that glides. The setting Motion is
Full, Reduced or Same as the system. With Reduced everything is in its place one frame later; only
colors still fade.

**Timelines.** The song, piano roll, steps, automation and audio views use one layer
(`src/ui/support/timeline/`). It handles the wheel, touchpad, pinch, gliding, following the playhead,
scrolling at the edges (by the clock, never by mouse events), the adaptive grid, snap places and the
value at the pointer. A new view of time uses this layer and adds no wheel or drag code of its own.
Views rest on whole pixels, except while a zoom glides around the pointer.

**Kept pictures.** `KeptPicture` keeps what a canvas painted, at the resolution of the screen.
Scrolling moves those pixels and paints only the strip that came into view. So `viewMoved()` does not
repaint: whatever changes the content must call `repaint()` for its area. A canvas that uses it is
opaque and draws at whole pixels (`TimeAxis::pixelAt`). Things that stay in place while the content
scrolls, such as the name of a long clip, have to be repainted by the canvas.

**The song view.** `ArrangementLayout` says where every row and clip belongs and is known at once after
an edit. `ClipMotion` only holds the clips that aren't there yet, and `ClipMotion::begin` decides what
moves, comes or goes from the difference of two layouts, so commands, undo and drags look the same. What
was cut stays still. Rows glide inside the layout itself, so a point on a row is found where it is seen.
What a press will do is worked out by the function that does it: `blade::placeIn` gives the line of the
slice tool and the cut, `ArrangementCanvas::stampAt` the outline of the draw tool and the clip.

Names of clips are pictures too, and canvas and grid are only painted where no wide clip lies over them
(`paintGround`): letters and pixels that are covered again cost more than all notes together. A drag of
many clips moves their pictures (`ArrangementCanvas::carry`), and the project hears of the new place when the
pointer rests (`CanvasDrag::rest`) or lets go.

**Automation and hands.** `Curves.h` cuts curves into stretches and joins them again; sections, clips that
take their automation along and `automation.copy` all use it. While Write is on and the song plays,
`ProjectDrag` hands the values of any control to an `AutomationWriter`, which holds the last one from the
playhead on and lets the old curve go on when the control is let go. So a control needs nothing of its own
for it. Faders show `ChannelValues::now`, not the value in the scene, which is where they were set.

Points of a lane have no numbers, so selected ones are known by where they are (`LaneEditor::selectedOn`), and
a drag or key says where they went.

**Clips that overlap** both play. Commands leave it at that unless they are given `over=cut`, which the
interface does for clips that are put somewhere by hand (`settleOver` in `ClipEdits.h`). The layout gives
clips that overlap a share of the row's height each, and those of folded groups a strip, so that nothing
plays unseen. Recordings have rules of their own, see below.

**What is kept of the view.** The grid, what a clip does to others below it, whether automation goes along and which groups are folded are
saved with the project (`SongView.h`), like the loop. They aren't part of undo, and changing them doesn't
make a project unsaved.

**Finding a clip.** `Project::clipsNumbered` looks a clip up in an index that follows the state
(`ClipIndex.h`). Going through all clips for each step of a drag takes far too long in a large song.

**Selected notes.** A `NoteKey` is pattern, channel, start and pitch. Editors take their notes with
`Selection::notesIn (pattern, channel)`, never the whole list.

**Hints.** `Workspace::hints` decides which hint for the first steps shows. Following a hint twice
removes it for good; how often each was followed is kept in the settings. Help > Show hints again
brings them back.

**Actions and shortcuts.** `allActions` (`src/ui/support/Actions.h`) is the only list of what has a menu row or a
key. Menus, tooltips and Help > Keyboard shortcuts (`ShortcutsPanel`) are made from it, so a new action needs
nothing else to be found there. What the mouse does with a thing depends on where and when; each view answers
that for the bar at the bottom (`HintSource`).

**Choosing files.** Everything that asks for a file uses `FileDialog`, which begins in the last folder for songs,
exports or samples (`LastFolders`). `RecentSongs` asks for each file on a thread of its own when its menu opens,
because a network drive can take minutes to say that it is gone.

**Silence.** `silentTracks` (`src/commands/Silence.h`) says for each track why it cannot be heard. The
track list, the hint bar and `read` (`| silent: ...`) use it.

**The audio editor** (`src/ui/audio`) lays the whole file of a clip along the bars of the song. `AudioState` has the
clip, its reading and the way between places on the axis and seconds of the file. A file can begin before the
song does, so the axis counts from `base`. Pins, the markers of `FileBeats`, are dragged in the strip above
the waveform; `AudioDrags.cpp` has one class for each kind of drag.

A built-in device can have a view of its own, a `DeviceView` that `CreateDeviceView.cpp`
knows; without one it gets a list of its parameters. Drawings read what the audio thread
publishes through the device's meters and `AudioTap`, only while they are showing. A device can be
seen in the chain and in its window at once, so drawings take from a tap with a `TapReader`, which
gives everything to each of them. The engine owns the windows of plugins (`PluginWindow.h`) and closes them before it deletes the plugin.

Most effects have a `DeviceFace` (`src/ui/devices/faces`): one large drawing that is worked with
directly, a docked form for the chain, and a window with a simple and a full page. The face makes each
control once and says for each page where it goes. A control's name on a face says what one hears, and
its tooltip has the name for commands. Drawings (`displays/`) keep the glass with its grid as one
picture and what the settings look like as another, and paint only what moves with each frame. They
stand still when nothing sounds. `daw_ui_bench faces <folder> [ids]` draws them, still and playing.

A `DeviceFace` (`src/ui/devices/faces`) lays out the same controls and drawings three times: in the chain, on
the simple page of the device's window and on its full page, which has every setting. One with very many
settings, such as the FM synth, divides its full page into parts with tabs. Drawings are `DeviceDisplay`s in
three layers, of which only the last is painted while a note plays. Which keys an instrument is given comes
from `DevicePlugin::playedKeys()`, and `SoundingNotes` turns that into notes with their age. The drawings
work out from the settings what a note does to them; they never ask the sound.
`daw_ui_bench instruments <folder>` draws the faces of the instruments, quiet and playing, and without a folder it
times each frame while a chord plays.

The devices view starts with a `ModulationPane` (`src/ui/modulation`). `SoundPanel` shows the preset of
the track's instrument and the macros, and `ModulatorPanel` edits one modulator. A control that can be
moved is a `ModulationTarget`; `targetsIn()` finds those on screen, and `RouteOverlay` outlines them
while a source is dragged. Controls and drawings show the value that was set or automated;
`showMovement()` adds the ring for what modulators do and the mark for automation.

**Library and picker** (`src/ui/library`). Both show rows of `SoundRows`, which come from the one catalog
(`library::Catalog`) and the index of the user's files. The library is a view beside the others; the picker lies
over them and opens wherever something is to be chosen, through `WindowServices::pick`. `placing::plan` decides what
happens to something that is dropped or added, for the words beside the pointer and for the script alike, and
`Workspace::openAdded` goes to what came of it.

Hearing a preset never touches the project: `Workspace::onAudition` hands it to the
`SoundPlayer`, whose `Request` can hold a maker that delivers audio piece by piece, so that it starts
before all of it is made. `commands::auditionPreset` plays instruments and note effects with a phrase,
effects for voices with a singer, and others with a beat and chords. A recorded instrument has to be
loaded completely first.

`theme/Theme.h` holds colors, sizes and radii, and `theme/Surface.h` the shapes made of them:
raised things to press, sunk things that hold a value, sheets with gutters between them. Views
draw only with these. What is drawn by the hundred is copied from small pictures in a bounded
cache (`ImageCache.h`), and `PixelGrid` keeps lines on whole pixels at 125 and 150 %.

### Windows

`layout::Layout` holds where every view belongs: in which group of the main window, or in a window of its own
(`OwnWindow`, with its place and size). It is written as text into the settings. `ViewWindows` keeps the real
windows in step with it. A view's component is the same one wherever it is shown, so its zoom, selection and
scroll position go along when it moves, and the keys of the main window work in every window. Closing a window keeps
its place, and the view's key opens it there again. The button in its corner docks it.

### The mixer

`StripLayout` places the parts of a strip, the same for all of them, from the height and from what is in use:
the rows of the fullest strip, below a plus that never moves. The fader gets everything else, and at least 100
pixels in a docked mixer. In a low one the lists scroll. `MixerChoices` (width, sections, loudness target) are
kept as words in the settings. Which groups are folded isn't kept: a group of drums that comes with all of its tracks, as
in a project that is opened, begins folded.

- `MixerView` owns the strips and implements `StripGroup`, through which a strip does what others take part in.
  A drag of a fader or a send moves every selected strip, as one gesture and so one undo step.
- A row of sends stands for the same return in every strip, and `MixerLabels` names it once at the left. A click
  on the name lets the faders set the sends to that return; Escape or the button above goes back.
- Adding an effect from a strip keeps the mixer in view, and the effect opens in its window.
- A return that is soloed plays what is sent to it, though the tracks that send stay silent themselves
  (`src/model/SoloedReturns.h`). What a group sends isn't heard then, as its tracks are silent inside it.
- Stereo width is the property `width` of a channel. It is that of its last Utility, and setting it adds one.
- A slot shows what its device turns down (`DevicePlugin::reduction`), and a ring in the color of the track
  that it listens to. Only slots and bars that differ by a pixel are painted again.
- `matchLoudness` moves the limiter's gain, and once that is at zero the master's fader, by what the measured
  loudness is away from the target. Limiting makes a song less loud than the gain says, so a second time gets closer.

`daw_ui_bench mixer` times it with 100 strips whose meters all move, and with a folder draws it.

`daw_ui_bench` times painting with 100 tracks and 5000 clips, and `daw_ui_bench shots
<folder>` draws the views and a page with every control to images, neither of which needs a
display. `daw_ui_bench kit` times single shapes, and `daw_ui_bench hand` measures scrolling, zooming,
hovering and dragging frame by frame at double resolution, with the limits beside the results.
`daw_ui_bench sound <folder>` draws only the macros, modulators and preset names, and
`daw_ui_bench auditions` measures how soon each preset is heard.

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

Work that takes longer than the audio thread may wait, such as making a table or the response of a room, goes to a
`BackgroundWorker`. All of them end with JUCE, before `main` returns: on Windows a thread that still works while
statics are destroyed can keep the program from ending.

Slides, per-note pan and fine pitch have no standard MIDI form. For the built-in
instruments they travel as controllers that MIDI leaves undefined (`NoteExpression.h`).

**Changing a name.** Scripts, presets and people use the id of a setting or device. Projects are saved
with it too, unless the declaration ends in `.storedAs ("old id")`: then the file and the engine go on
using the old one, so old projects keep their values, automation and modulation without being converted.
Look up engine parameters with `DevicePlugin::parameter (id)`, because `getAutomatableParameterByID` only
knows the stored id. Words that were once spelled differently are listed in `src/base/OldNames.h`. Whoever
looks up a name that isn't known tries again with `currentName()`; replies and lists only use the new
names. Names that a user's plugin chose are never changed. `tests/names` holds songs, scripts, a preset
and a pack from before the change, and how they sounded.

Settings that are not numbers, such as curves, patterns and files, are texts that a device lists
in `data()`. They are saved in the device's state, those that name a file apart from the others
(`ids::deviceFiles`), so that saving, moving and collecting a project finds them without knowing
the device. `prepareData()` turns a text into something the audio thread can use: on a worker
(`DataLoader`) when a project opens, or at once for a command, so that a wrong text is refused with
the reason. `setData()` hands it over through a `Handoff`. A text that can't be used when a project
opens leaves the device at its default, and `read` says why.

**Note effects** stand first in a chain, then the instrument, then audio effects; `insertDevice`
keeps that order. A note effect gets `processNotes()` instead of `process()`. What it writes
reaches the next built-in device as private MIDI messages that carry whole note events
(`NoteLink.h`), because MIDI has no room for pitches between the keys or two notes on one key. A
plugin gets ordinary MIDI instead (`NoteOutlet`). `DevicePlugin` handles the bypass switch and
makes sure that notes end when an effect is switched off or removed. `NoteScheduler` holds notes for
later at an exact sample, and `NoteFamilies` remembers which notes came from which key. The song's key
reaches every device whose `followsKey()` is true through its `Transport`. `commands::runNoteEffects` plays notes through copies of the
devices away from the audio thread, for `device.printNotes` and the drawings.

`NoteInput` turns MIDI into note events. Keyboards that sense each finger (MPE, lower zone) give
each note its own channel and say so when they are plugged in; for those that don't, a device has
the setting `mpe`. `bendRange` is how far an ordinary pitch wheel bends. Pitch, pressure and timbre
then belong to single notes, which instruments follow per voice. Patterns don't store them yet.

Devices are built from shared blocks in `src/dsp`, which are tested by themselves:

- `dynamics/DynamicsCore` turns a level into a reduction, with one curve above a threshold and one
  below. Use one for each band.
- `filter/Crossover` splits into 2 to 6 bands that add up flat. `filter/HilbertPair` is for shifting
  frequencies, and `filter/DcBlocker` goes after uneven saturation.
- `nonlinear/Color` adds the harmonics of a tube, a diode, a transformer or only of the highs. Its
  latency is the same for every type, and the device must report it.
- `spectral/StagedConvolver` plays long responses without delay. Make its `ConvolutionKernel` on the
  message thread or a worker. `spectral/MatrixConvolver` is for filters that change all the time.
- `impulse` makes the responses of rooms, plates, springs, speakers and cabinets in code (`SpaceLibrary`,
  `CabinetBody`), shapes them (`ImpulseShaper`), and works them out on a thread that all devices share
  (`KernelBuilder`).
- `spectral/SpectralFrames` lets a function change the spectrum of overlapping frames and delays by
  one frame. `spectral/SpectralGain` turns down what sticks out of the spectrum, without delay.
  `spectral/MinimumPhaseFilter` applies any changing curve of gain.
- `grain/GrainCloud` plays grains from a `LiveRecording` or a `RecordedSample`. `grain/PitchShifter`
  works a sample at a time, so it can sit in a feedback loop.
- `core/MusicalScale` is the table of scales and chords.
- `analysis` finds onsets, beats and the key. `audio::analyze` (`src/audio/FileAnalysis.h`) does that
  for a file and remembers the last 64; `analyzeSoon` starts it on a worker. Drum loops have no key,
  and bars have four beats, or three if that explains the basses and chords clearly better.
- `synth` holds the voices, filters, envelopes, LFOs and connections of a synth, for any way of making
  the sound of a note. `control/PointCurve` is a curve as text.
- `pitch` follows a voice every 4 ms (`VoicePitchTracker`), picks the note it should have
  (`PitchCorrector`) and moves it there, with grains cut at each period (`PsolaVoice`) or with a reader
  that jumps by whole periods (`LiveShifter`). `SungInput` is what Tune and Harmony share. All of it
  works in fixed steps, so the block size never changes the result.

[devices.md](devices.md) says what is particular about single devices, and [sounds.md](sounds.md) how
recorded sounds are packed. `src/sampled` plays those with a library, apart from `src/dsp`, which
stays without dependencies.

## Modulation

Modulators (`src/modulation`) are LFOs, steps, envelopes, followers, random values, notes and
macros. They belong to a track, a group or the master, and move any value that can be automated:
device settings, faders, sends and settings of other modulators.

The value of a modulator follows from the position in the song alone. Nothing is counted from
block to block, so an export equals playback, any block size and any number of threads give the
same result, and starting at bar 9 sounds like bar 9 of the whole song. `Shapes` has the formulas.
`PlanBuilder` copies everything a modulator depends on (settings, automation, tempo, notes, other
modulators) out of the project into a `Plan`, which never changes and is handed to the audio
threads without locks. `ProjectWatcher` has a new one made when something changes.

Followers are the exception, because they need sound. A `FollowerTap` measures the followed track
inside the graph, after its fader like a sidechain, and remembers the level for each place in the
song. On its own track a follower hears what arrives at the device it moves. When playback starts
in the middle of the song, it knows nothing of the sound before.

While the song stands still, modulators keep running, so that a sound can be shaped by ear.

Values are read every 64 samples (128 at high sample rates), at places that are fixed in the song,
so movement faster than about 30 Hz belongs to a device's own LFO. `rate`, `seed`, `sync`, `start`
and `retrigger` can't be moved, because a change would jump to another place in the cycle.

What is saved is always the value the user set, never what automation or modulation made of it.

## Presets

A preset is a text file. For one device it is a list of settings; for a chain it starts with the
line `chain` and has a part for each device, such as `[wavetable]`, `[reverb]` and `[eq2]` for a
second equalizer, and for each modulator, such as `[m1 lfo]`. `PresetText.h` shows one. At the top
stand the category, characters, genres, other tags, the note to play to hear it, and the macros.
The words for categories, characters and genres are fixed in `src/library/PresetWords.cpp`, so that
a search finds everything there is. A chain may start with note effects, which stand before its
instrument. Presets of a note effect alone have the category `notes` and are checked and previewed
through a plain synth.

Once loaded, the devices, macros and modulators of a preset are ordinary ones. The devices remember
which chain they came with. Modulators belong to a chain if they are on its track and move
something in it. Saving writes both down, and loading another preset replaces both; one that also
moves something else stays for that.

`sound.use` gives a track another sound, whatever instrument it has: the instrument goes with all that
its preset brought, and what was added stays. The interface uses it for sounds. `preset.load` stays
within one device and the chain that starts with it. A preset for a note effect in front of an instrument
changes only that note effect. Devices remember the name of the preset that was loaded
(`ids::presetName`), and the instrument of a chain has the chain's.

A macro in a preset has a range for each setting it moves. Loading keeps the settings as the preset
has them and puts the macro where they are in their ranges, so its way begins below the knob and
goes beyond it. If the settings of one macro stand at different places in their ranges, its routes
are bent to meet all of them; where a bend isn't enough, the ends move a little, never the sound
the preset starts with (`PresetModulation.cpp`).

Every preset that comes with the application passes the gates in `tests/library/PresetGates.cpp`:
level, tuning, DC, clicks, tail, mono, velocity, range, macros, and enough distance from others of
its kind. Effects of the category `voice` are tried on a singer who is a little out of tune, and compared
by melody as well as by tone. What may fail for now is listed in `preset_gates_test.cpp` with the reason. While making
presets, run `build/tests/daw_preset_gates assets/presets bell`; with `--audio <folder>` it also
writes files to listen to, which no measurement replaces.

## Recording

`src/library` finds sounds and presets. `SoundLibrary` reads the user's folders on a worker and
keeps an index of names, types, tempos and keys, which the library and agents search in memory.
Sounds are heard through `SoundPlayer`, which is apart from the project's playback.

`src/recording` connects keyboards and audio inputs to tracks and records them. The engine
does the recording but would also add clips of its own to the project. The recorder takes
those back out, keeps the notes and files, and adds them through a session like any other
change, as one undo step. That also happens when a recording ends by itself, for example
because the sound card was unplugged. Recorded files are never deleted.

A recording never replaces sound: it becomes a new take and takes over the takes of what it covers. What
is left of an old clip stays as a clip if at least 1/16 beat remains before the recording or one beat
after it. An overlap of less than a quarter beat is only trimmed. In a loop of bars or of a clip each
round is a take, and the last one with at least 90% of the longest round's length plays. Going around
the song, a recording plays on and the song grows. A recording begun while a loop plays starts where the
playhead is.

The engine hears of a track that is made ready, and of a newly opened microphone, by messages that arrive
later. `Inputs` delivers them at once: one that arrived during the clicks before a recording made it begin
there, and what was recorded was late by as much. Stopping during the clicks leaves nothing behind.

## Third-party plugins

[plugins.md](plugins.md) says what is supported and what was tried.

`PluginLibrary` (`src/plugins`) knows every plugin on the computer; each engine has one, `PluginLibrary::of`.
It searches on its own thread and lets a second copy of the program (`scan/ScanProcess.h`) open the files, so
the application never runs a plugin's code to find out what it is. It remembers for each file when it was
examined and why it is blocked. `LoadGuard` notes on the disk which plugin is being loaded for a project; a
note that outlives its program names the plugin that brought it down, which then isn't loaded again until
the user wants it. VST3, Audio Units and LV2 are hosted by JUCE. `clap/` hosts CLAP and looks like any other
JUCE plugin to the engine: `ClapHost` is what the plugin talks to, `ClapInstance` what the engine talks to.

Most plugins learn of a new value only with the next block of sound. Whoever asks a plugin for its settings
calls `ExternalPlugin::deliverNewValues` first (`flushPluginStateToValueTree` does), or they are old.

While a plugin's window is open, `PluginEdits` turns what is done in it into steps of the history: a knob
becomes a change of that value, anything more a change of all the plugin's settings.

A track can play an output of a plugin elsewhere (`PluginOutput`, part of the track like its fader). The
plugin's node then has all its channels, and `src/engine/OutputNodes` sends them across the way a sidechain goes.

An instrument with `mpe` on gets its notes from `FingerChannels`, each on a MIDI channel of its own, with
slides, fine tuning and pan. Other plugins get plain notes.

`PluginParameters` translates between a parameter's position and the text the plugin shows for it. Commands use that text, as in
`d1.cutoff = 800Hz`. Many plugins read text wrongly, so a value is only accepted if the
plugin then displays what was asked for. If it doesn't, the position is found by searching.

A plugin that is missing or fails to load keeps its place and its settings in the project, and is loaded as
soon as a search finds it. Another format of the same plugin never takes its place, since it could not read
the settings.

## Project files

A project (`.spritz`; `.song` before 2026-12-25) is Tracktion's edit written as XML, with a format version. Paths are absolute in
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

What has to be measured before its level is known is rendered as 32-bit float first
(`src/engine/RenderedAudio.h`). One gain is then applied to every file, so that they still add up. The
ceiling is a true peak of -1 dB. A loudness target is an integrated loudness, reached with gain alone: when
the peaks don't allow it, the export stops at the ceiling and says how much is missing.

## Dependencies

| Library | License | Use |
|---|---|---|
| JUCE | AGPLv3 or commercial | Windows, drawing, audio devices, plugin formats |
| Tracktion Engine | GPLv3 or commercial | Playback engine |
| pffft | FFTPACK license (BSD style) | Fourier transforms |
| LAME | LGPL-2.0-or-later | Writing MP3 |
| Signalsmith Stretch (inside Tracktion) | MIT | Time stretching |
| sfizz | BSD-2-Clause | Playing recorded instruments (`src/sampled` only) |
| Abseil | Apache-2.0 | Needed by sfizz |
| SIMDe, pugixml | MIT | Needed by sfizz |
| dr_libs, libaiff, WavPack | Public domain or MIT-0, MIT, BSD-3-Clause | Reading audio files in sfizz |
| Asio | BSL-1.0 | Local sockets and named pipes for agents |
| CLAP | MIT | The interface of CLAP plugins (headers only) |
| nlohmann/json | MIT | The agent protocol |
| IBM Plex Sans | OFL 1.1 | Interface font |
| Lucide | ISC, some icons MIT | Interface icons |
| Catch2 | BSL-1.0 | Tests |

JUCE and Tracktion are pinned to a commit in `cmake/Dependencies.cmake`, because Tracktion
follows JUCE's development branch. Changes we need inside JUCE, Tracktion and sfizz are in
`cmake/patches`, one patch for each, and are applied when you configure. Keep them few, mark each
with "DAW:" and say why.

To build without a network, point `FETCHCONTENT_SOURCE_DIR_<NAME>` at local copies. Local copies of
JUCE, Tracktion and sfizz must already have their patch applied.
