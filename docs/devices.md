# Instruments and effects

What `help` says about each setting comes from the device itself. This page explains what isn't
obvious from there. [architecture.md](architecture.md) tells how devices are built and hosted.

## Synth

The id is `wavetable`; people see "Synth". Its voices, filters, envelopes, LFOs and connections live
in `src/dsp/synth` and know nothing about wavetables. An instrument derives from
`polysynth::SynthEngine`, adds its own settings with a `TableBuilder`, and supplies a `VoiceSound`
that makes the sound of one note. `src/dsp/devices/wavetable` is the first such instrument.

**Connections** are one text: `LFO 1 > filter1.cutoff 2oct, Envelope 2 > pitch 12st via Velocity
curve 30%`. An amount is in the unit of its target: octaves for frequencies, `x4` for times, dB for
levels, st or ct for pitch. `modN.amount` (0 to 200 %) scales connection N, so that a macro or
automation can fade it. `device.connect` and `device.disconnect` edit the text; an empty place keeps
the numbers of the others. These are the synth's own sources, which act on each note by itself. The
modulators of a track (`mod.add`) move settings of any device, but for all notes at once.

**Curves** are points as text: `0=-1 .25=1~.5 .5=.2_ 1=-1`. `~` bends the line after a point and `_`
holds its value. `PointCurve` reads them and `CurveEditor` draws them. An LFO plays one with the
shape Curve.

**Tables.** An oscillator plays `osc1.file` if it is set, then `osc1.formula`, then the built-in
`osc1.table`. A file holds cycles of 2048 samples, or says how long its cycles are, or is a held note
that is cut into cycles at its pitch. A formula starts with `partials:` (the level of harmonic h) or
`wave:` (the waveform at phase p, 0 to 1); x is the position in the table, 0 to 1. A number after the
word sets the frames, as in `partials 16: 1/h^(1+x)`. `device.saveTable` writes a table to a file.

Built-in tables are listed in `TableFormulas.h`. Projects save places in that list, so add only at
the end. Each table is built when it is first needed. The audio thread never waits: it asks a worker
and plays the previous table until the new one is ready. Offline rendering waits.

**Recorded sounds.** Next to its three oscillators the synth has two sources that play a sound: the
sample (`sample.*`), once, in a loop or back and forth, and the grains (`grain.*`), which cut short
pieces out of a place in the sound and lay them over each other. Each has a list of built-in sounds,
made in code by `FactorySounds` at middle C, so that presets need no files; `sample.file` and
`grain.file` take one of your own, whose original key is the `root`. Dropping a file on the drawing
does the same. With `grain.scan` at 0 the place stands still, which freezes a sound; an LFO on
`grain.position` wanders through it. Both run at the voices' rate, and their start, place, size,
density, pitch and level can be modulated for each note.

**Later parts.** Oscillator 3, the sample and the grains came after presets and projects existed. Their
settings, texts and modulation targets stand behind the older ones, and their random numbers come from
a branch of the voice's own, so that whatever doesn't use them sounds exactly as it did.

**Filters.** The state-variable types are clean. The ladder types saturate at their input, and whistle
in tune from about 95 % resonance. The diode types are ladders whose stages load each other: a softer
knee, and a resonance that comes late and squelches. The analog types are state-variable filters whose
loop gains energy near the top of the resonance; a saturation in the first integrator holds the whistle
at one level and squashes the resonance under loud notes. All of them are solved without a delay in
the loop, so a whistle is within 3 cents of the cutoff from 50 Hz to 10 kHz.

**DC.** Each voice loses its DC before its envelope, and the sum loses it once more, both at 2 Hz so
that the level and phase of a sub stay as they are.

## Recorded Instrument

The id is `instrument`. It plays a sound of a pack (`sound = core-piano/Concert Grand`) or an SFZ file
(`file`). [sounds.md](sounds.md) is about the packs. If a pack isn't on the machine, the device is
silent and says which pack is missing.

An SFZ file is first read by our own reader (`src/sampled`), which resolves includes and macros,
keeps every path inside the sound's folder, limits sizes and writes out one plain text. Only that text
reaches the player. The player always gets blocks of 64 samples, so the block size of the host never
changes the result; the device is 64 samples late and reports it. New sounds are loaded away from the
audio thread and faded in. Offline, the player waits for the disk instead of leaving a note out.

## Dynamics

Compressor, Multiband, Limiter, Clipper, Gate, Transient Shaper and De-esser.

- `EffectFrame` (`src/dsp/devices`) holds what stands around the signal path of an effect: clean
  input, meters, mix, output, bypass without a click, and a tap for drawing the sound. A device only
  writes its `processChunk`.
- A device that is a `HasWaves` can be drawn with `WaveHistory` (`src/ui/devices/displays`): the sound
  before in gray and after in color, with the change in level as a line.
- The Multiband's `kind` says how it takes the sound apart. Filters have no delay and turn the phase
  around the splits. Linear phase uses long symmetrical filters, whose bands add up to the sound itself,
  53 to 58 ms late. Splits below 40 Hz are gentler there. Dynamic EQ doesn't cut at all: a shelf at each split follows the difference between its
  neighbors, so at rest nothing is touched. It is gentler, and a solo there isn't complete.
- The Clipper's `link` turns both sides down by what the louder one loses.
- The De-esser's Spectral mode shares `SpectralGain` with the Resonance Suppressor. It takes out only the
  whistling tones between Low and High, and only while there is an S.
- Multiband and Clipper blend their own dry sound, because their crossovers turn the phase.
- The Clipper lets peaks pass the ceiling a little unless `strict` is on, which brings aliases back.
- The De-esser compares the highs with the whole sound, so it works the same at any level. Its filter
  is exactly transparent between two S sounds.
- `AntialiasedCurve` is a saturation curve without oversampling; `Waveshaper` adds that. The Clipper
  uses the curve twice between one step up and one step down, because going down in between brings
  aliases back.
- Instruments report how long they ring on in `tailSeconds()`. The Drum Synth works it out from its
  recipe, the 808 from its envelope.

## Modulation

One device with ten types: Chorus, Ensemble, Dimension, Flanger, Phaser, Vibrato, Tremolo, Harmonic
tremolo, Rotary and Doubler. The view shows only the settings that the type uses; the others keep
their values. At a mix of 100 % you hear the finished effect, with the original already inside where
it belongs. Rate and Length move chorus, ensemble, dimension, flanger and phaser; Pulse Rate and Pulse
Length move vibrato and the tremolos. Low Cut leaves the bass still. Through Zero lets the copy of the
flanger or doubler overtake the original; it adds 5 ms of latency and can't be automated. Otherwise
the latency is 8 samples.

## Crush

Lowers the bits and the sample rate. Smooth at 100 % adds only the overtones that belong to the chosen
rate; lower values add harsher ones. Clean Input first removes what is too high for the rate.
Logarithmic steps keep quiet sound. Follow Notes moves the rate with the notes, from middle C. A rate
of 48 kHz switches the sampling off. The latency is 10 samples.

## Step Effects

The id is `steps`. Six rows of numbers act in the song's time: volume, filter, pan, pitch, repeat and reverse.
Each row is a text, such as `volume = 100 0 60 .`, where a dot leaves a step alone. A row has 1 to 32 steps, and
rows of different lengths drift against each other. Which step plays follows from the song's position alone, so
a bar sounds the same after a seek and in a render. While the song stands still the sound passes unchanged.

Repeat plays the beginning of a step again within it. Reverse plays backward what came just before the step,
since what comes in it isn't known yet. Both read the same history of the song as the Time Gate, whose curves are
the tool for anything that bends time more freely. The device is 12 samples late, for its pitch shifter.

## Grain Delay

The id is `graindelay`. Echoes are made of short grains. `scatter` moves each a little further back and makes
their beat uneven; at 0 the rhythm of the sound stays. With `feedback` the grains are recorded again, so a pitch
of 12 semitones climbs an octave with every round. `freeze` stops the recording and goes on around one moment of
it. The loop saturates, so more than 100 % builds up without running away.

## Shifter

Shift moves all tones by the same number of hertz, Opposite moves the left side up and the right side
down, and Ring multiplies the sound with a carrier. Follow Notes adds the pitch of the last note.
Feedback shifts the result again on every round. The shift turns the phase of the sound, so with a mix
below 100 % notches wander through it at the speed of the shift: below 1 Hz that is the endless rising
or falling sweep. The output blocks DC, which a ring modulator makes at the pitch of its input. It
runs at twice the sample rate and reports the latency of that.

## Vocal

**Tune** brings a voice to the notes of the song's key. Retune 0 is the hard, stepped effect; 20 to 60 ms
stays natural. Humanize corrects held notes more slowly, and Flex leaves the pitch alone while it is
close. The Natural engine keeps the vowels and delays by 14 to 30 ms, depending on Range. Live delays by 5
to 13 ms, for singing through it, and moves the vowels with the pitch. Held notes can choose the pitch
instead of the key. Where there is no single clear pitch, the sound passes nearly as it is.

**Harmony** adds up to four voices. In Scale Steps, 2 is a third above and -3 a fourth below. Semitones
keeps a fixed distance. Played Notes gives held keys to the voices that are on. Loosen makes the voices
less alike, and Consonants keeps S sounds from piling up. It delays by 26 ms.

**Vocoder** makes a synth or a sidechained track speak. Bands is the classic sound with no delay. Mouth
follows the resonances of the voice, like a talk box, and delays by 16 ms. Until the first note arrives,
the built-in synth plays a chord in the song's key (Without Notes). Even Out lifts what is weak in the
played sound, and Consonants decides whether words are understood.

## Convolution Reverb

The id is `convolution`. A click sent through a space comes back as its response, and the device plays every
sound through that, with no latency. The spaces are not recordings: `src/dsp/impulse` works them out from the
size and walls of a room, the thickness of a metal sheet, the winding of a coil or the curve of a small
speaker. Each takes up to a second the first time it is used, away from the audio thread, and
`SpaceLibrary.h` lists them. Projects save places in that list, so add only at the end.

`file` plays an audio file instead: mono, stereo, or true stereo with four channels (left to left, left to
right, right to left, right to right). At most 10 seconds are used. Drop it on the drawing, which shows the
response as it is heard, one ear above the middle and the other below.

- Size stretches the response, so half the size is half as long and an octave brighter. Decay changes how fast
  it falls and leaves its start alone. Where a recording ends in noise, a longer decay doesn't lift the noise,
  and nothing is lifted above an even fall from the loudest place.
- `ImpulseShaper` gives every response the same loudness, measured with noise that has as much energy in each
  octave, so spaces can be compared at one setting of Mix.
- What changes the response itself (Space, Size, the decays, Attack, Length, Reverse) is worked out again on a
  worker and fades in when it is ready: at once for a small room, half a second later for a cathedral at a
  high sample rate. An export waits for it, so it always sounds the same.
- Drift makes the space up to 5 ms late, because it moves around a delay.

## Shimmer

Part of the Reverb. The tail is moved in pitch and goes through the reverb again, so each round is higher than
the one before. The reverb knows how much power its tail makes of steady sound (`Space::tailPower`) and turns
each round down by that: at 100 % a round comes back with at most 80 % of the power it left with, at any decay
and size, and nothing can run away. The dashed line in the drawing shows how long the tail lasts at most.

## Tape

Reel, Cassette and Record are three sets of constants of one signal path: record and play back, motor and
damage, noises. Its latency is about 6 ms, because pitch can only waver around a delay.

- Slower tape lifts the highs more before it records them, so they saturate first. Bias below 0 makes the
  particles stick, which roughens quiet sound; above 0 it erases highs and lowers distortion.
- Drive keeps a tone at -12 dBFS at its level. Quieter sound comes up and louder sound goes down.
- With Mix below 100 % the wavering sound meets a still one, which sweeps through it like a flanger.
- Wow at 100 % is 1.5 % of the speed, or 26 cents. A record turns 33 times a minute, and its scratches come
  round again with it.
- Noise Fades lets hiss, crackle and rumble stop a second after the sound, so that a track ends. Off, the
  device never becomes silent.

## Character Compressor

The id is `character`. Four models of old circuits, each with its own times, knee and harmonics (`GainCell`,
and `circuits` in `CharacterDevice.cpp`). They are named for the kind of part that turns the level down, and
imitate the behavior of that kind, not one unit. The Compressor is the one to take for exact times and clean
sound.

- Attack and Release go from the fastest to the slowest that the model can do, so at a ratio of 4:1,
  40 % is 87 microseconds with FET and 10 ms with Optical. A higher ratio is faster. The drawing says the times.
- All models listen to their own output. That loop is solved for each sample, without the delay that makes a
  real loop unstable at high ratios.
- Optical always lets go in two steps, and the second takes longer after a long loud passage. Auto Release
  gives the others something similar.
- Color adds harmonics that grow with the reduction. It leaves the reduction itself alone.

The Limiter is the one for masters: it measures true peaks, and shows short-term and integrated loudness and
the loudness range.

## Resonance Suppressor

The id is `resonance`. It compares each narrow band with the octave around it and turns down what sticks out,
for as long as it does (`spectral/SpectralGain`). So it acts the same at any level, and has no latency. The
first 15 ms or so of a harsh note pass before it reacts, and up to a tenth of a second in the lows, where it
has to listen longer to tell notes apart. Tolerance is how far something may stick out.
Detail changes how narrow the bands are, which makes the device start afresh.

Hear Removed plays exactly what is taken away, whatever Mix is. With a sidechain it listens to that track and
turns down here what sticks out there, which makes room for a voice among chords. In the drawing the gray line
is the sound that came in, the colored one what goes out, and what hangs from the top is taken away.

## Amplifier

The id is `amp`. Tight, one to four tubes, the tone controls, a power stage whose supply gives way, presence
and depth, and then a cabinet, which `impulse/CabinetBody` makes from the resonance of the cone, how it bends
and where the microphone stands. The models are kinds of amplifier, not single products.

- `ToneStack` is the passive network of three knobs that most guitar amplifiers have, worked out from its
  parts. It only takes away, and the knobs act on each other, so all of them in the middle isn't flat.
- Gain and Master change the distortion more than the loudness.
- The tubes run at 384 kHz (at a song rate of 48 or 96 kHz), which is most of what the device costs.
- `file` takes the place of the cabinet, up to 0.6 seconds of it. Cabinet at Off gives the bare amplifier.
- Gate listens to what comes in and closes behind the tubes, 50 ms after the sound has become too quiet.
