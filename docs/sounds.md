# Sound packs

A pack is a folder with `pack.json`, SFZ files, samples and the licenses of its sources. A sound is
named `pack folder/Name`. The application looks for packs in `Sounds` in its settings folder;
`DAW_SOUNDS` names another folder, and `daw-headless` takes `--sound-packs <folder>`.

`sound.list('piano')` tells which sounds are installed. `sound.import([files], name='...')` makes a
pack of one SoundFont or of several samples: names like C#4, soft and rr2 say where a file belongs,
and otherwise its pitch is measured. Undo doesn't delete a pack.

Without a pack, a recorded instrument says that no sounds are installed. Its menu has "Show the folder
for sound packs", which makes the folder if needed. A SoundFont, an SFZ file or recordings can also be
dropped on it.

## Building the packs

Packs are built, not stored in git. `assets/sounds/<pack>.json` describes a pack and `<pack>.lock`
holds the SHA-256 of every source file.

```bash
python3 -I tools/sounds/build.py --tool build/tools/sounds/daw-sounds --out <folder> [pack ...]
```

This needs ffmpeg with Vorbis, NumPy and a connection to GitHub. Downloads are deleted as soon as they
are used. `build.py --lock <pack>` writes the checksums again after a source changes.

`daw-sounds check <folder> [words] [--step n]` plays each sound at five velocities and reports
silence, clipping, DC, clicks, wrong pitch, slow attacks and uneven keys. With `DAW_SOUNDS` set, the
tests and `daw_preset_gates` also measure the presets that use packs; without it they skip them with a
warning.

## Sources

| Sound | Source | License |
|---|---|---|
| Concert Grand | Versilian Community Sample Library | CC0 |
| Electric Piano | jRhodes3d by Jeff Learman | CC-BY-4.0, needs credit |
| Guitars, ukulele and bass | FreePats | CC0 |
| Steel guitar | GM acoustic guitar by Jeff Learman | CC0 |
| Studio Kit | Virtuosity Drums by Versilian Studios and Karoryfer Samples | CC0 |
| General sounds (`gm-basic`) | MS Basic | MIT |
| Starter drums | rendered from our own devices | CC0 |

Each pack carries its license texts and credits, and the device shows them.

`gm-basic` is a conversion with rough spots: the check flags 120 of its 192 sounds, mostly for slow
attacks and pitch readings.
