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

The program searches when it starts and with **Find plugins** or `plugin.scan()`, while work goes on. A second copy of
the program opens each new or changed file, one after the other. If a plugin takes that copy down or doesn't answer for a
minute, it is blocked and the search goes on with the next. Nothing is examined twice until its file changes.

Folders are the usual ones of each format, those in `CLAP_PATH`, `LV2_PATH` and `VST3_PATH`, and your own (`plugin.folder`).

## Blocked plugins

`read('plugins.blocked')` and "Folders and blocked plugins" in the library list them with the reason:

- it crashed or did not answer while it was examined;
- nothing in it could be loaded, for example because it is made for another system. For CLAP this comes with what the system says;
- it took the program down while a song loaded it. The next start opens the song without it.

`plugin.retry('name')` examines one again, and so does the search once its file has changed.

A song keeps the settings of a plugin that is missing or blocked, and says why. The sound passes a missing effect; a
missing instrument is silent. Either comes back with its settings as soon as a search finds it.

## What was tried

`daw_plugin_check` (see [CONTRIBUTING.md](../CONTRIBUTING.md)) loads a plugin, plays it, sets its parameters by name and back,
undoes, saves and opens the song, copies the plugin and bypasses it. With `--window` it also opens its window three times. On
Linux it ran over about 770 VST3, CLAP and LV2 plugins, and over the windows of about 25 of them, made with JUCE, DPF, iPlug2, VSTGUI, Qt, GTK and no framework at all: Surge XT, Dexed,
sfizz, Dragonfly Reverb, the Zam, DPF and mda plugins, Calf, LSP, x42, ZynAddSubFX, Geonkick, synthv1 and its siblings, and the
examples of the VST3 SDK and of iPlug2. Dexed, Surge XT, sfizz and Dragonfly were also played in the application, and changed,
copied, deleted and brought back meanwhile, and their windows used: two at once, dragged, resized, closed by a key, and undone.

Nearly all did everything. What was left:

| Plugin | What happens |
| --- | --- |
| Calf Wavetable (LV2) | Crashes in its own code with the first block of sound |
| x42 Stereo X-Fade (LV2) | Isn't loaded: it gives two inputs the same name, which JUCE can't connect |
| synthv1, samplv1 (LV2) | Can crash when they are removed, because a thread of their own goes on |
| mda Dynamics (VST3) | Starts a little different each time |
| VST3 plugins whose name isn't in Latin letters | JUCE may not find them again in their file, and says that they can't be loaded |
| Surge XT | Glides to a new macro value, and shows the values on the way |
| Kars, Nekobi and others by DPF (VST3) | Their 2048 stand-ins for MIDI controllers aren't saved, which is right |
| drumkv1, samplv1, synthv1, padthv1 (LV2) | Keep a few settings for themselves, such as the tuning |
| Samplers, vocoders and meters | Silent without a sample or a second input |

## What is not proven

Nobody has run these yet. Whoever has the system should try them first:

- **macOS:** everything. Above all Audio Units, which the second copy of the program examines (version 3 on a thread of its own);
  the Cocoa window of CLAP plugins; and loading plugins into the signed application, which needs the entitlements in
  `tools/mac/application.entitlements`.
- **Windows:** everything. Above all the window of CLAP plugins on a screen with scaling, and that a plugin that crashes while it is
  examined shows no box of the system. `VST3_PATH` can't hold a drive letter there, because JUCE splits it at each colon.
- **Plugins with a dongle or a license window**, which may take longer than the minute a search waits.
- Freezing tracks, which the program doesn't have yet.
