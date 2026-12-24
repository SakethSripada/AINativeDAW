# Plugins

Plugins of others work beside the built-in devices: in the browser, in commands and for agents ([agents.md](agents.md)).

## What is supported

| Format | Linux | macOS | Windows |
| --- | --- | --- | --- |
| VST3 | tried | not tried | not tried |
| CLAP | tried | not tried | not tried |
| Audio Unit 2 and 3 | | not tried | |
| LV2 | tried | not tried | not tried |

"Not tried" means that the code is there and was checked against the documentation, but nobody has run it with
real plugins. [Below](#what-is-not-proven) is what to look at first. VST2 is not supported, since its license is no longer given out.

- **Parameters** by the plugin's own names and texts, also for automation and modulation.
- **Windows** of the plugin's own. What is done in them becomes steps that can be undone.
- **Presets**: programs, `.vstpreset` files, and own ones (`plugin.savePreset`).
- **Sidechain**, and **outputs** on tracks of their own (`device.output`), which go on when the plugin's track is muted.
- **Slides, fine tuning and pan of single notes** with `mpe=on`, for plugins that understand MPE.
- **Delay** is made up for, and reported again when a plugin changes it.
- **Export** faster than real time; the plugin is told that it is not playing live.

A plugin in several formats is listed once: VST3 before CLAP, Audio Unit and LV2. `device.add(t1, 'surge clap')`
takes another one. A song keeps the format it was made with, since formats can't read each other's settings.

## Searching

The program searches when it starts and with **Look for new plugins** or `plugin.scan()`, while work goes on. A second copy of
the program opens each new or changed file, one after the other. If a plugin takes that copy down or doesn't answer for a
minute, it is blocked and the search goes on with the next. Nothing is examined twice until its file changes.

Folders are the usual ones of each format, those in `CLAP_PATH`, `LV2_PATH` and `VST3_PATH`, and your own (`plugin.folder`).

## Blocked plugins

`read('plugins.blocked')` and "Folders and blocked plugins" in the library list them with the reason:

- it crashed or did not answer while it was examined;
- nothing in it could be loaded, for example because it is made for another system;
- it took the program down while a song loaded it. The next start opens the song without it.

`plugin.retry('name')` examines one again, and so does the search once its file has changed.

A song keeps the settings of a plugin that is missing or blocked. It is silent and says why, and comes back with
its settings as soon as a search finds the plugin.

