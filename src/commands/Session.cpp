#include "Session.h"
#include "base/Text.h"
#include "commands/Properties.h"
#include "commands/RenderJobs.h"
#include "commands/ScriptRunner.h"

namespace daw::commands
{
namespace
{
/** For the log: a script, and which of its parts ran if some were left out. */
std::string whatRan (const std::string& source, const std::set<std::string>& groups)
{
    std::string parts;
    for (auto& g : groups) parts += (parts.empty() ? "# only: " : ", ") + g;
    return parts.empty() ? source : parts + "\n" + source;
}

const Error recordingInProgress { "a recording is running; stop it first" };
Error gestureInProgress (const Author& author)      { return { author + " is in the middle of a change; try again when it is finished" }; }
}

Session::Session (std::unique_ptr<Project> p, int first) : content (std::move (p)), firstRevision (first), currentRevision (first) {}
Session::~Session() = default;

RenderJobs& Session::renderJobs()
{
    if (jobs == nullptr) jobs = std::make_unique<RenderJobs> (*this);
    return *jobs;
}

std::string Session::Outcome::toString() const
{
    std::string text = "r" + std::to_string (revision) + " ok, " + std::to_string (changes.size()) + (changes.size() == 1 ? " change" : " changes");
    const char* separator = " | ";

    for (auto& [name, ref] : bindings)
    {
        text += separator + name + "=" + ref.toString();
        separator = " ";
    }

    for (auto& n : notices) text += "\n" + n;
    return text;
}

Result<Session::Outcome> Session::run (const std::string& source, const ScriptOptions& options)
{
    Deadline deadline;
    if (options.timeLimit) deadline = std::chrono::steady_clock::now() + *options.timeLimit;

    auto statements = script::parse (source);
    if (! statements) return statements.error();

    if (! options.groups.empty())
        std::erase_if (*statements, [&] (auto& s) { return options.groups.count (s.group) == 0; });

    if (statements->empty()) return Error { "the script has nothing to run" };
    if (auto status = checkScript (*content, *statements, deadline); ! status) return status.error();

    if (options.mode == Mode::check)
    {
        Session copy (content->createCopyForChecking());
        auto applied = options;
        applied.mode = Mode::apply;
        applied.base.reset();
        auto outcome = copy.run (source, applied);
        if (outcome) outcome->revision = currentRevision;
        return outcome;
    }

    Bindings bindings;
    auto outcome = transact (options.label.empty() ? "Edit" : options.label, options.author, options.base,
                             [&] (Transaction& t)
                             {
                                 t.mayUseFile = options.mayUseFile;
                                 t.mayWriteFile = options.mayWriteFile;
                                 t.renders = options.renders;
                                 return runScript (t, *statements, bindings, deadline);
                             }, whatRan (source, options.groups));
    if (outcome) outcome->bindings = std::move (bindings);
    return outcome;
}

Status Session::setProperty (Ref ref, std::string_view name, const std::string& value, const Author& author)
{
    if (! content->exists (ref)) return Error { "there is no " + ref.toString() };
    const auto property = findProperty (*content, ref, name);
    if (! property) return property.error();

    const auto label = property->name == "name" ? std::string ("Rename") : "Set " + property->name;
    const auto outcome = transact (label, author, {}, [&] (Transaction& t) { return commands::setProperty (t, ref, *property, value); });
    if (! outcome) return outcome.error();
    return Ok {};
}

Result<Session::Outcome> Session::transact (const std::string& label, const Author& author, std::optional<int> base,
                                            const std::function<Status (Transaction&)>& body, const std::string& script, bool isTrial)
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (gesture) return gestureInProgress (gesture->author);

    if (isTrialLast())
    {
        // What fails must leave what could be redone, and the undo manager can only bring that back if nothing stands before it.
        if (! redoSteps.empty()) return withoutTrialMeanwhile ([&] { return transact (label, author, base, body, script, isTrial); });
        tried->after = TrackMemory (*content, tried->what.track);
    }

    const te::TransportControl::ReallocationInhibitor rebuildOnce (content->edit().getTransport());
    auto& manager = content->undo();
    manager.beginNewTransaction (juce::String (juce::CharPointer_UTF8 (label.c_str())));

    Transaction t (*content);
    auto status = body (t);
    if (status && base) status = checkConflicts (t.changes(), author, *base);
    if (status) status = t.finish();

    const bool didSomething = manager.getNumActionsInCurrentTransaction() > 0;

    // Without the trial then, so that undoing it doesn't bring back a track with a sound that nobody chose.
    if (status && tried && content->track (tried->what.track) == nullptr)
    {
        manager.undoCurrentTransactionOnly();
        if (auto over = cancelTrial(); ! over) return over.error();
        return transact (label, author, base, body, script, isTrial);
    }

    if (! status)
    {
        // This also brings back the steps that could be redone, which the first change had set aside.
        if (didSomething) manager.undoCurrentTransactionOnly();
        t.deleteFiles();
        forgetDroppedSteps();
        return Error { status.error().message };
    }

    if (didSomething)
    {
        settleTrial();
        Step step { currentRevision + 1, author, label, t.changes(), script };
        step.isTrial = isTrial;
        addStep (std::move (step));
    }

    return Outcome { currentRevision, t.changes(), t.notices(), {} };
}

void Session::addStep (Step step)
{
    redoSteps.clear();
    undoSteps.push_back (step);

    forgetDroppedSteps();
    addToHistory (std::move (step));
}

/** The undo manager drops its oldest steps when it is full. */
void Session::forgetDroppedSteps()
{
    const auto stored = (std::size_t) content->undo().getUndoDescriptions().size() - (isTrialLast() && tried->didSomething ? 1 : 0);
    if (undoSteps.size() > stored) undoSteps.erase (undoSteps.begin(), undoSteps.end() - (std::ptrdiff_t) stored);
}

//==============================================================================
Status Session::beginGesture (const std::string& label, const Author& author)
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (gesture) return gestureInProgress (gesture->author);

    if (isTrialLast())
    {
        tried->after = TrackMemory (*content, tried->what.track);
        settleTrial();
    }

    gesture.emplace (label, author, *content);
    content->undo().beginNewTransaction();
    return Ok {};
}

Status Session::updateGesture (const std::vector<PropertyValue>& values)
{
    return previewGesture ([&] (Transaction& t) -> Status
    {
        for (auto& [ref, name, value] : values)
        {
            if (! content->exists (ref)) return Error { "there is no " + ref.toString() };
            const auto property = findProperty (*content, ref, name);
            if (! property) return property.error();
            if (auto status = commands::setProperty (t, ref, *property, value); ! status) return status;
        }

        return Ok {};
    });
}

Status Session::previewGesture (const std::function<Status (Transaction&)>& body)
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (! gesture) return Error { "no gesture has begun" };

    auto changes = revertGesture();
    Transaction t (*content);
    auto status = body (t);

    if (status)
    {
        gesture->changes = t.changes();
        changes.insert (changes.end(), t.changes().begin(), t.changes().end());
    }
    else
    {
        revertGesture();
    }

    listeners.call ([&] (Listener& l) { l.projectPreviewed (changes); });
    return status;
}

/** Puts the project back as it was at begin, ready for the next update. */
std::vector<Change> Session::revertGesture()
{
    auto& manager = content->undo();
    if (manager.getNumActionsInCurrentTransaction() > 0) manager.undoCurrentTransactionOnly();
    manager.beginNewTransaction (juce::String (juce::CharPointer_UTF8 (gesture->label.c_str())));
    content->setRefCounters (gesture->refCounters);

    std::vector<Change> reversed;
    for (auto change = gesture->changes.rbegin(); change != gesture->changes.rend(); ++change) reversed.push_back (change->reversed());
    gesture->changes.clear();
    return reversed;
}

void Session::commitGesture()
{
    if (! gesture) return;
    const auto label = gesture->label;
    const auto author = gesture->author;
    const auto changes = std::move (gesture->changes);
    gesture.reset();

    // A drag that ends where it began leaves nothing to undo.
    if (content->undo().getNumActionsInCurrentTransaction() > 0) addStep ({ currentRevision + 1, author, label, changes });
}

void Session::cancelGesture()
{
    if (! gesture) return;
    const auto changes = revertGesture();
    gesture.reset();
    if (! changes.empty()) listeners.call ([&] (Listener& l) { l.projectPreviewed (changes); });
}

Status Session::canCompareWith (int base) const
{
    const auto unknown = [&] (const char* why) { return Error { "r" + std::to_string (base) + why + "; read the project again" }; };
    if (base < firstRevision || base > currentRevision)            return unknown (" isn't a revision of this project");
    if (! history.empty() && base < history.front().revision - 1)  return unknown (" is too long ago to compare with");
    return Ok {};
}

Status Session::checkConflicts (const std::vector<Change>& changes, const Author& author, int base) const
{
    if (auto status = canCompareWith (base); ! status) return status;

    for (auto& step : stepsSince (base))
    {
        if (step.author == author || step.isTrial) continue;

        for (auto& theirs : step.changes)
            for (auto& ours : changes)
                if (theirs.object == ours.object && (theirs.property == ours.property || theirs.type == Change::Type::removed
                                                              || ours.type == Change::Type::removed))
                    return Error { step.author + " changed this in r" + std::to_string (step.revision) + ": " + theirs.toString()
                                     + ". Read it again before changing it" };
    }

    return Ok {};
}

void Session::addToHistory (Step step)
{
    currentRevision = step.revision;
    record.add (step);
    history.push_back (std::move (step));
    if (history.size() > 1000) history.pop_front();
    const auto added = history.back();
    listeners.call ([&] (Listener& l) { l.projectChanged (added); });
}

bool Session::isRecording() const     { return content->edit().getTransport().isRecording(); }

Status Session::undo (const Author& author)
{
    if (gesture) return gestureInProgress (gesture->author);
    if (isRecording()) return recordingInProgress;
    finishChanges();

    if (isTrialLast() && tried->didSomething)
    {
        // To whoever tries it, the sound is the last thing that was done. To everyone else it isn't there.
        if (author != tried->what.author) return withoutTrialMeanwhile ([&] { return undo (author); });
        return cancelTrial();
    }

    if (undoSteps.empty()) return Error { "there is nothing to undo" };
    const auto step = undoSteps.back();
    if (author != "user" && step.author != author) return Error { "the last change, " + quoteText (step.label) + ", was made by " + step.author };

    if (! content->undo().canUndo()) return Error { "the change can't be undone any more" };

    if (tried && tried->revision == step.revision) tried.reset();
    content->edit().undo();
    undoSteps.pop_back();
    redoSteps.push_back (step);

    Step reversed { currentRevision + 1, author, "Undo " + step.label, {} };
    for (auto change = step.changes.rbegin(); change != step.changes.rend(); ++change) reversed.changes.push_back (change->reversed());
    reversed.isReversal = true;
    reversed.isTrial = step.isTrial;
    record.setUndone (step.revision, true);
    addToHistory (std::move (reversed));
    return Ok {};
}

Status Session::redo (const Author& author)
{
    if (gesture) return gestureInProgress (gesture->author);
    if (isRecording()) return recordingInProgress;
    finishChanges();
    if (redoSteps.empty()) return Error { "there is nothing to redo" };
    const auto step = redoSteps.back();
    if (author != "user" && step.author != author) return Error { "the change to redo, " + quoteText (step.label) + ", was made by " + step.author };
    if (isTrialLast()) return withoutTrialMeanwhile ([&] { return redo (author); });

    if (! content->undo().canRedo()) return Error { "the change can't be redone any more" };

    content->edit().redo();
    redoSteps.pop_back();
    undoSteps.push_back (step);
    Step repeated { currentRevision + 1, author, "Redo " + step.label, step.changes };
    repeated.isReversal = true;
    repeated.isTrial = step.isTrial;
    record.setUndone (step.revision, false);
    addToHistory (std::move (repeated));
    return Ok {};
}

std::vector<Step> Session::stepsSince (int revision) const
{
    std::vector<Step> steps;
    std::copy_if (history.begin(), history.end(), std::back_inserter (steps), [=] (auto& s) { return s.revision > revision; });
    return steps;
}
}
