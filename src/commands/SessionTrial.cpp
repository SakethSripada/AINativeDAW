#include "Session.h"

/** The part of Session that lets a sound be tried. The undo manager keeps an open transaction for it, on top of the
    last step and with what could be redone set aside, which is how it can vanish without a trace. */
namespace daw::commands
{
Status Session::tryOut (const Trial& what, const std::function<Status (Transaction&)>& change)
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (gesture) return Error { gesture->author + " is in the middle of a change; try again when it is finished" };
    if (content->track (what.track) == nullptr) return Error { "there is no " + Ref { Kind::track, what.track }.toString() };
    const te::TransportControl::ReallocationInhibitor rebuildOnce (content->edit().getTransport());

    if (tried && (! isTrialLast() || tried->what.track != what.track || tried->what.author != what.author))
        if (auto status = cancelTrial(); ! status) return status;
    const bool isFirst = ! tried;
    auto changes = isFirst ? std::vector<Change>() : takeTrialBack();

    if (isFirst)
    {
        tried.emplace();
        tried->before = TrackMemory (*content, what.track);
        tried->refCounters = content->refCounters();
    }

    tried->what = what;
    tried->change = change;
    auto& manager = content->undo();
    manager.beginNewTransaction (juce::String (juce::CharPointer_UTF8 (what.sound.c_str())));

    Transaction t (*content);
    auto status = change (t);
    if (status) status = checkTrial (t, what.track);
    if (status) status = t.finish();
    tried->didSomething = manager.getNumActionsInCurrentTransaction() > 0;

    if (status)
    {
        tried->changes = t.changes();
        changes.insert (changes.end(), t.changes().begin(), t.changes().end());
    }
    else
    {
        takeTrialBack();
        tried.reset();
    }

    forgetDroppedSteps();
    if (! changes.empty()) listeners.call ([&] (Listener& l) { l.projectPreviewed (changes); });
    return status;
}

/** Others can go on working meanwhile, so only the track may be touched: the rest couldn't be told apart from their work. */
Status Session::checkTrial (const Transaction& t, int number) const
{
    const auto* track = content->track (number);
    const auto isInside = [&] (const te::Track* owner) { return owner != nullptr && (owner == track || owner->isAChildOf (*track)); };

    for (auto& change : t.changes())
    {
        if (change.type == Change::Type::removed && ! content->exists (change.object)) continue;
        const auto [kind, object] = change.object;
        auto* modulator = kind == Kind::modulator ? content->modulator (object) : nullptr;
        const auto* device = kind == Kind::device ? content->device (object) : nullptr;
        const auto* owner = kind == Kind::track ? content->track (object) : device != nullptr ? device->getOwnerTrack()
                          : modulator != nullptr ? te::getTrackContainingModifier (content->edit(), modulator) : nullptr;
        if (track == nullptr || ! isInside (owner)) return Error { "trying a sound can't change " + change.object.toString() };
    }

    return Ok {};
}

/** While it is the last thing that was done. Everything is then as it was before the trial. */
std::vector<Change> Session::takeTrialBack()
{
    auto& manager = content->undo();

    // Someone else may have begun something that came to nothing. The transaction is closed then, and there was nothing
    // to redo, or the trial would have been set aside.
    if (manager.getNumActionsInCurrentTransaction() > 0) manager.undoCurrentTransactionOnly();
    else if (tried->didSomething)                        content->edit().undo();
    if (tried->didSomething) content->setRefCounters (tried->refCounters);
    tried->didSomething = false;

    std::vector<Change> reversed;
    for (auto change = tried->changes.rbegin(); change != tried->changes.rend(); ++change) reversed.push_back (change->reversed());
    tried->changes.clear();
    return reversed;
}

/** Something else is about to follow, so the trial takes its place in the history. */
void Session::settleTrial()
{
    if (! isTrialLast()) return;
    if (! tried->didSomething) return tried.reset();        // nothing to set back later

    Step step { currentRevision + 1, tried->what.author, "Try " + tried->what.sound, tried->changes };
    step.isTrial = true;
    tried->revision = step.revision;
    addStep (std::move (step));
}

Status Session::keepTrial()
{
    if (! tried) return Error { "no sound is being tried" };
    const auto kept = std::move (*tried);
    tried.reset();

    if (kept.revision == 0)
    {
        if (kept.didSomething) addStep ({ currentRevision + 1, kept.what.author, kept.what.sound, kept.changes });
        return Ok {};
    }

    const auto rename = [&] (auto& steps)
    {
        for (auto& step : steps)
            if (step.revision == kept.revision)
            {
                step.label = kept.what.sound;
                step.isTrial = false;
            }
    };

    rename (undoSteps);
    rename (history);
    record.rename (kept.revision, kept.what.sound);

    // A file from meanwhile holds the sound from before, so it isn't the same project any more.
    ++currentRevision;
    listeners.call ([&] (Listener& l) { l.projectPreviewed (kept.changes); });
    return Ok {};
}

Status Session::cancelTrial()
{
    if (! tried) return Ok {};
    if (gesture) return Error { gesture->author + " is in the middle of a change; try again when it is finished" };

    if (isTrialLast())
    {
        const te::TransportControl::ReallocationInhibitor rebuildOnce (content->edit().getTransport());
        const auto changes = takeTrialBack();
        tried.reset();
        if (! changes.empty()) listeners.call ([&] (Listener& l) { l.projectPreviewed (changes); });
        return Ok {};
    }

    const auto over = std::move (*tried);
    tried.reset();
    const auto done = transact ("Keep " + over.what.soundBefore, over.what.author, {}, [&] (Transaction& t) -> Status
    {
        over.before.setBack (t, over.after);
        return Ok {};
    }, {}, true);
    return done ? Status (Ok {}) : Status (done.error());
}

void Session::setTrialAside()
{
    Aside trial { tried->what, tried->change };
    if (cancelTrial()) aside = std::move (trial);
}

void Session::bringTrialBack()
{
    if (const auto trial = std::exchange (aside, {}))
        [[maybe_unused]] const auto again = tryOut (trial->what, trial->change);        // if it no longer can, the trial is over
}

void Session::beginPassingWork()
{
    cancelGesture();
    if (isTrialLast() && ! redoSteps.empty()) setTrialAside();
    content->undo().beginNewTransaction();
}

void Session::endPassingWork()
{
    content->undo().undoCurrentTransactionOnly();
    bringTrialBack();
}

juce::ValueTree Session::withoutTrial (juce::ValueTree state) const
{
    if (tried) tried->before.setBack (state, isTrialLast() ? TrackMemory (*content, tried->what.track) : tried->after);
    return state;
}
}
