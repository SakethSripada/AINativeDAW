#pragma once

#include "model/Project.h"

/** Saving projects and opening them again. Message thread, except where it says otherwise. */
namespace daw::projectfile
{
inline constexpr const char* extension = ".spritz";
inline constexpr const char* pattern = "*.spritz;*.song";       // .song was the first, but another program's songs are called that too

inline bool isProject (const juce::File& file)      { return file.hasFileExtension ("spritz;song"); }

/** What a save writes: the project as it was at one moment, which nothing else refers to.
    Taking one is quick. Turning it into a file is not, and any thread may do that. */
struct Snapshot
{
    juce::ValueTree state;
    juce::ValueTree history {};         // what was done to the project, if that should be kept
};

/** The undo history is not affected. */
Snapshot capture (const Project&);

enum class Paths
{
    relative,       // files inside the project's folder are stored so that the folder can be moved
    absolute        // for a copy that is kept apart from the project
};

/** Any thread. Writes the whole file beside the old one, then swaps them, so a crash or a full
    disk leaves the old version. */
Status write (const Snapshot&, const juce::File&, Paths = Paths::relative);

/** Captures and writes before returning. */
Status save (const Project&, const juce::File&);

/** The history goes where the pointer says, if the file has one. */
Result<std::unique_ptr<Project>> open (te::Engine&, const juce::File&, juce::ValueTree* history = nullptr);

/** Files that devices refer to but that can't be found. */
std::vector<juce::File> missingFiles (const Project&);

/** Recorded sounds that instruments should play but that aren't installed. Each is a sentence that says which. */
std::vector<std::string> missingSounds (const Project&);
}
