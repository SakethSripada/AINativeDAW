# Sound packs

A pack is a folder with `pack.json`, SFZ files, samples and the licenses of its sources. A sound is
named `pack folder/Name`.

The application brings its own packs. They are in `Contents/Resources/Sounds` of the Mac bundle, or in
`Sounds` beside the program. A person's own packs are in `Sounds` in the settings folder. If both have a
pack of the same name, the application's is listed, and sounds that only the person's copy has are still
found by name. Imports only write to the person's folder. `DAW_SOUNDS` names one folder that is used
instead of both, and `daw-headless` takes `--sound-packs <folder>`.

`pack.json` marks a sound with `"rough": true` if it is uneven or not quite in tune. Such sounds are
listed last. Credits use the keys `license` and `licenseFile`; the former British spelling is still read.
Help > Sound credits... shows all credits.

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

## Putting the packs into the application

The packs are one archive among the files of the release `sounds-1`. `cmake/Sounds.cmake` holds its name
and SHA-256.

- `-DDAW_SOUND_ARCHIVE=<file>` uses an archive on this machine.
- `-DDAW_FETCH_SOUNDS=ON` gets it from the release with `gh`, which has to be signed in.

Without either, the application is built without recorded instruments.

The pack `starter-drums` is made during the build by `daw-sounds starters`: drums, 808s and effect sounds from
our presets, and a loop of each ready pattern in 4/4 (`tools/sounds/Starters.cpp`).

A pack with a folder `Loops` or `One-shots` is listed in the library under Samples. A project names such a file by its
pack, as in `pack:starter-drums/Loops/...`, so that it is found on another computer.

To change the packs, build them, then run `build.py --out <folder of packs> --archive sounds-2.zip`. It
prints the checksum. Upload the file to a new release and change the name and checksum in
`cmake/Sounds.cmake`.

## Sources

| Sound | Source | License |
|---|---|---|
| Concert Grand | Versilian Community Sample Library | CC0 |
| Electric Piano | jRhodes3d by Jeff Learman | CC-BY-4.0, needs credit |
| Guitars, ukulele and bass | FreePats | CC0 |
| Steel guitar | GM acoustic guitar by Jeff Learman | CC0 |
| Studio Kit | Virtuosity Drums by Versilian Studios and Karoryfer Samples | CC0 |
| General sounds (`gm-basic`) | MS Basic | MIT |
| Starter samples | rendered from our own devices | CC0 |

Each pack carries its license texts and credits, and the device shows them.

`daw-sounds check` ends with the names of the rough and the broken sounds. A sound is broken if it clicks,
clips, is silent or jumps by more than 6 dB from one key to the next, between keys 36 and 96 at velocity 80
or more. `assets/sounds/gm-basic.json` lists both kinds: 28 sounds are left out and 106 of the other 164
are marked rough. Strings Slow is uneven too, but stays because a preset plays it.
