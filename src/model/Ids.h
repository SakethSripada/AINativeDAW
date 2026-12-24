#pragma once

#include <juce_data_structures/juce_data_structures.h>

/** Properties and node types this application adds to Tracktion's edit tree.

    Node types carry a prefix because Tracktion reacts to its own names, such as
    NOTE and PATTERN, wherever they appear in the tree. */
namespace daw::ids
{
inline const juce::Identifier project     { "DAW_PROJECT" };
inline const juce::Identifier patterns    { "DAW_PATTERNS" };
inline const juce::Identifier pattern     { "DAW_PATTERN" };
inline const juce::Identifier lane        { "DAW_LANE" };
inline const juce::Identifier note        { "DAW_NOTE" };
inline const juce::Identifier sections    { "DAW_SECTIONS" };
inline const juce::Identifier section     { "DAW_SECTION" };

inline const juce::Identifier ref         { "dawRef" };         // on tracks, devices, patterns and clips
inline const juce::Identifier patternRef  { "dawPattern" };     // on clips
inline const juce::Identifier chanceLength { "dawChanceLength" };   // on patterns that were lengthened: the lengths they had, the last one first. See Patterns.cpp
inline const juce::Identifier chanceClip  { "dawChanceClip" };     // on clips cut off another: the clip whose chances they go on with
inline const juce::Identifier rootPitch   { "dawRoot" };        // on tracks
inline const juce::Identifier chokedBy    { "dawChoke" };       // on tracks: the id of the track that cuts them off

// Hearing only some tracks for a while, on the project: the numbers of those, and of the ones that were soloed before.
inline const juce::Identifier isolated    { "dawIsolated" };
inline const juce::Identifier solosBefore { "dawSolosBefore" };

// How notes are played off the grid. See model/Feel.h.
inline const juce::Identifier swing       { "dawSwing" };        // percent: on the project and patterns, and on tracks how much of it they take
inline const juce::Identifier swingStep   { "dawSwingStep" };    // on the project: ticks
inline const juce::Identifier groove      { "dawGroove" };       // on the project and patterns, as text
inline const juce::Identifier key         { "key" };             // on the project, as text

inline constexpr const char* devicePluginType = "dawDevice";       // Tracktion plugin type of every built-in device
inline const juce::Identifier deviceType  { "dawDeviceType" };   // which one it is

// Settings of a device that are text. Those that name a file are kept apart, so that whoever moves files
// finds them without knowing the device. Children of the device, with a property for each.
inline const juce::Identifier deviceTexts { "DAW_TEXTS" };
inline const juce::Identifier deviceFiles { "DAW_FILES" };      // whole paths

// On devices that take notes.
inline const juce::Identifier sensesFingers { "dawMpe" };        // every note has a channel of its own: from the keyboard, and to a plugin
inline const juce::Identifier bendRange   { "dawBendRange" };    // semitones

inline const juce::Identifier modulatorType   { "dawModulator" };   // on modulators: which one it is
inline const juce::Identifier modulatorCurve  { "dawCurve" };       // the cycle of a custom LFO, as text
inline const juce::Identifier modulatorValues { "dawSteps" };       // the values of steps, as text
inline const juce::Identifier macroNumber     { "dawMacro" };       // its place in the preset it came with, from 1

// On a track that plays an output of a plugin elsewhere. See model/PluginOutput.h.
inline const juce::Identifier outputOf      { "dawOutputOf" };      // the plugin's device number
inline const juce::Identifier outputNumber  { "dawOutput" };        // from 0

inline const juce::Identifier sample      { "dawSample" };       // on devices that play a file: its whole path

inline const juce::Identifier presetName  { "dawPresetName" };    // on devices: what was loaded, also if it was changed since

// On instruments: the sound they play, as the catalog has it. Kept beside the preset's name, because a recording can be
// a sound too, and because the preset or the pack may be missing where the project is opened. See commands/TrackSound.h.
inline const juce::Identifier soundId     { "dawSound" };
inline const juce::Identifier soundName   { "dawSoundName" };
inline const juce::Identifier soundKind   { "dawSoundKind" };     // "keys", or with what is said more closely "keys/organ"
inline const juce::Identifier namedBySound { "dawNamedBySound" }; // on tracks whose name nobody chose, so that it follows the sound

// On devices with a second state to compare with. See device.compare.
inline const juce::Identifier isInStateB  { "dawIsInStateB" };
inline const juce::Identifier otherState  { "dawOtherState" };    // the settings of the one that isn't heard, as JSON
inline const juce::Identifier otherPreset { "dawOtherPreset" };   // and its preset
inline const juce::Identifier otherSound  { "dawOtherSound" };     // and of an instrument the id, name and kind of its sound, one on each line

// On devices that a preset with several set up, so that they can be replaced and saved together.
inline const juce::Identifier presetChain       { "dawPresetChain" };          // the same number on each of them
inline const juce::Identifier startsPresetChain { "dawStartsPresetChain" };    // on the first

// On audio clips, beside what the engine keeps itself.
inline const juce::Identifier fileTempo   { "dawFileTempo" };    // beats per minute
inline const juce::Identifier isTempoAssumed { "dawIsTempoAssumed" };    // it is only what the song had
inline const juce::Identifier keepsPitch  { "dawKeepsPitch" };   // when the speed changes
inline const juce::Identifier stretch     { "dawStretch" };      // drums, voice or song; found out without it
inline const juce::Identifier handOver    { "dawHandOver" };     // on the equalizer of a handover; see MashupCommands
inline const juce::Identifier isFreeze    { "dawIsFreeze" };     // plays in place of what the track has; see RenderCommands
inline const juce::Identifier sendsMuted  { "dawSendsMuted" };   // on a send, while only what it goes to is rendered
inline const juce::Identifier fadesInOver  { "dawFadesInOver" };     // the fade of a clip is that of a crossfade, and goes with it
inline const juce::Identifier fadesOutOver { "dawFadesOutOver" };
inline const juce::Identifier isFrozen    { "dawIsFrozen" };     // on the track
inline const juce::Identifier restsFrozen { "dawRestsFrozen" };  // on clips and devices that a frozen track goes without
inline const juce::Identifier loops       { "dawLoops" };
inline const juce::Identifier fileBeats   { "dawFileBeats" };    // markers, as text
inline const juce::Identifier loopFrom    { "dawLoopFrom" };     // the part of the file that repeats, in seconds
inline const juce::Identifier playsReversedFile { "dawPlaysReversedFile" };     // only while exporting; see ReversedFiles
inline const juce::Identifier loopTo      { "dawLoopTo" };       // 0 for the end of the file

// Several recordings of one place. See model/ClipTakes.h.
inline const juce::Identifier takes       { "DAW_TAKES" };       // on audio clips, a child with one for each take
inline const juce::Identifier take        { "DAW_TAKE" };
inline const juce::Identifier takeClip    { "DAW_TAKE_CLIP" };   // its settings
inline const juce::Identifier takePatterns { "dawTakes" };       // on note clips: the patterns, as text

// Knobs of a MIDI controller, on the project. See model/ControlLinks.h.
inline const juce::Identifier controlLink  { "DAW_CONTROL" };
inline const juce::Identifier linkKnob     { "knob" };
inline const juce::Identifier linkTarget   { "target" };
inline const juce::Identifier linkProperty { "property" };

// What playback goes around, on the project. See model/SongLoop.h.
inline const juce::Identifier loopOn      { "loopOn" };
inline const juce::Identifier loopMode    { "loopMode" };
inline const juce::Identifier loopStart   { "loopStart" };       // set by hand, in ticks
inline const juce::Identifier loopEnd     { "loopEnd" };
inline const juce::Identifier loopClip    { "loopClip" };        // the clip, and a place in the pass of it
inline const juce::Identifier loopAt      { "loopAt" };

// How the song is looked at, on the project. See model/SongView.h.
inline const juce::Identifier songGrid    { "songGrid" };
inline const juce::Identifier cutsBelow   { "cutsBelow" };
inline const juce::Identifier movesAutomation { "movesAutomation" };
inline const juce::Identifier foldedGroups { "foldedGroups" };

inline const juce::Identifier name        { "name" };
inline const juce::Identifier color       { "color" };           // on sections
inline const juce::Identifier owner       { "owner" };
inline const juce::Identifier channel     { "channel" };
inline const juce::Identifier start       { "start" };
inline const juce::Identifier length      { "length" };
inline const juce::Identifier pitch       { "pitch" };
inline const juce::Identifier velocity    { "velocity" };
inline const juce::Identifier slide       { "slide" };
inline const juce::Identifier chance      { "chance" };
inline const juce::Identifier mute        { "mute" };
inline const juce::Identifier pan         { "pan" };
inline const juce::Identifier fine        { "fine" };
inline const juce::Identifier release     { "release" };
}
