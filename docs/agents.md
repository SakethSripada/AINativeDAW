# Working with AI agents

Any client of the [Model Context Protocol](https://modelcontextprotocol.io) can work on the
open project. It starts `daw-mcp`, which passes messages between the client and the
application. An agent's changes are commands like any other: the user sees each one in the
history under the agent's name.

## Connecting a client

Settings > Agents has the command for Claude Code and Codex, and the text for other programs, ready to copy. Most clients
read a configuration like this one:

```json
{ "mcpServers": { "spritzdaw": { "command": "/path/to/daw-mcp" } } }
```

Client and application can start in either order. While the application isn't running, tools
answer with an error that says so, and work as soon as it is.

The application listens as soon as it opens. An agent works on whichever project is open, and
stays connected when another one is opened. `daw-headless` does the same without a window, for
tests and scripts:

```bash
build/src/host/daw-headless &
build/src/mcp/daw-mcp         # started by the client
```

`daw-headless --script <file>` runs a script first, `--samples <folder>` lets agents use the audio
files in a folder, `--exports <folder>` lets them export into one, `--presets <folder>` is where presets
are saved, `--sound-packs <folder>` holds the recorded instruments, and `--propose-only` sets the permission below. It only
looks for plugins when it is told to with `plugin.scan()`. Both programs take `--socket <address>`, or `DAW_MCP_SOCKET`, to use another
address.

## Tools

| Tool | Does |
|---|---|
| `read` | Shows the project, or an object, as compact text. `since` lists what changed after a revision and `wait` holds the answer until something does |
| `edit` | Runs a script as one undo step, or not at all. `mode` can be `check`, which changes nothing, or `propose` |
| `act` | `play`, `stop`, `loop`, `undo`, `redo`, `accept`, `reject`, `export`, `exporting` |
| `listen` | Renders up to 64 bars of a copy offline and measures them: loudness, true peak, the balance of seven bands, stereo width, the level of each track, which tracks cover each other, and which cancel each other in the low end. `proposal` measures what a proposal would make of the song |
| `help` | Explains commands, devices, objects and the notation for notes |

`edit` takes a `base`, the revision the agent last read. It fails if someone else has changed
the same things since, and otherwise says what else they changed. An agent can undo only its
own latest change.

`listen` with `show='mixer'` answers with one line, for a quick check while mixing:

```text
r12 bars 9..17: -13.8 LUFS, short-term max -11.9, true peak -1.0 | fader/peak/LUFS: t1 Kick -3.0/-6.2/-18.1; t2 Bass -4.0/0.8/-17.0; master 0.0/-1.0/-13.8 | reduction, most: d9 Limiter on master -3.1 | over 0 dB: t2 +0.8
```

Its other arguments, which can be combined:

| Argument | Answers with |
|---|---|
| `show='time'` | A line for each section, or for every few bars where there are none: loudness, balance, width and the loudest tracks. Up to 256 bars |
| `of='t3'` | Everything about this track alone, after its fader |
| `tries=['t3.vol -= 2', 'd4.active = off']` | What each of up to 10 scripts would change, one line each. Every script runs on its own copy, so the song and its history stay as they are |
| `reference='/samples/song.wav'` | Balance, dynamics and width held against another song, as if both were equally loud. It takes the loudest stretch of the same length, or the one from `referenceAt='1:02'` |

So `listen(of='t3', tries=['d4.active = off', 'd5.active = off'])` says what each effect does to a track. Every full answer also says how
much is lost in mono, and on a phone, whose speaker plays little below 320 Hz, and which tracks lose the most.

`width` is a property of tracks, groups and the master, as in `t2.width = 60%`; a Utility does it.

Where two tracks take away from each other below 150 Hz, as a kick and a bass often do, a full answer says by how much,
and what would help: `cancel below 150Hz: t1 with t3 -2.4 dB, +1.6 with t3 4.5ms earlier (delay)`. `t3.delay = -4.5ms`
does that, also with a Utility.

`listen` measures tracks after their faders and those of their groups. It leaves out what a group's
own devices do, so the shares are close rather than exact. Masking is an estimate from levels in
third octaves, not a model of hearing. Only tracks with at least 1 % of the energy count as covered.

## Choosing sounds

```
b = sound.add('Clean 808')                                # a new track that plays it, with a name and color that fit
clip.add(b, at=1, len=8bar, loop=1bar, notes='C2@1:0.5 C2@3:0.5')
k = sound.add('Glass Bell', after=b, name='Bells')        # a name of one's own stays
sound.use('Pure Sub', on=b)                               # another sound for the track; its notes and added effects stay
```

`read("sounds('warm piano', kind=keys)")` finds everything a track can play: presets, recordings, instruments and
plugins, the best first. Kinds are drums, bass, keys, synth, strings, brass, voice, textures and effects. A name is
enough wherever only one sound has it; the list shows the id of the others, such as `wavetable/Glass Bell`.
`sound.favorite('Glass Bell')` marks what the user likes, plugins, effects and files too, and `sounds(kind=favorites)` lists it.
`sound.use` returns the instrument, and `instead=` says which one goes if a track has several. An effect goes on a
track with `device.add(t1, 'reverb', preset='...')`.

A drum kit is one sound too, and its notes go by the names of its drums:

```
k = sound.add('Dry Funk Kit')                             # sounds('trap kit', kind=drums) finds others
clip.add(k, at=1, len=8bar, loop=1bar, notes='kick: 1 2.75 3.5; snare(v110): 2 4; hat(v80): 1..4.5/.5')
```

`read('song')` says for each track what `kind` it is (drums, melodic, audio, return, empty) and which `sound` it plays.

## Ready patterns

```
k = sound.add('Warehouse Sunday Kit')
pattern.use('House Beat', at=1, len=8bar, on=k)           # on a track that is there, or a group of drums
pattern.use('House Fill', at=8, on=k)                     # in place of the beat in this bar
pattern.use('House Bass Line', at=1, len=8bar)            # on a new track that suits it, in the song's key
```

`read("ready('house')")` lists them: 18 styles, each with a beat, a variation of it, a fill, a bass line, chords and a
melody that fit each other. `3/4` and `6/8` find those in other time signatures. `kind=drums`, `bass`, `chords` or `melody` asks for one of these. The notes are ordinary
notes from then on. They are text files in `assets/patterns`, described in `src/library/ReadyPatterns.h`.

For a whole project written this way, with sections, automation, sends and a master, see `assets/demo` and
`assets/templates`. `daw-headless --script <file>` opens one.

## Clips

```
p = clip.add(t1, at=1, len=8bar, loop=2bar, notes='C4@1:4')  # two bars of notes, played four times
q = clip.split(p, at=5)                                   # both halves play the same notes
r = clip.split(q, at=7, own=on)                           # the second half has its own from here on
pattern.repeat(r, to=4bar)                                # writes the notes out again, to vary them
clip.move(r, to=9, track=t2)                              # another track plays it
```

A clip that moves to another track takes its notes along. If other clips that stay behind play the same ones, it
gets a copy, and the reply says so.

## Movement

`presets('trap bell')` finds presets by any words, for effects too. `genre=trap`, `category=bell`, `character=dark`
and `device=reverb` ask for one field, and `page=2` shows more.

```
d = device.add(t1, 'wavetable', preset='Glass Bell')      # the whole chain, with its macros
device.set(d, 'filter1.cutoff=2kHz; level=-6dB')          # several settings: all of them or none
m = mod.add(t1, lfo)                                      # or steps, envelope, follower, random, notes, macro
m.length = 1/8
mod.route(m, d.filter1.cutoff, 40%)                       # up to 40 % of the knob around where it is set
mod.route(m, d.osc1.pan, 30%, from=-10%)                  # from 10 % below the knob to 30 % above it
mod.route(m, t1.vol, to=-12dB)                            # or the value to reach
preset.save(d, 'My bell', category='bell fm', character='dark')
```

`preset.load(d, ...)` changes one device and what came with it. A device's text has `preset="..."` for what
was loaded, also if it was changed since.

`help('devices')` lists the instruments and effects by what they are for. The synth has too many settings
for one answer: `help('wavetable osc1')` tells about one part. `device.connect(d, 'LFO 1', 'filter1.cutoff', 2oct)`
lets its own LFOs and envelopes move its settings, for each note by itself. `sound.list('piano')` tells
which recorded sounds are installed, for the `sound` of an `instrument`; `sound.import` makes a pack of a
SoundFont or of samples.

Scripts with the older British names of commands, settings and choices still work; replies use the
American ones.

`mod.clear(m, d.filter1.cutoff)` stops moving one value, and without a target all of them.
`mod.delete(m)` deletes the modulator; what it moved stays where its knob is. `m.source = t3`
chooses the track whose notes or sound it follows. `read('modulators')` shows all, and `help('lfo')`
lists the settings of one. A modulator that would move itself, or a follower that would hear its
own effect, is refused by name.

`preset.save(d, ...)` saves the chain that came with `d`, with the macros and modulators on its
track that move it; `preset.save([d1, d3], ...)` saves exactly those devices.

## Plugins

```
plugin.scan()                                             # looks for plugins while work goes on; read('plugins.scan') says how far it is
d = device.add(t1, 'surge xt')                            # by any part of the name; 'surge xt clap' asks for one format
d.'Filter 1 Cutoff' = 800Hz                               # in the plugin's own words; '@0.5' is a position from 0 to 1
mod.route(m, d.'Filter 1 Cutoff', 30%)                    # the same name for automation and modulation
plugin.preset(d, 'Warm Pad')                              # a program or a saved preset; read('d1.presets') lists them
device.output(d, 'Snare')                                 # one of its outputs on a track of its own
d.mpe = on                                                # slides, fine tuning and pan of single notes, if the plugin understands MPE
```

`read("plugins('reverb')")` finds installed plugins by name, maker, kind (`dynamics`, `delay`, `drums`) or format, and
`read('d1.params(cutoff)')` a plugin's settings. `read('plugins.blocked')` lists plugins that crashed or could not be
loaded and why; `plugin.retry('name')` uses one again. `plugin.folder(path)` adds a folder to look in, for agents only
one they may read.

## Writing notes

```
song.swing = 67%                                          # triplets; pat1.swing = 30% for one pattern, t1.swing = 0 for a kick on the grid
groove.take(pat1, to=pat2)                                # play one pattern with the timing of another
notes.quantize(pat1, strength=50%)                        # also strum, flam, chop, legato, chord, humanize
d = device.add(t1, 'arp')
d.pattern = 'x x c x*3 - x!60'
device.printNotes(d)                                      # what it plays, as notes in the patterns
midi.import('/samples/verse.mid', at=5)
```

Swing, grooves and note effects change what is heard and leave the notes alone; the `notes` commands
change the notes, or only some of them with `where`. `midi.import` takes the file's tempo and meter if
the song is empty, or with `tempo=on`.

## Clips and tracks

```
clip.move(c3, to=5, over=cut)                             # takes away what it covers on its track; without it both play
clip.cutUnder([c3, c4])                                   # the same for clips that are there already
d = clip.split(c1, at=8, own=on)                          # the last bar gets notes of its own
clip.move(c3, to=9, automation=on)                        # with what the track's automation does meanwhile; clip.copy too
automation.copy(t1.vol, bars=1..5, to=9)                  # repeats a curve; on=t2.vol copies it to another value
track.isolate(t2)                                         # hear only this track, and again to bring back the solos before
track.unsolo()
track.ungroup(t5)                                         # its clips become clips of the tracks in it
s2.color = '#62b0c4'
```

## Length, loop and takes

```
song.repeat(to=32bar)                                     # the whole song again and again, with linked copies
c4.take = 2                                               # another recording of the same place
```

In `act`, `loop('song')`, `loop(bars=3..5)` and `loop(clip=c4)` set what playback goes around, and `loop('off')`
and `loop('on')` turn that off and on. `play(loop=1..5)` goes around bars only until playback stops.
`read('c4')` lists the takes of a clip, and `take.file` points one to another file. `read` also says after a
track why it can't be heard, as in `| silent: ...`.

## Tempo, meter and audio

```
tempo.set(at=33, bpm=128, over=8bar)                      # glides there; without over it changes at once
meter.set(at=9, meter='3/4')                              # clips stay where they are, the bar lines move
c = audio.add(t1, '/samples/loop.wav', at=1, fit=on)      # in the song's tempo and key; audio.fit(c) does it later
audio.lead(c)                                             # or the song takes the clip's
audio.chop(c, by='hits')                                  # slices on the keys of a new track, played by notes
d2.slices = '+0.5 -1.25 0.7:pitch=2,gain=-6,reverse'      # add a cut, remove one, change a slice
sampler.findRoot(d3)
```

```
c4.stretch = drums                                        # or voice, song, auto: how it is stretched
audio.pin(c4, at=2.05s, beat=5)                           # this moment of the file is on beat 5; the rest gives way
audio.recount(c4, by=half)                                # 140 is really 70
audio.normalize(c4)
audio.split(c4, into=hits)                                # tones and hits, or center: the middle and the sides, on two tracks
clip.move(c5, to=9, over=fade)                            # over the end of c4: crossfaded, also when it moves again
clip.crossfade([c4, c5], len=1)                           # the same for clips that only touch
clip.bounce(c4)                                           # as audio with the track's effects, on a new track
t1.frozen = on                                            # plays from a recording of itself
track.render([t1, t2], bars=5..9)                         # several tracks as one clip
```

`audio.split` works without a trained model. It separates kinds of sound, not instruments.

What has to be recorded first (`audio.split`, `clip.bounce`, `track.render` and `frozen = on`) goes on in the background,
and the whole script applies as one step once that is done. `edit` answers then, or after 20 seconds that it still
goes on. `rendering()` in `act` says how far it is or how it ended, and `rendering(cancel=on)` stops it. If the tracks that are
recorded change meanwhile, nothing is applied and the answer says so. One script can be rendered at a time.

`read('tempo')` lists the changes and `read('c4.analysis')` the tempo, first bar, key and tuning that were
found. A tempo or key in the file's name counts for more than what is heard. `c4.warp = '0.41s=1 21.05s=33'`
says by hand which beat is where.

## Mixing songs

```
mashup.make(['/samples/a.wav', '/samples/b.wav'])         # on two tracks, in the tempo and key that change them least
mashup.make(['/samples/a.wav', '/samples/b.wav'], order=after, over=16bar)
mashup.handOver(c1, c2, over=8bar)                        # as a DJ would: faders, and the basses change places halfway
```

With `mode` set to `check` the first says what it would do. Keys with the same notes, such as A minor and C major,
count as one. A song that has clips keeps its tempo and key, and what is added is fitted to it.

## Controllers

`knob.connect(d2.cutoff, cc=74)` lets a knob of a MIDI controller move a value. With `everywhere=on` it is for all
projects and moves the same thing on the track that the user works on. `read('knobs')` lists them.

## Proposals

A proposal is a script the user can accept, accept in part, or reject. Each `## title` in it is
a part. Accepting some parts also takes those whose objects they use. A proposal that conflicts
with a later change isn't applied.

The review panel (Ctrl+R) lists the parts by track, marks what they change in the arrangement,
the steps and the notes, and plays the result in place of the project (B).

## History

Every change is logged with its author, time and label, what it changed and, if it was a script, the
script. The history (Ctrl+H) lists them, for everyone or only for agents, and can undo or redo to any
step that is still in the undo history. The log is saved in the project file, the latest 2000 steps, so
it is there when the project is opened again; undo isn't. Agents read it with `read("history")`, and
one step with its script with `read("history(h12)")`. Take the log into account before giving a project
file to someone else: it holds the names of agents and the scripts they ran.

What agents may do is a setting (File, Settings, Agents), as are the folders below and whether
agents can connect at all:

- **Apply directly**, the default. Agents may also propose.
- **Ask me first.** `edit` makes a proposal whatever its mode, and `undo`, `redo` and `accept`
  are refused.

## Security

- The connection is a Unix domain socket in a folder that only the current user can open, or a
  named pipe with the same restriction on Windows. Both ends check who the other belongs to.
  There is no network port. Every program the user runs can connect; they aren't told apart.
- Clients name themselves. The name labels changes and separates one agent's work from
  another's. It proves nothing, and none can be called "user".
- Replies quote text from the project, such as track names, on one line. The tool descriptions
  tell models to treat it as data. That makes hidden instructions easier to recognize; it can't
  guarantee that a model ignores them.
- Scripts can load audio files into devices and clips, only from folders the user allows
  (`AgentAccess::setSampleFolders`). In the application those are the saved project's own folder and the ones added in Settings,
  and the folders of the library for which the user has chosen "Let agents use these sounds".
  `read("library('dusty kick', type=kick)")` searches only those. Links that lead out of a folder are refused.
  They can add installed plugins, which are code from others. They can save presets, which are small
  text files in the user's preset folder, sound packs made of files in those folders, and wavetables into
  those folders, but never replace what is there.
- `export` and `midi.export` write only into folders the user has opened for it
  (`AgentAccess::setExportFolders`), which are none at first. They never replace a file, and one
  export of audio runs at a time. `level` is `'mixed'`, `'headroom'` (true peaks no higher than -1 dB),
  `'full'` (true peaks at -1 dB), `'streaming'` (-14 LUFS) or a loudness such as `'-9'`. No limiter is added:
  `exporting()` says how far the peaks kept a file from its loudness.
- `clip.bounce`, `track.render`, `audio.split` and `frozen` write new audio files into the folder `Rendered` beside the
  project, and `knob.connect` with `everywhere=on` changes the user's list of controllers. None replaces a file of the user's.
- Otherwise no tool reads or writes files, runs programs or uses the network.
- Messages are limited to 1 MB, scripts to 64 KB and 2 seconds, clients to 16. The time limit is
  checked between lines, so a slow command can exceed it.

## Protocol

`src/mcp/protocol` implements versions 2026-07-28, 2025-11-25 and 2025-06-18, tools only.
`src/mcp/Tools.h` can be called directly by an assistant inside the application.
`tests/mcp/end_to_end.py --measure` prints the size of the tool definitions and the time that
calls take.
