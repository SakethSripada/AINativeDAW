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

## FM Synth

The id is `fm`. Eight operators turn each other's phase: `op1.from2` says how much operator 2 modulates 1,
`op1.feedback` how much 1 modulates itself, and `op1.output` how much of 1 is heard. Any of them can be
connected to any other, also in circles. `device.algorithm` and the menu above the picture connect them in
one of the usual ways and keep amounts that are set. In the picture, sound runs from left to right.

An amount is squared: 100 % turns the phase by up to two cycles (an index of 12.6), 50 % by half a cycle.
Feedback of 56 % is a saw, and more becomes noise. `brightness` scales all amounts and `times` all operator
envelopes after the attack, which makes both good for macros.

Each operator has an envelope with two falls: to the break level in the decay time and from there to the
sustain in the slope time. A note ends when all operators that are heard have faded. Envelope 1 of the
engine lies over everything and stays open until it is used.

An operator that modulates one with a higher number, or that is in a circle, arrives one and a half samples
late, always, so that opening and closing a circle makes no jump (`FmGraph`, `FmRender.cpp`). Where
sidebands would fold back into what one hears, the modulation is held back (`FmBandwidth.cpp`), so very high
notes are purer than the settings say. Waveforms that modulate others lose overtones above 5 kHz first.

A circle is so sensitive that the last bit of a gain changes its waveform after a while. Everything that moves
is therefore counted from the start of its ramp, not from where the host's block happens to begin. Once a note
that was let go has ended, what a filter still gives out fades within two seconds, even if it whistles.

**Notes at once.** Operators in a circle go sample by sample, which costs the most. So that no setting
takes more than a core, many connections allow fewer notes than `voices` asks for (`voiceLimit()`), and the
picture then says how many. The limit follows from the settings and the sample rate, never from the load, so a song
sounds the same everywhere. No preset comes near it.

## Drum Kit

The id is `kit`: a drum synth on each of 20 keys, those of the General MIDI drum map, so that a whole kit is
one sound on one track. `snare.length` is a setting of one drum, `velocity`, `variation`, `width` and `tune`
are those of all. Drums with the same `choke` number cut each other off. `src/dsp/devices/kit` only sends
notes to the drums, and those that are silent cost nothing.

The sound of a drum is one of 25 recipes (`src/dsp/devices/drum/DrumRecipe.cpp`), such as four kicks and four snares.
Projects know them by their number, so new ones go to the end; `families` says where they are shown.

Notes for a track that plays a kit are written and printed by the names of its drums, `kick: 1 3; hat: 1..4.5/.5`
(`src/commands/DrumLanes.h`), and the piano roll writes them on its keys.

In the factory kits, kicks, toms and congas are tuned to one note and its fourth and fifth. The drums are
leveled by how loud each hit is in its first tenth of a second: a snare is the reference, a kick 3 to 6 dB
above it, hats about 10 dB below.

## Modeled instruments

Electric Piano, Organ, and Mallets and Strings work out what happens in the instrument, so they need no
recordings. `src/dsp/struck` has what they share. `KeyedVoices` plays notes on keys of which each has one
string: striking a key again goes on with what still rings. `ModeBank` is a set of tones that a force sets
off, `ContactPulse` the push of a hammer, `NoiseBurst` a knock and `Amplifier` a tube with bass and treble.
Voices run at twice the sample rate where that is low, and settings move in steps of 32 samples that don't
depend on the host's blocks. Pressure and the modulation wheel add vibrato.

**Electric Piano** (`epiano`). A hammer sets off a bar that is held at one end. Its second mode, about seven
times as high, is the bell in the attack. All other overtones come from the pickup, because the field that
the end of the bar moves through isn't even. That is why a hard touch barks. With `pickupPosition` 0 the bar
swings right in front of the pole, and one hears the octave. The reed changes a charge instead of a field,
which has fewer highs and a stronger second overtone.

**Mallets and Strings** (`mallet`). `MalletModels.cpp` lists the modes of each instrument: how high, how
loud and how long. Bars follow the theory of beams, bells the tuning that founders use. Those of strings
follow from the note and the stiffness, up to 96 of them. A note loses the overtones that have died away,
so long notes cost little. Tubular bells have no tone at the note itself; one hears it because the others
fit it.

**Organ** (`organ`). The 91 wheels turn all the time and are tuned as their gears make them, up to two cents
off. A key joins its nine wheels wherever they are, one contact after the other, which is the click. A key
that is bent leaves the wheels. Percussion only speaks when no other key is down. The numbers of drawbars
are those that players write down: `888000000`. One drawbar at full drive folds nothing back above -110 dB up to
key 84; only the highest keys come up to -55 dB.

**Rotary Speaker** (`rotary`) is the cabinet that belongs to it, and an effect like any other. Horn and drum
turn the opposite way, and take their own time to change speed. The type Rotary of the Modulation device is
a simpler one.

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
- A device rests while it is silent (`src/dsp/core/Rest.h`), once it says in `settleSeconds()` how long
  what it remembers takes to settle. Say so only if `tests/devices/rest_test.cpp` shows that it comes back
  exactly as if it had never stopped, and let whatever moves by itself go on in `skip()`. The synth, the
  FM, the modeled keys, and effects that move or make noise don't rest.
- `daw_playback_bench song 50 4 128` plays 50 tracks made from the templates on four threads, and says what
  each kind of device costs. With `16 silent` at the end no track has notes.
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
