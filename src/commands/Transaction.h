#pragma once

#include "model/Project.h"

namespace daw::commands
{
/** One thing that a command did, for histories, replies and conflict checks. */
struct Change
{
    enum class Type { added, removed, changed };

    Type type = Type::changed;
    Ref object;
    std::string property;               // for changed
    std::string before, after;          // short text; for added and removed, the object's name
    std::string part {};                // the "## title" in the script that it was made under

    Change reversed() const;
    std::string toString() const;
};

/** What a command works on. Commands change the project through its undo manager and
    record what they did here. Session creates one for each undo step. */
class Transaction
{
public:
    explicit Transaction (Project& p) : project (p) {}

    Project& project;

    /** Which files the author may use. Unset means any. */
    std::function<bool (const juce::File&)> mayUseFile;

    /** Where the author may write files, which someone with limits on what to read may nowhere do
        unless this allows it. */
    std::function<bool (const juce::File&)> mayWriteFile;

    /** Null if recordings of the song are to be made at once. */
    class Renders* renders = nullptr;

    /** The "## title" that the script is at, which every change is recorded under. */
    std::string part;

    void added (Ref);
    void removed (Ref);                 // before the object goes, while it can still be asked
    void changed (Ref, std::string property, std::string before = {}, std::string after = {});

    /** Something the caller should know but didn't ask about. */
    void notice (std::string);

    /** For work that undo doesn't take back, such as writing a file. It runs once everything else
        has succeeded, and never while a script is only being checked. If it fails, so does the step. */
    void whenDone (std::function<Status()>);
    Status finish() const;

    /** A file that was made for the project, and goes again if the step fails. */
    void madeFile (juce::File);
    void deleteFiles() const;

    const std::vector<Change>& changes() const          { return changeList; }
    const std::vector<std::string>& notices() const     { return noticeList; }

private:
    std::vector<Change> changeList;
    std::vector<std::string> noticeList;
    std::vector<std::function<Status()>> lastWork;
    std::vector<juce::File> files;
};

/** Sets a parameter as an undoable change. Tracktion's own setter bypasses undo. */
void setParameter (Transaction&, te::AutomatableParameter&, float value);

/** Makes a change undoable that has happened already, such as a knob turned in a plugin's own window. */
void recordParameter (Transaction&, te::AutomatableParameter&, float before);
}
