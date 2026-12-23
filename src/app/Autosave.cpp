#include "Autosave.h"

namespace daw::app
{
Autosave::Autosave (Document& d, Recovery& r, std::optional<Recovery::Copy> recoveredFrom)
    : document (d), recovery (r), copy (std::move (recoveredFrom)), lastCopy (juce::Time::getMillisecondCounter())
{
    if (copy) copiedRevision = document.session().revision();
}

void Autosave::setInterval (int seconds)
{
    interval = seconds;
    if (interval > 0) startTimer (500);
    else              stopTimer();
}

void Autosave::documentSaved()
{
    if (! document.hasChanges()) discard();
}

void Autosave::discard()
{
    if (copy) recovery.remove (*copy);
    copy.reset();
    copiedRevision.reset();
    lastCopy = juce::Time::getMillisecondCounter();
}

void Autosave::timerCallback()
{
    const bool isDue = juce::Time::getMillisecondCounter() - lastCopy >= (juce::uint32) interval * 1000;
    if (! isDue || isWriting || ! document.hasChanges() || copiedRevision == document.session().revision()) return;
    if (document.session().isInGesture() || juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) return;
    write();
}

void Autosave::write()
{
    if (! copy) copy = recovery.newCopy();
    copy->name = document.name();
    copy->original = document.file();
    copiedRevision = document.session().revision();
    lastCopy = juce::Time::getMillisecondCounter();
    isWriting = true;

    recovery.write (*copy, projectfile::capture (document.session().project()), [self = juce::WeakReference (this)] (const Status& status)
    {
        if (self == nullptr) return;
        self->isWriting = false;

        // Tried again after the usual interval, but said once.
        if (! status) self->copiedRevision.reset();
        if (const bool hadFailed = std::exchange (self->hasFailed, ! status); ! status && ! hadFailed && self->onProblem)
            self->onProblem ("Autosave isn't working: " + juce::String (juce::CharPointer_UTF8 (status.error().message.c_str())));
    });
}
}
