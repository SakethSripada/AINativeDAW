#pragma once

#include "Document.h"
#include "engine/Recovery.h"

namespace daw::app
{
/** Keeps a copy of one document's unsaved work for the case that the program crashes.

    Taking the copy happens on the message thread, so it waits until no drag is going on. Turning
    it into a file happens on the worker. */
class Autosave final : private juce::Timer
{
public:
    /** Given the copy that the document was recovered from, goes on using that one. */
    Autosave (Document&, Recovery&, std::optional<Recovery::Copy> recoveredFrom = {});

    /** At most this much work can be lost. 0 switches it off. */
    void setInterval (int seconds);
    static constexpr int usualInterval = 60;

    /** After a save: the copy goes, unless there are newer changes. */
    void documentSaved();

    /** The user has decided about the unsaved work, so nothing is left to recover. */
    void discard();

    std::function<void (juce::String)> onProblem;

private:
    Document& document;
    Recovery& recovery;
    std::optional<Recovery::Copy> copy;
    std::optional<int> copiedRevision;
    juce::uint32 lastCopy = 0;
    int interval = 0;
    bool isWriting = false, hasFailed = false;

    void timerCallback() override;
    void write();

    JUCE_DECLARE_WEAK_REFERENCEABLE (Autosave)
};
}
