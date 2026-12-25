#include "Actions.h"
#include <map>

namespace daw::ui
{
const std::vector<ActionInfo>& allActions()
{
    using K = juce::KeyPress;
    constexpr auto ctrl = juce::ModifierKeys::commandModifier;
    constexpr auto shift = juce::ModifierKeys::shiftModifier;
    const auto key = [] (int code, int mods = 0) { return K (code, mods, 0); };

    // The first key is the one that is shown. On a Mac's own keyboard the F keys belong to the
    // system unless Fn is held, and a few of the others are taken by it too.
   #if JUCE_MAC
    constexpr bool onMac = true;
   #else
    constexpr bool onMac = false;
   #endif
    const auto view = [&] (int functionKey, int digit) { return onMac ? std::vector { key (digit, ctrl), key (functionKey) } : std::vector { key (functionKey), key (digit, ctrl) }; };

    static const std::vector<ActionInfo> actions {
        { Action::newProject,        "New",                  "File",    { key ('n', ctrl) } },
        { Action::openProject,       "Open...",              "File",    { key ('o', ctrl) } },
        { Action::save,              "Save",                 "File",    { key ('s', ctrl) }, true },
        { Action::saveAs,            "Save as...",           "File",    { key ('s', ctrl | shift) } },
        { Action::saveAsTemplate,    "Save as template...",  "File",    {} },
        { Action::collectFiles,      "Copy audio into project folder", "File", {}, true },
        { Action::locateFiles,       "Locate missing files...", "File", {} },
        { Action::exportAudio,       "Export...",            "File",    { key ('e', ctrl | shift) }, true },
        { Action::exportMidi,        "Export MIDI file...",  "File",    {} },
        { Action::settings,          "Settings...",          "File",    { key (',', ctrl) }, true },
        { Action::quit,              "Quit",                 "File",    { key ('q', ctrl) }, true },

        { Action::undo,              "Undo",                 "Edit",    { key ('z', ctrl) } },
        { Action::redo,              "Redo",                 "Edit",    { key ('z', ctrl | shift), key ('y', ctrl) } },
        { Action::cut,               "Cut",                  "Edit",    { key ('x', ctrl) }, true },
        { Action::copy,              "Copy",                 "Edit",    { key ('c', ctrl) } },
        { Action::paste,             "Paste",                "Edit",    { key ('v', ctrl) } },
        { Action::duplicate,         "Duplicate",            "Edit",    { key ('d', ctrl) } },
        { Action::remove,            "Delete",               "Edit",    { key (K::deleteKey), key (K::backspaceKey) } },
        { Action::selectAll,         "Select all",           "Edit",    { key ('a', ctrl) }, true },
        { Action::selectNone,        "Select none",          "Edit",    { key ('a', ctrl | shift) } },
        { Action::repeatTo16,        "Repeat the song to 16 bars", "Edit", {}, true },
        { Action::repeatTo32,        "Repeat the song to 32 bars", "Edit", {} },
        { Action::repeatTo64,        "Repeat the song to 64 bars", "Edit", {} },
        { Action::split,             "Slice at playhead",    "Edit",    { key ('e', ctrl) }, true },
        { Action::muteSelection,     "Mute clips or notes",  "Edit",    { key ('0'), key ('x') } },
        { Action::quantize,          "Quantize notes",       "Edit",    { key ('q') } },
        { Action::slideNotes,        "Slide notes",          "Edit",    { key ('s', shift) } },

        { Action::addTrack,          "Add sound...",         "Track",   { key ('t', ctrl | shift) } },
        { Action::addGroup,          "New group",            "Track",   {} },
        { Action::groupTracks,       "Group tracks",         "Track",   { key ('g', ctrl) } },
        { Action::addDevice,         "Add effect...",        "Track",   onMac ? std::vector { key ('f', ctrl | shift), key (K::F8Key) } : std::vector { key (K::F8Key), key ('f', ctrl | shift) }, true },
        { Action::duplicateTrack,    "Duplicate tracks",     "Track",   {}, true },
        { Action::renameTrack,       "Rename track",         "Track",   onMac ? std::vector { key ('r', ctrl | shift), key (K::F2Key) } : std::vector { key (K::F2Key) } },
        { Action::deleteTrack,       "Delete tracks",        "Track",   {} },
        { Action::muteTrack,         "Mute",                 "Track",   { key ('m') }, true },
        { Action::soloTrack,         "Solo",                 "Track",   { key ('s') } },
        { Action::armTrack,          "Ready to record",      "Track",   { key ('r', shift) } },
        { Action::showAutomation,    "Automation",           "Track",   { key ('a') } },
        { Action::freezeTrack,       "Freeze",               "Track",   {}, true },
        { Action::renderTrack,       "Render to a new track", "Track",  {} },
        { Action::showTouched,       "Automate the last control", "Track", { key ('a', shift) } },
        { Action::writeAutomation,   "Write automation while playing", "Track", { key ('w') } },
        { Action::previousTrack,     "Previous track",       "Track",   { key (K::upKey, ctrl) }, true },
        { Action::nextTrack,         "Next track",           "Track",   { key (K::downKey, ctrl) } },

        { Action::newSection,        "New section",          "Track",   { key ('m', shift) }, true },
        { Action::mixSongs,          "Mix songs...",         "Track",   {} },

        { Action::newPattern,        "New clip",             "Pattern", { key ('p', ctrl | shift) } },
        { Action::duplicatePattern,  "Duplicate pattern",    "Pattern", {} },
        { Action::renamePattern,     "Rename pattern",       "Pattern", {} },
        { Action::makeUnique,        "Make clips unique",    "Pattern", { key ('u', ctrl | shift) } },
        { Action::deletePattern,     "Delete pattern",       "Pattern", {}, true },

        { Action::play,              "Play or stop",         "Play",    { key (K::spaceKey) } },
        { Action::playFromSelection, "Play from selection",  "Play",    { onMac ? key (K::returnKey, shift) : key (K::spaceKey, ctrl) } },
        { Action::returnToStart,     "Return to start",      "Play",    { key (K::returnKey) } },
        { Action::record,            "Record",               "Play",    { key ('r'), key (K::spaceKey, shift) } },
        { Action::loop,              "Loop selection",       "Play",    { key ('l') }, true },
        { Action::loopClip,          "Loop this clip",       "Play",    { key ('.') } },
        { Action::loopSong,          "Loop the song",        "Play",    {} },
        { Action::metronome,         "Metronome",            "Play",    { key ('c') } },
        { Action::countIn,           "Count in",             "Play",    { key ('c', shift) } },
        { Action::keepPasses,        "Keep passes as takes", "Play",    {} },
        { Action::typingKeyboard,    "Typing keyboard",      "Play",    { key ('t', ctrl) } },

        { Action::showArrangement,   "Song",                 "View",    view (K::F5Key, '1') },
        { Action::showSteps,         "Steps",                "View",    view (K::F6Key, '2') },
        { Action::showNotes,         "Piano roll",           "View",    view (K::F7Key, '3') },
        { Action::showMixer,         "Mixer",                "View",    view (K::F9Key, '4') },
        { Action::showDevices,       "Sound and effects",    "View",    view (K::F10Key, '5') },
        { Action::toggleBrowser,     "Library",              "View",    { key ('b', ctrl) }, true },
        { Action::findInBrowser,     "Search the library",   "View",    { key ('f', ctrl) } },
        { Action::showReview,        "Proposals",            "View",    { key ('r', ctrl) } },
        { Action::showHistory,       "History",              "View",    { onMac ? key ('h', ctrl | shift) : key ('h', ctrl) } },
        { Action::toggleDock,        "Editors",              "View",    {}, true },
        { Action::ownWindow,         "In its own window",    "View",    { key ('d', ctrl | shift) } },
        { Action::nextView,          "Next view",            "View",    { key (K::tabKey, juce::ModifierKeys::ctrlModifier) } },
        { Action::previousView,      "Previous view",        "View",    { key (K::tabKey, juce::ModifierKeys::ctrlModifier | shift) } },
        { Action::zoomIn,            "Zoom in",              "View",    { key ('=', ctrl), key ('+', ctrl) }, true },
        { Action::zoomOut,           "Zoom out",             "View",    { key ('-', ctrl) } },
        { Action::zoomToSelection,   "Zoom to selection",    "View",    { key ('z') } },
        { Action::zoomToFit,         "Zoom to fit",          "View",    { key ('z', shift) } },

        { Action::showShortcuts,     "Keyboard shortcuts...", "Help", onMac ? std::vector { key ('/', ctrl), key (K::F1Key) } : std::vector { key (K::F1Key), key ('/', ctrl) } },
        { Action::openDemo,          "Open the demo song",   "Help",    {} },
        { Action::soundCredits,      "Sound credits...",     "Help",    {} },
        { Action::about,             "About SpritzDAW",      "Help",    {}, true },

        { Action::motionPace,        "Pace of motion",       "",        { key ('m', ctrl | juce::ModifierKeys::altModifier) } },
        { Action::maximizeSteps,     "Maximize steps",       "",        { key (K::F6Key, shift) } },
        { Action::maximizeNotes,     "Maximize piano roll",  "",        { key (K::F7Key, shift) } },
        { Action::maximizeMixer,     "Maximize mixer",       "",        { key (K::F9Key, shift) } },
        { Action::maximizeDevices,   "Maximize sound and effects", "",        { key (K::F10Key, shift) } },
        { Action::pointerTool,       "Pointer",              "",        { key ('v') } },
        { Action::drawTool,          "Draw",                 "",        { key ('p') } },
        { Action::paintTool,         "Paint",                "",        { key ('p', shift) } },
        { Action::sliceTool,         "Slice",                "",        { key ('k') } },
        { Action::toggleSnap,        "Snap to the grid",     "",        { key ('g') } },
        { Action::nudgeLeft,         "Move left",            "",        { key (K::leftKey) } },
        { Action::nudgeRight,        "Move right",           "",        { key (K::rightKey) } },
        { Action::nudgeUp,           "Move up",              "",        { key (K::upKey) } },
        { Action::nudgeDown,         "Move down",            "",        { key (K::downKey) } },
        { Action::octaveUp,          "Octave up",            "",        { key (K::upKey, shift) } },
        { Action::octaveDown,        "Octave down",          "",        { key (K::downKey, shift) } },
        { Action::shorter,           "Shorter",              "",        { key (K::leftKey, shift) } },
        { Action::longer,            "Longer",               "",        { key (K::rightKey, shift) } },
        { Action::foldToScale,       "Fold to scale",        "",        { key ('f') } },
        { Action::coarserGrid,       "Double grid",          "",        { key (']') } },
        { Action::finerGrid,         "Halve grid",           "",        { key ('[') } },
        { Action::acceptProposal,    "Accept proposal",      "",        { key (K::returnKey, ctrl) } },
        { Action::rejectProposal,    "Reject proposal",      "",        { key (K::backspaceKey, ctrl) } },
        { Action::hearProposal,      "Original or proposed", "",        { key ('b') } },
        { Action::nextChange,        "Next change",          "",        { key ('n') } },
        { Action::previousChange,    "Previous change",      "",        { key ('n', shift) } }
    };

    return actions;
}

const ActionInfo* findAction (Action a)
{
    for (auto& info : allActions()) if (info.action == a) return &info;
    return nullptr;
}

const char* areaOf (const ActionInfo& info)
{
    if (*info.menu != 0) return info.menu;

    switch ((int) info.action & 0xff00)
    {
        case 0x1400: return "Tools";
        case 0x1700: return "Clips and notes";
        case 0x1800: return "Proposals";
        default:     return "View";
    }
}

juce::StringArray keyWords (const juce::KeyPress& key)
{
    static const std::map<juce::String, juce::String> names { { "command", "Cmd" }, { "spacebar", "Space" }, { "cursor left", "Left" }, { "cursor right", "Right" }, { "cursor up", "Up" }, { "cursor down", "Down" } };
    auto words = juce::StringArray::fromLines (key.getTextDescription().replace (" + ", "\n"));

    for (auto& word : words)
        if (const auto name = names.find (word); name != names.end()) word = name->second;
        else word = word.substring (0, 1).toUpperCase() + word.substring (1);

    return words;
}

juce::String shortcutText (Action a)
{
    const auto* info = findAction (a);
    return info != nullptr && ! info->keys.empty() ? keyWords (info->keys.front()).joinIntoString (" ") : juce::String();
}

juce::String tooltipFor (Action a)
{
    const auto* info = findAction (a);
    return info != nullptr ? juce::String (info->name) + "\t" + shortcutText (a) : juce::String();
}
}
