# Faces for the instruments and effects

A family look with a face of its own for each of eleven devices, drawn as real pictures at 200 %. This file
has the rules, sizes and colors to build them from. Everything is drawn with filled paths, strokes, linear and
radial gradients and copied images, the things `juce::Graphics` does itself.

## Look at these first

| Picture | Shows |
|---|---|
| `compare/program-window.png` | The program with new faces docked and the synth in its own window |
| `compare/program-rack.png` | The same without the window |
| `compare/family-windows.jpg`, `compare/family-rack.png` | All eleven side by side |
| `compare/<device>.png` | Today's panel next to the proposed docked panel, simple page and full page |
| `faces/<device>-simple.png`, `-full.png`, `-rack.png` | Each picture alone, 2 pixels per point |
| `ours/` | Every view of the program as it is now |

`<device>` is `synth bass808 drum sampler instrument eq compressor reverb delay saturator arp`.
The drawing code is in `mock/`: `kit.js` (frame, knobs, buttons, keys), `displays.js` (the live displays),
`faces.js` (layouts, with every coordinate in points). It uses only calls that translate one to one to JUCE,
so where this text leaves a number out, take it from there. `cd mock && node render.js [devices] [pages]`
draws again; `python3 mock/compare.py`, run from `ease/`, makes the comparison pictures.

The values, waveforms and meters in the pictures are examples. Nothing in them was recorded from the engine.
The numbers of sounds in the instrument's list are placeholders too.

## 1. What is wrong today

1. **All devices are one gray strip.** Same header, same 34 px knob, same small graph. With the color taken from
   the track, a reverb and a compressor on one track have even the same color. You must read the name.
2. **No hierarchy.** The compressor shows 21 controls of the same weight. Threshold looks as important as
   the sidechain's bell width.
3. **Displays are small and often empty.** The compressor's history is a black box until something plays. The
   recorded instrument shows a credit line where the instrument should be.
4. **The preset is a word, "Presets".** You can't see which one is loaded or step to the next.
5. **There is no larger view.** Everything has to fit in 300 px of height, so depth and overview fight.
6. **Seen while using it:** double-clicking an instrument in the browser with a group selected adds a track
   inside the group, but the Devices tab goes on showing "Beat has no devices yet". The new face never appears.
   Opening the new device must be part of adding it.

## 3. The common frame

Three forms of one face. All sizes in points at 100 %.

| Form | Size | When |
|---|---|---|
| Docked panel | 300 high, width by device (section 6) | In the chain, as today |
| Window, simple page | By device, 760 x 480 to 880 x 570 | Opens with the arrows icon, a double-click on the header, or when a device is added from the browser |
| Window, full page | Same size as the simple page | The Full button at the bottom left |

The window either floats or docks in place of the editor area. Same face in both. It never opens over the
control that opened it, opens on the monitor of the main window, and comes back where it was closed.

### Window header, 36 high

Left to right, vertically centered on 18:

| Item | Position | Look |
|---|---|---|
| Power | center x 18 | Icon 13, accent; `textOff` when off |
| Emblem | x 33, 20 x 20, radius 5 | Accent face with the device's glyph in `ink`; gray when off |
| Name | x 61 | `title` 13/600 |
| Preset bar | centered, 36 % of the width, at most 300 x 24, radius 6 | Sunk, fill `#141517`. Previous at +13, next at +31, line at +44, name `strong` at +54 with a chevron, heart at the right end |
| Compare | 44 x 22 | Two cells, A and B, the active one an accent face. Editing B leaves A alone; Alt-click copies the active one to the other |
| Undo, redo | 22 apart | Icon 13. The same history as the program, but only steps of this device |
| Size | text and chevron | 75, 100, 125, 150, 200 %; also by dragging the bottom right corner |
| Dock or float, close | 24 apart | Icon 13 |

If the header is narrower than 700, leave out redo, then undo, then the size.
A changed preset shows a small dot after its name. The chevron or the name opens the preset browser; the arrows
step through the list that was last shown there.

### Docked header, 30 high

Power (center x 15, icon 11.5), emblem (x 27, 18 x 18), name (x 51, `strong`), preset pill to the right end minus 50 (21 high, arrows at
both ends, name centered in `small`), window icon, menu. Undo, compare and favorite are in the menu.
Drag on the emblem or the name moves the device.

### Window footer, 36 high

A line of `rgba(0,0,0,.22)` 12 from each side, then:

- **Left, always:** the page switch, Simple and Full, 24 high. Remembered for each kind of device.
- **Right, always:** output meter 96 wide (two bars of 4), before it sliders of 104 x 20 with 8 between.
  Effects have Width (if they have it), Output, Mix, with **Mix always last**. Instruments have Level last.
  The arpeggiator, which has no sound of its own, shows the keys held now.

So nobody searches for the mix: it is in the same corner of every device.

### Space

- Edge to content 12 in a window, 8 in a docked panel. Between displays and between groups 10.
- Content starts 12 under the header. In a docked panel the display starts at y 38 and is 156 high.
- **Labels of one row stand on one line, whatever the size of the knobs.** Knobs of different size hang above it.

## 4. Colors and materials

### Accent of each device

| Device | Accent | Character | Knob cap | Plate |
|---|---|---|---|---|
| Synth | `#a68cff` | Landscape of waves at night | slate | plain, tint 9 % |
| 808 Bass | `#ff6a48` | Weight and heat | scallop | darker toward the bottom, 9 % |
| Drum Synth | `#f0cd4c` | Toy-like, to hit | candy | plain, 7 % |
| Sampler | `#ff86a8` | Tape and scissors | slate | plain, 8 % |
| Recorded Instrument | `#dcb27c` | A lit stage, wood | bone | wood grain, 10 % |
| Equalizer | `#5fcbe6` | Water, clear | slate | plain, 6 % |
| Compressor | `#b2d957` | Studio hardware | metal | brushed, 5 % |
| Reverb | `#b4c4ee` | A large space at dusk | halo | faint diagonal light, 8 % |
| Delay | `#5f9dff` | A bouncing ball | disc | plain, 8 % |
| Saturator | `#ff9c3c` | Glowing tubes | scallop | grille of dots, 8 % |
| Arpeggiator | `#dd7fe2` | Neon steps | candy | plain, 8 % |

The accent belongs to the **kind of device**, not to the track. The track's color stays on the track, its
clips and the chip at the top of the chain. That way one learns "violet is the synth" across projects, in the
browser, the picker, the mixer's slots and the window. None of the accents is `proposal`, which stays reserved for what an
agent proposes. Move `ParameterControl`'s arc color from `device.colour()` to the accent.

Further devices, in the same way: relatives share a hue and differ in glyph and display. Limiter, gate,
multiband, clipper, transient, de-esser: lime to green-gray hues near the compressor. Filter: near the equalizer. Crush: near the
saturator. Modulation, shifter: blue-violet between delay and reverb. Slicer: near the sampler. Chord, scale, humanize,
note echo: near the arpeggiator. Utility: neutral `#aeb0ae`.

### Derived colors

`mix (a, b, t)` is `a.interpolatedWith (b, t)`; `tint` is the percentage in the table above.

| Use | Color |
|---|---|
| Plate, top to bottom | `mix (raised, accent, tint)` to `mix (panel, accent, 0.45 * tint)` |
| Header, top to bottom | `mix (#3c4044, accent, .11)` to `mix (#303438, accent, .07)`, light line on top at 10 % white |
| Glass, top to bottom | `mix (#0d0e10, accent, .03)` to `mix (#101114, accent, .10)`; own colors for some displays, see 6 |
| Glow in the glass | Radial, accent at 8 to 26 %, to 0 at a radius of 62 % of the width, usually from below the lower edge |
| Accent face (chosen tile, cell, emblem) | `lighten (.10)` to `darken (.07)`, with `ink` on it |
| Group on the full page | Black at 16 %, radius 6, no outline |
| Group title | `smallStrong`, `mix (text2, accent, .35)` |
| Slider's value | Accent at 30 % |
| Modulation, in every device | `#ffb48a`: ring on the knob, LFO curves, the wave that sounds now |
| Reduction of level, in every device | `#ffb27a` |

**Bone still means "on"** for anything that isn't the device's own character: the page switch, tabs, On buttons.
The accent is for the values, the chosen character (Hall, Tube, Kick) and what sounds.

### Text

IBM Plex Sans as now. Two additions to `TextStyle`: `readout` 22/500 for the one number a display is about, and `tiny` 9/500
for the names on keys. `display` 17/500 is the readout of docked panels. No other sizes.

## 5. Parts

### Glass

The display of every device. Radius 7. Under it a rim 1 px larger, black at 55 % on top to white at 10 % at the
bottom, so it seems set into the plate. Inside, a shade of 16 % of the height, at most 26, from black at 34 % to nothing.
Text inside stands at least 9 from the edge. Labels over a drawing get a pill: 16 high, radius 4, `rgba(12,13,15,.72)`.

**Lit curve:** the same path stroked three times: 5 times the width at 9 %, 2.6 times at 18 %, then the line itself. That is
our glow. No blur anywhere.

**Handle:** circle of the radius r (3.5 to 5) in `select`, a rim of `deep` 1.3 wider, a halo of twice the radius at 16 %. Halo 26 % and radius + 1 on hover.

### Knobs

One mechanism (270 degrees, same drag, same fine drag, same reset), six caps.

| Size | Diameter | Arc | Label, value | Use |
|---|---|---|---|---|
| Hero | 82 to 94, docked 58 to 60 | 4.6, docked 3.4 | `strong`, `body` | The one control a device is about. At most one on a page |
| Large | 56 to 64 | 3.4 to 4.6 | `strong`, `body` | Simple page |
| Medium | 38 to 46 | 2.8 to 3.4 | `small`, `body` | Docked panel, roomy groups |
| Normal | 30 to 34 | 2.8 | `small`, `body` | Full page |

Label center 10 under the arc, value 14 under the label; from 56 on 12 and 14. Arcs of 56 and more have a faint
second arc under them, 2.4 times as wide at 16 %, with flat ends. The arc's track is `deep`. Two-sided settings fill from the middle.

Body radius: diameter / 2 minus the arc minus a gap of 1.8 (small), 2.8 (medium, large) or 4.2 (hero). Every cap but halo has two contact shades under it,
offset by 16 % and 8 % of the radius at 22 % and 32 % black.

| Cap | Body | Pointer |
|---|---|---|
| slate | Today's body with a second, flatter disc inside: `#5b6066` to `#34383c`, then `#4a4f54` to `#3c4044` | `select`, from .45 r to the rim |
| metal | `#f1f2f2` to `#6f7579`, a disc of .80 r with the gradient reversed, two light and two dark wedges, rings every 2.2 at 7 % black | `#17181a` |
| bone | `#fffaf0` to `#b7a888`, inside `#efe6d3` to `#d8cbb0`, a shallow bowl of .62 r | `#4a2f1c` |
| scallop | Nine hollows, depth 13 % of the radius: `#4b4542` to `#171514`, disc of .74 r on top. Turns with the value | `#f6e7cf`, long |
| candy | Accent face with a lighter rim | `ink` |
| halo | No body: accent from 20 to 5 % and a thin ring | White dot at .66 r |
| disc | `#30353c` to `#363c44` with a thin lit rim | Accent dot at .66 r |

All but scallop don't change when turned: keep one image per cap, size, state and accent in `ImageCache` and draw only arc and pointer.
Scallop repeats every 40 degrees, so 20 images cover it in steps of 2 degrees.

### Tiles

For the choice that gives a device its character: drum sounds, spaces, curves, orders. A picture and one word. At least 60 x 46, radius 6. Not chosen `#3b3f44` to `#33373b`;
chosen an accent face with `ink`. Up to nine; more go into a menu. Pictures are strokes of 1.7, never bitmaps.

### Keys

58 to 66 high in a window. White keys `#cfcac0` to `#efebe2`, black ones `#1b1c1f` to `#33363a`, 58 % of the width of a white key, 62 % of the height. Sounding keys are accent, from the mouse,
a keyboard, the piano roll or playback. Keys outside the sound's range are gray. The sampler marks the root with a dot.
Click plays; nearer the front edge is louder.

### Preset steps, compare, simple and full

- **Simple page:** the display, at most eight large knobs, at most one group of tiles. It has to answer "what does this do and what do I turn?"
- **Full page:** the same display, smaller, at the top; below it groups with a title that says what they are for. Every setting of the device is here. The window keeps its size.
- **Moving between them** (180 ms, ease out): the display changes its height and the knobs of the simple page travel to their group.
- **The docked panel is the simple page made smaller.** Nothing in it needs learning again. Settings that aren't on it are one click away.
- **Changed and hidden:** if something on the full page isn't at its default and matters to the sound, the word Full carries a small accent dot.

## 6. The devices

Width x height of the window; the width of the docked panel.

### Synth, 880 x 570; 460
**Display:** three linked pictures that follow the sound: Wave, Filter, Shape. 28 frames of the table in perspective, back to front, each filled with the glass's own colors so it hides what is
behind. The frame that sounds is `#ffb48a` and moves with the modulation. Drag it to change the position. The filter shows its curve now and, thin, how far modulation takes it. The shape has handles.
Glass `#0d0c12` to `#17142a`.
**Simple:** eight macros of the preset with their names; keys. A preset without macros gets a standard set: Brightness (cutoff), Motion (LFO 1 depth), Width (unison spread), Bite (resonance), Soft start (attack), Ring out (release), Space (level of the reverb behind it, else left out), Weight (sub level).
**Full:** two oscillators, two filters, movement, and the list "What moves what". Sub and Noise share the place of oscillator 2, Voice that of filter 2. "More" in an oscillator holds semitones, blend, warp type and amount from the other oscillator, phase, random, curve, position spread and warp spread.
Macros, velocity, pressure, wheel and the others are sources in "What moves what", which scrolls. Drag a source onto a knob to connect.

### 808 Bass, 880 x 570; 420
**Display:** one hit from strike to silence. Time runs as the power 1.9, so the first 50 ms are wide and the whole length still fits; labels show the real times. Filled wave from cream through orange to the accent, four outlines of 5.5 % opacity around it as weight.
A white line is the pitch falling, with a handle. Top right the note and its frequency. Glass `#120c0b` to `#1c100d`.
**Hero:** Length. **Simple:** Punch, Click, Harmonics, Drive, Tone, Slide; keys from C1.
**Full:** Pitch at the start, Level over time, Click, Body, Dirt, Slide, Notes.

### Drum Synth, 880 x 512; 400
**Display:** what a hit is made of: Snap (cream to orange), Body (accent), Noise (gray bars) on one time line, so the three knobs with the same names explain themselves. While you turn one, the others go to 40 %.
Next to it nine tiles for the sound and a pad to hit, louder toward the middle.
**Simple:** Length, Snap, Body, Noise, Bright, Drive, Pitch. **Full:** Sound, Pitch and place, Playing, Hit.

### Sampler, 880 x 570; 460
**Display:** the sample over the full width, peak in accent and average in white at 26 %. Start and end are white lines with a grip at the bottom, the loop a colored bar on top with light under it, unused parts gray, a line for each sounding note.
File, length and Load in a strip of 28 on top. An empty sampler says "Drop a sound here" over a faint outline and has the Load button.
**Simple:** three tiles, One-shot, Keys, Loop, then Start, Attack, Release, Brightness (cutoff; turns the filter on), Pitch, Glide; keys with the root. The tiles are combinations of `mode`, `voiceMode` and `loopMode`; if the settings match none, none is lit.
**Full:** Sample, Pitch, Slide and choke, Level over time, Filter over time, Filter, Pitch over time, LFO 1 and 2. Loop points are set in the display.

### Recorded Instrument, 880 x 570; 460
**Display:** a stage. The instrument is drawn as a vector from its family, lit from the middle; the strings of sounding notes light up. The mockup has the grand piano. Needed: upright electric piano, guitar and bass (a neck with strings and frets, code in `guitar()`),
bowed strings, brass, winds, voice, drum kit, mallets, and a plain "other". Until a drawing exists, use the family's glyph large at 12 % and the name.
**Left:** the sounds, by family, with search. The credit line moves to the info of the sound.
**Simple:** Tone, Touch (dynamics), Ring out (release), Soft start (attack), Humanize, then the sound's own controls, such as microphones, up to eight knobs in all; keys, gray outside the range.
**Full:** How it is played, Controls of this sound (up to 8), Tone and pitch, Voices, keys.
For this device the preset bar steps through sounds.

### Equalizer, 820 x 510; 480
**Display:** the graph fills the face. Words along the top (Sub, Bass, Low mids, Mids, Presence, Air) tell a beginner where to grab. Each band has a color and fills the area it changes at 15 %, the chosen one at 34 %; the sum is a white line of 2.1. The spectrum after is accent, before it a thin gray line.
Band colors: `#ff8f7a #ffc35c #b6dd6a #5fcbe6 #b79cff`, then again. Double-click adds a band, drag moves it, wheel changes the width.
**Simple:** a card for the chosen band: number, the word for its place and one line on what it does, shapes as pictures, Listen, Frequency, Gain, Width, Reacts. With no band, the card says "Double-click the graph to add a band".
**Full:** slope, side, what it hears, attack, release, automatic threshold (Alt-click Above), and the settings for the whole equalizer. The size of linear-phase blocks appears under Quality when that is chosen.

### Compressor, 760 x 480; 440
**Display:** before (gray), after (accent) and, hanging from the top, how much is turned down (orange). The threshold is a dashed line to drag. Beside it a dial whose scale spreads out the first decibels (power .62), because 1 to 6 dB is where one works, and the number.
Clean, Punch, Glue and Opto stand under the dial. Before anything played, the display shows the example of a drum loop at 30 % with "Play to see your sound".
**Hero:** Threshold. **Simple:** Ratio, Attack, Release, Makeup; Ducks to, Auto makeup, Auto release.
**Full:** adds the curve and Level, Time, What it listens to, Character.

### Reverb, 760 x 480; 420
**Display:** the space, seen from inside. Arches one behind the other: further away is later, marked with times. The light on them fades as the sound does, so a long decay lights the far end. Size sets their width, diffusion how many there are, early reflections are dots on the walls, movement lets them sway by at most 2 px.
Room has rectangles, Hall arches, Plate tilted sheets, Ambient rings. Each arch: a wide faint stroke and a thin bright one. Glass `#0c0e16` to `#161a2a` with warm light `#ffd9b0` in the distance.
**Hero:** Decay. **Simple:** four tiles, Size, Predelay, Brightness (high cut), Movement (depth), Duck.
**Full:** adds the decay of lows and highs as two curves, and Space, Decay of lows and highs, Character, Tone and movement.

### Delay, 760 x 480; 440
**Display:** echoes on a line with beats, left above, right below. The size is the level, the color goes from accent to violet as the high cut darkens them. A line joins them in the order they sound. When something plays, the ball that sounds now lights up. Glass `#0c0f17` to `#101728`.
The mockup shows ping-pong with equal steps; the real positions come from the device's own times.
**Hero:** Feedback. **Simple:** the mode, two large boxes with note values and arrows (Shift for free time in ms), Brightness, Blur (diffusion), Wobble (depth), Duck.
**Full:** Time, Echoes, Tone of the echoes, Movement and space.

### Saturator, 760 x 480; 420
**Display:** the wave before (gray) and after (glowing, white-hot where it is pressed flat) between two red zones that begin at the ceiling. With no sound it shows a test tone. Glass `#130d08` to `#1c120a`.
**Beside it:** eight curves as tiles with their real shape. **Hero:** Drive, with an arc from `#ffd27a` through `#ff9a3d` to `#ff4e2e`. **Simple:** Bias, Tone, Only above, Only below.
**Full:** adds the curve with a dot at the level now, and Curve, Amount, Distort only.

### Arpeggiator, 880 x 480; 480
**Display:** the notes it will play as blocks on 16 columns, with their names, velocity below, the sounding step lit. A tie is one longer block. Drawn notes come from `runNoteEffects` as today.
**Simple:** six tiles for the order, a large box for the speed (Even, Dotted, Triplet), Note length, Octaves, Swing, Loudness, Hold. **Full:** a row for the chosen step (next note, chord, one key, tie, rest; octave, velocity, strikes, chance), Order, Feel, Speed.

### Names that differ from the settings

The face says what one hears; `help` and automation keep the setting's name, and the tooltip shows both ("Brightness: high cut of the echoes").
Brightness = high cut or cutoff, Blur = diffusion, Wobble = modulation depth, Slide = glide, Ring out = release, Soft start = attack, Touch = dynamics, Width of a band = Q (shown in octaves if we want to go further), Looks ahead = lookahead.

## 7. Drawing quickly

Measured on this machine with JUCE's software renderer at 200 %, 80 paints each, other jobs running (`mock/timing/timing.cpp`). It redraws the main shapes of the displays, not the text and grids, so take the numbers as orders of magnitude.

| Display | Size | Everything each time | Without the glass |
|---|---|---|---|
| Synth, 28 frames | 440 x 300 | 12.6 ms | 0.2 ms for the bright line alone |
| 808 | 856 x 264 | 13.9 ms | 5.1 ms |
| Equalizer, 5 bands | 796 x 322 | 11.1 ms | 1.5 ms |
| Delay | 736 x 250 | 9.0 ms | 2.2 ms |
| Reverb | 736 x 250 | 8.6 ms | 1.8 ms |
| Compressor | 500 x 250 | 5.4 ms | 0.7 ms |
| The glass alone | 736 x 250 | 6.8 ms | copied from an image: 0.8 ms |

So the large radial gradient is what costs, not the curves. The rules that follow:

1. **Three layers.** (a) Plate, texture, glass, grid and labels: one image, drawn when size or density changes. (b) The shape from the settings: one image, drawn when a setting changes. (c) What moves: drawn each frame, only its own area marked for repaint.
2. **Aim for 3 ms a frame** for layer c of a window, copies included. By the table the delay comes to about 3 ms and the others stay below. The 808 and the landscape of the synth belong in layer b; only a line or the bright frame moves.
3. Animate only while showing, at the frame clock's rate, and stop when nothing sounds and the last picture has settled.
4. Reuse paths; keep curves at one point for every two pixels, 1500 points only for the wave of the 808.
5. Textures are drawn once and never reach 20 % contrast. Turn them off with the system's setting for more contrast.
6. Keep layers a and b with their view, not in `ImageCache`, whose 256 entries are for small things. A window of 880 x 570 at 200 % is 8 MB per layer; free them when it closes. Docked panels outside the visible part of the chain keep none.

## 8. Building it

1. `theme/Theme.h`: `struct DeviceLook { Colour accent; float tint; Cap cap; Texture texture; const char* glyph; }`, a table by device id. `TextStyle::readout` and `tiny`.
2. `theme/Surface.h`: `drawPlate`, `drawGlass`, `strokeLit`, `drawTile`, `drawEmblem`. `controls/Knob`: cap and accent as parameters, sizes 34, 44, 60, 88.
3. `devices/DeviceFrame`: header, preset bar, footer, compare, page switch, in both forms. `DevicePanel` becomes the docked form; the window uses it too. Compare needs two stored states of a device; favorites need a small file in the library.
4. `DeviceView` gets `display()`, `layoutSimple()`, `layoutFull()`, `layoutDocked()`. One display component is used in all three.
5. Order: frame with the compressor (display and dial exist in part), then equalizer, reverb, synth, then the rest. Devices without a face of their own use the frame, their accent, and today's body, so nothing waits.
6. `daw_ui_bench shots` should save the three forms of every device, and `daw_ui_bench devices` measure them, before and after.

Checks for each face: can someone tell the device without reading its name at 25 % size? Is there one obvious first thing to turn? Does every setting have a place on the full page? Does no text overlap at 75 % and with the longest preset name?

## 9. Still open

- Contrast, calculated for the light top of each plate: `text2` 5.0 to 5.5 and `ink` on every accent 6.4 or more, both good. `text3` is only 3.9 to 4.2, so on a plate use it for nothing that must be read; labels are `text2`. Text over glass and displays was judged by eye only.
- In the program pictures the tab bar still says "wavetable, 1 device": it was taken from today's program and only the faces were put in.
- The displays were judged as still pictures. How they feel in motion has to be tried in the program.
- Hover, focus, disabled and automated states are described by today's rules (ring by `FocusShape`, `textOff`, 55 % veil) and not drawn here.
- The faces of the other devices are only assigned a hue.
