#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace daw::ui
{
/** Everything that has a menu row or a shortcut. The numbers identify saved key bindings, so
    existing ones must not change. */
enum class Action : int
{
    none = 0,

    newProject = 0x1001, openProject, save, saveAs, settings, quit, exportAudio, collectFiles, locateFiles, exportMidi, soundCredits, saveAsTemplate, showShortcuts, about,
    undo = 0x1101, redo, cut, copy, paste, duplicate, remove, selectAll, selectNone, repeatTo16, repeatTo32, repeatTo64,
    play = 0x1201, playFromSelection, returnToStart, loop, loopClip, metronome, record, countIn, typingKeyboard, loopSong, keepPasses,
    showArrangement = 0x1301, showSteps, showNotes, showMixer, showDevices, maximizeSteps, maximizeNotes, maximizeMixer, maximizeDevices, toggleDock,
    zoomIn, zoomOut, zoomToSelection, zoomToFit, showReview, showHistory, toggleBrowser, findInBrowser, nextView, previousView, mixSongs, ownWindow,
    pointerTool = 0x1401, drawTool, sliceTool, toggleSnap = 0x1405, paintTool,
    addTrack = 0x1501, addGroup, groupTracks, duplicateTrack, deleteTrack, renameTrack, muteTrack, soloTrack, previousTrack, nextTrack, addDevice, newSection, armTrack, showAutomation, freezeTrack, renderTrack, showTouched, writeAutomation,
    newPattern = 0x1601, duplicatePattern, renamePattern, deletePattern, makeUnique, split, muteSelection,
    nudgeLeft = 0x1701, nudgeRight, nudgeUp, nudgeDown, octaveUp, octaveDown, shorter, longer,
    quantize, foldToScale, finerGrid, coarserGrid, slideNotes,
    acceptProposal = 0x1801, rejectProposal, hearProposal, nextChange, previousChange,
    motionPace = 0x1902, openDemo
};

struct ActionInfo
{
    Action action;
    const char* name;
    const char* menu;                           // the menu it is listed in; empty for none
    std::vector<juce::KeyPress> keys;
    bool startsGroup = false;
};

/** All actions in menu order. */
const std::vector<ActionInfo>& allActions();
const ActionInfo* findAction (Action);

/** What the action is about: its menu, or for those in no menu one of a few more. */
const char* areaOf (const ActionInfo&);

/** The keys to press together, by the names on the user's keyboard: "Ctrl", "Shift", "U", or on a Mac "Shift", "Cmd", "U". */
juce::StringArray keyWords (const juce::KeyPress&);

/** The first shortcut, such as "Ctrl Shift U". Empty without one. */
juce::String shortcutText (Action);

/** A tooltip with the action's name and shortcut. */
juce::String tooltipFor (Action);
}
