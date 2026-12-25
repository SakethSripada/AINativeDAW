# Plugins

Plugins of others work beside the built-in devices: in the library, in commands and for agents ([agents.md](agents.md)).

## What is supported

| Format | Linux | macOS | Windows |
| --- | --- | --- | --- |
| VST3 | tried | tests | tests |
| CLAP | tried | tests | tests |
| Audio Unit 2 and 3 | | tests, with two of Apple's own | |
| LV2 | tried | tests | tests |

"Tried" means with many real plugins. "Tests" means that only the project's own tests ran there, with small plugins made for them.
[Below](#what-is-not-proven) is what to look at first. VST2 is not supported, since its license is no longer given out.

- **Parameters** by the plugin's own names and texts, also for automation and modulation.
- **Windows** of the plugin's own. What is done in them becomes steps that can be undone.
- **Automation** by moving a knob in the plugin's window while the song plays, with **Write** on.
- **Presets**: programs that have names, `.vstpreset` files, and own ones (`plugin.savePreset`).
- **Freezing** a track with plugins.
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

## When a plugin doesn't show up

1. **Look again.** Open **Plugins** in the library and choose **Look for new plugins**, below the makers. While it looks, the library
   says how far it is and which plugin it is at.
2. **Search for part of its name or its maker.** A product that is installed in several formats is listed once.
3. **See whether it is blocked.** Choose **Folders and blocked plugins**, just below. If any are blocked, the menu ends with how many,
   and lists them with the reason. Choose one to try it again.
4. **Check where it is installed.** If your plugin is in a folder of your own, choose **Also look in a folder...** in the same menu.
   The usual places are:

   | | VST3 | CLAP | LV2 |
   | --- | --- | --- | --- |
   | macOS | `/Library/Audio/Plug-Ins/VST3` | `/Library/Audio/Plug-Ins/CLAP` | `/Library/Audio/Plug-Ins/LV2` |
   | Windows | `C:\Program Files\Common Files\VST3` | `C:\Program Files\Common Files\CLAP` | `C:\Program Files\Common Files\LV2` |
   | Linux | `~/.vst3`, `/usr/lib/vst3` | `~/.clap`, `/usr/lib/clap` | `~/.lv2`, `/usr/lib/lv2` |

   On macOS the same folders in your home folder count too. Audio Units need no folder: macOS itself knows them.
5. **Check what kind it is.** VST2 plugins (`.dll`, `.vst`) and those for 32-bit systems can't be used. Ask the maker for a VST3, CLAP or
   Audio Unit.

What the reasons mean:

| It says | What helps |
| --- | --- |
| it is made for ... and not for this system | Install the version for your system. On a Mac with an Apple chip it has to be made for that |
| there is no program in it | The installation is incomplete. Install it again |
| words of the system, such as a missing library | Install what it names, or the plugin again |
| crashed, or didn't answer | Open it once in the maker's own program, if there is one: it may wait for a license. Update it, then try it again |
| crashed this program | Update it, then try it again. Your songs keep its settings meanwhile |

## Blocked plugins

`read('plugins.blocked')` and **Folders and blocked plugins** in the library list them with the reason:

- it crashed or did not answer while it was examined;
- nothing in it could be loaded, with the reason. LV2 bundles without a plugin are passed over, since many only hold presets;
- it took the program down while a song loaded it. The next start opens the song without it;
- it took the program down later, and you chose not to use it any more.

`plugin.retry('name')` examines one again, and so does the search once its file has changed.

A song keeps the settings of a plugin that is missing or blocked, and says why. The sound passes a missing effect; a
missing instrument is silent. The program says which are missing when the song is opened. Either comes back with its settings
as soon as a search finds it.

A plugin that crashes while the song **plays**, or in its window, still takes the program down. The next start says which one it
was, lets you stop using it, and offers the song again from its last automatic copy.
[What it would take to change that](plugin-processes.md).

## What was tried

`daw_plugin_check` (see [CONTRIBUTING.md](../CONTRIBUTING.md)) loads a plugin, plays it, sets its parameters by name and back,
undoes, saves and opens the song, copies the plugin and bypasses it. With `--window` it also opens its window three times. On
Linux it ran over about 770 VST3, CLAP and LV2 plugins, and over the windows of about 25 of them, made with JUCE, DPF, iPlug2, VSTGUI, Qt, GTK and no framework at all: Surge XT, Dexed,
sfizz, Dragonfly Reverb, the Zam, DPF and mda plugins, Calf, LSP, x42, ZynAddSubFX, Geonkick, synthv1 and its siblings, and the
examples of the VST3 SDK and of iPlug2. Dexed, Surge XT, sfizz and Dragonfly were also played in the application, and changed,
copied, deleted and brought back meanwhile, and their windows used: two at once, dragged, resized, closed by a key, and undone.
Surge XT and ZamComp went the whole way of a song: found at the first start, added from the picker, automated from their windows,
saved as presets, frozen, saved, closed with a window open, recovered after the program was ended, and opened without ZamComp.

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

The tests pass on all three systems, but nobody has used plugins of other makers on macOS or Windows. Whoever has the system
should try these first:

- **macOS:** Audio Units and VST3 plugins of other makers, above all Audio Units of version 3; the window of a CLAP plugin; and loading
  plugins into the signed application, which needs the entitlements in `tools/mac/application.entitlements`.
- **Windows:** the window of a CLAP plugin, above all on a screen with scaling and when it moves to another one; and that a plugin that
  crashes while it is examined shows no box of the system. `VST3_PATH` can't hold a drive letter there, because JUCE splits it at
  each colon.
- **On both:** the tests that use the whole application, among them the one in which a plugin takes it down, only run on Linux.
- **Plugins with a dongle or a license window**, which may take longer than the minute a search waits.
