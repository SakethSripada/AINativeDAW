# Roadmap

The goal is that a producer needs no other software, from the first idea to the finished
master, and that an agent can do anything a user can. Each step below ends with something
that can be used.

## Make a beat (done)

- [x] Projects, tracks, groups, patterns, clips and notes, with undo
- [x] Commands, scripts, compact reading of a project, and an MCP server for agents ([agents.md](agents.md))
- [x] Sampler, slicer, 808, drum synth and wavetable synth
- [x] EQ, filter, compressor, limiter, saturator, delay, reverb and time gate
- [x] Arrangement, step sequencer, piano roll, mixer, device views and library
- [x] Recording audio and MIDI, and playing from the computer's keyboard
- [x] Automation, sends, buses and sections
- [x] VST3, CLAP, Audio Unit and LV2 plugins with their windows, scanned in a separate process ([plugins.md](plugins.md))
- [x] Saving, autosave, recovery, and export to WAV, AIFF and FLAC, also per track
- [x] Proposals by agents with a panel to review them, and a history of every change

## 1. Groundwork

- [x] Interface with softer surfaces and less framing
- [x] Modulation of any value, also of plugins, by LFOs, envelopes, followers, steps and macros
- [x] Sounds made of a whole chain of devices, with macros
- [x] Curves, patterns and files as settings of devices, readable as text
- [x] Keyboards that sense pressure and position of each finger
- [x] Measuring a sound, so that tests can tell whether it is what was asked for
- [x] Stretched audio that stays in time over a whole song

## 2. Sounds and writing

- [x] Synth: tables from files, notes and formulas, drawn LFOs, connections as text, and a library of 139 presets
- [ ] Per-note bend, pressure and timbre in patterns and recordings
- [x] Recorded instruments: piano, strings, brass, guitar, drum kits; SFZ and SF2 files ([sounds.md](sounds.md))
- [ ] A better set of general sounds than the converted one, which has rough spots
- [x] Multiband compressor, gate, transient shaper, de-esser, clipper, chorus, flanger and phaser ([devices.md](devices.md))
- [ ] Dynamic and linear-phase bands in the multiband, linked channels in the clipper, spectral de-essing
- [x] Swing and grooves, chords, strumming, flams, and MIDI files in and out
- [x] Arpeggiator, chord, scale and other effects on notes
- [ ] Dragging notes out as a MIDI file, grooves from audio, and scales of one's own
- [x] Hearing presets before they are loaded, in the library and the picker
- [ ] Agents measuring a sound against another
- [x] Macros and modulators in the interface: knobs, dragging a source onto a setting, live values
- [ ] Drawn patterns for the time gate

## 3. Voice, samples and a finished song

- [x] Finding key, tempo and beats in audio, fitting it to the song, and chopping
- [x] Changes of tempo and meter
- [x] Warp markers on the waveform, bars of three beats, and stretching for drums and voice
- [x] Pitch correction, harmonies and vocoder
- [ ] Vocal devices tried on recorded voices, and less delay in the mouth of the vocoder
- [x] Recording in takes, and choosing between them
- [x] Freeze and bounce, and MIDI controller mapping
- [ ] Synth: a third oscillator, sample and grain oscillators, analog filters
- [x] Bit reduction and frequency shifting
- [x] Convolution, shimmer and tape wear

## 4. Mixing, remixing and a first release

- [x] A compressor with character, resonance suppression, and amplifiers for guitar and bass
- [ ] Limiters with character, matched comparison, meters
- [x] Electric piano, organ, mallets, plucked strings and an FM synth, all modeled
- [ ] Bowed strings and winds, modeled
- [x] Mashups: matching key and beat, handing over, and splitting without a model
- [ ] Stem separation by instrument, if a model with suitable licensing can be found
- [ ] Sound packs to download
- [x] Installers, connecting an agent from inside the application, and templates

## First release

What is left before the program is announced, in this order.

**Playback without surprises**
- [x] Tracks keep sounding without a gap while devices with latency are added or taken away
- [x] No silence when a block takes too long
- [x] New songs have a limiter on the master, and a song that distorts at the output says so
- [x] Starting, stopping, jumping and looping without clicks, and changing settings that need a device prepared again
- [x] Changes of tempo, and freezing, checked for clicks
- [x] A song plays on when a keyboard or another sound card is connected, and a recording is finished first

**Every interaction**
- [x] Menus in the system's menu bar on a Mac
- [x] A clearer transport bar
- [x] Views in windows of their own, for several screens
- [ ] Dragging, snapping, scrolling and opening gone through view by view, with a song made by hand from nothing

**Hearing a song in numbers**, for agents, which can't listen
- [x] A song compared with a reference: tone, width, dynamics and loudness, at the same loudness
- [x] Measurements for each section, or for each bar, instead of one for everything
- [x] The tone of one track, and what each of its effects does to it
- [x] What is lost in mono and on small speakers, and from which track
- [x] Several versions of an edit measured in one call, without touching the project
- [x] Whether kick and bass cancel each other, and a delay for tracks that brings them together

**Plugins**
- [x] After a crash in a plugin the next start names it and offers to stop using it

**Sounds**
- [x] Patterns in 3/4 and 6/8
- [x] Drum kits that differ more: 25 drums to build them from, among them shakers, rides and crashes
- [x] A demo song that shows the instruments

**Installing**
- [ ] The Mac app signed and notarized
- [x] A disk image for Apple and Intel Macs, an installer for Windows, a package for Linux
- [x] Releases built from a tag, with the licenses of everything inside

## 5. Later

- [ ] A plugin that crashes while playing doesn't take the program with it ([plugin-processes.md](plugin-processes.md))
- [ ] Step effects, live grains, spectral effects
- [ ] Editing the notes of a recorded voice, chopping it by syllables, and formants in the sampler
- [ ] Numbers for single notes of a track: pitch, attack and tone as they sound
- [ ] Mixes with transitions between songs, and working to picture
- [ ] Finding a preset or settings that match a given sound
- [ ] A clip launcher, and MIDI clock and notes to hardware

VST2 is not planned: its license is no longer available.
