# Plugins in a process of their own

Not built. This says what it would take, and what we recommend.

## The problem

A plugin runs inside the program. If it crashes while it is **examined** or **loaded**, the program copes: see
[plugins.md](plugins.md). If it crashes while it **plays**, or while somebody turns a knob in its window, the program goes with it.
The song is offered again at the next start from the last automatic copy, so what is lost is the work since then, and the moment.

Only a process of its own keeps a crash away from the program. Bitwig Studio and REAPER offer that as a choice.

## What it would take

A second program, as for the search, which loads one plugin and does nothing else. The engine sees an ordinary
`juce::AudioPluginInstance` in its place, as it does for CLAP (`src/plugins/clap`), so commands, automation, undo and saving stay as
they are. Between the two:

| Part | How | Difficulty |
| --- | --- | --- |
| Sound and notes | Shared memory for each plugin, and a signal each way that needs no lock and no allocation: a futex on Linux, an event on Windows, a semaphore on macOS | Medium. The audio thread waits for another process, so that process needs real-time priority, and the wait needs an end |
| Values and gestures | Queues in the same memory, with the sample they belong to | Small |
| Settings, presets, names, texts | Messages, as the search has. Texts of values are asked for often, so they have to be remembered here | Medium |
| Window | See below | Large |
| Crash | The program sees that the process has ended, passes the sound on (an instrument falls silent), says so in the notice bar, and offers to start the plugin again with its last settings | Small, and it is what all of this is for |

### Delay

There are two ways to hand over a block:

- **Wait for the answer in the same block.** No added delay, but every plugin costs two changes of process per block. We measured that
  with 2 channels of 512 samples on Linux: usually 0.03 ms, and 0.1 ms in the worst one of a hundred. Eight plugins in a row took 0.3 ms, and 0.5 ms in the worst one of a hundred. A block lasts 11.6 ms at 44.1 kHz. At 64
  samples it lasts 1.5 ms, and the same eight plugins would take a fifth of it before they have computed anything. On Windows and macOS
  nobody has measured it.
- **Take the answer of the block before.** The processes work side by side, and each plugin is late by one block. The engine makes up
  for it as for any delay, but not while somebody plays an instrument live.

We would wait in the same block, with an end to the wait: a plugin that misses it is passed over for that block. An export waits as long as
it takes.

### Windows

| System | What is possible |
| --- | --- |
| Linux | X11 lets one process put its window into another's. Plugins are shown that way already |
| Windows | One process can put a window into another's, but then both share the handling of mouse and keys: a plugin that hangs can freeze our window too. A window of the plugin's own that stays above ours avoids that |
| macOS | There is no public way to show another process's view in our window, except for Audio Units of version 3, which bring their own. The plugin's process has to open the window itself and keep it above ours |

So on Windows and macOS the second process would own the window, with the same header as ours. Keys that the plugin doesn't use, such as Space, have to
come back as messages.

### Formats

VST3, CLAP, LV2 and Audio Units of version 2 would all work the same way, because the second program hosts them with the code we have. Audio Units of
version 3 usually run in a process of their own already: macOS sees to that.

What gets harder: plugins that talk to other instances of themselves (many mixing suites, samplers that share their memory) can't do that across
processes, unless all plugins of a maker share one. Each process also takes memory of its own.

## Recommendation

**Build it as a choice for single plugins, not for all.** Keep plugins in the program by default: that is fastest, their windows behave best, and
instances can talk to each other.

1. Give each plugin the choice "In a process of its own", in its menu and as a command, remembered for that plugin on this computer.
2. Turn it on when a plugin has taken the program down, where today it is blocked: "It crashed the program. It now runs by itself." That
   is most of the gain, for the few plugins that need it.
3. Start on Linux, where windows are solved, with VST3 and CLAP; then Windows; then macOS, whose windows are the largest part.

Before that, one smaller step would help everybody: **note which plugin was being processed** when the program crashes, as is done while
plugins are loaded. The next start could then name it, instead of leaving people to guess.
