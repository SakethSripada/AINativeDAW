#include "Session.h"
#include "base/Text.h"
#include "commands/Properties.h"
#include "commands/ScriptRunner.h"

namespace daw::commands
{
Session::Session (std::unique_ptr<Project> p) : content (std::move (p)) {}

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
                                 return runScript (t, *statements, bindings, deadline);
                             });
    if (outcome) outcome->bindings = std::move (bindings);
    return outcome;
}

Status Session::setProperty (Ref ref, std::string_view name, const std::string& value, const Author& author)
{
    if (! content->exists (ref)) return Error { "there is no " + ref.toString() };
    const auto property = findProperty (*content, ref, name);
    if (! property) return property.error();

    const auto outcome = transact (property->name, author, {}, [&] (Transaction& t) { return commands::setProperty (t, ref, *property, value); });
    if (! outcome) return outcome.error();
    return Ok {};
}

Result<Session::Outcome> Session::transact (const std::string& label, const Author& author, std::optional<int> base,
                                            const std::function<Status (Transaction&)>& body)
{
    JUCE_ASSERT_MESSAGE_THREAD
    const te::TransportControl::ReallocationInhibitor rebuildOnce (content->edit().getTransport());
    auto& manager = content->undo();
    manager.beginNewTransaction (juce::String (juce::CharPointer_UTF8 (label.c_str())));

    Transaction t (*content);
    auto status = body (t);
    if (status && base) status = checkConflicts (t.changes(), author, *base);

    const bool didSomething = manager.getNumActionsInCurrentTransaction() > 0;

    if (! status)
    {
        if (didSomething)
        {
            // The first change already discarded what could have been redone.
            manager.undoCurrentTransactionOnly();
            redoSteps.clear();
        }

        return Error { status.error().message };
    }

    if (didSomething)
    {
        Step step { currentRevision + 1, author, label, t.changes() };
        redoSteps.clear();
        undoSteps.push_back (step);
        addToHistory (std::move (step));

        // The undo manager drops its oldest steps when it is full.
        const auto stored = (std::size_t) manager.getUndoDescriptions().size();
        if (undoSteps.size() > stored) undoSteps.erase (undoSteps.begin(), undoSteps.end() - (std::ptrdiff_t) stored);
    }

    return Outcome { currentRevision, t.changes(), t.notices(), {} };
}

Status Session::checkConflicts (const std::vector<Change>& changes, const Author& author, int base) const
{
    const auto unknown = [&] (const char* why) { return Error { "r" + std::to_string (base) + why + "; read the project again" }; };
    if (base < 0 || base > currentRevision)                        return unknown (" isn't a revision of this project");
    if (! history.empty() && base < history.front().revision - 1)  return unknown (" is too long ago to compare with");

    for (auto& step : stepsSince (base))
    {
        if (step.author == author) continue;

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
    history.push_back (std::move (step));
    if (history.size() > 1000) history.pop_front();
    const auto added = history.back();
    listeners.call ([&] (Listener& l) { l.projectChanged (added); });
}

Status Session::undo (const Author& author)
{
    if (undoSteps.empty()) return Error { "there is nothing to undo" };
    const auto step = undoSteps.back();
    if (author != "user" && step.author != author) return Error { "the last change, " + quoteText (step.label) + ", was made by " + step.author };

    content->edit().undo();
    undoSteps.pop_back();
    redoSteps.push_back (step);

    Step reversed { currentRevision + 1, author, "Undo " + step.label, {} };
    for (auto change = step.changes.rbegin(); change != step.changes.rend(); ++change) reversed.changes.push_back (change->reversed());
    addToHistory (std::move (reversed));
    return Ok {};
}

Status Session::redo (const Author& author)
{
    if (redoSteps.empty()) return Error { "there is nothing to redo" };
    const auto step = redoSteps.back();
    if (author != "user" && step.author != author) return Error { "the change to redo, " + quoteText (step.label) + ", was made by " + step.author };

    content->edit().redo();
    redoSteps.pop_back();
    undoSteps.push_back (step);
    addToHistory ({ currentRevision + 1, author, "Redo " + step.label, step.changes });
    return Ok {};
}

std::vector<Step> Session::stepsSince (int revision) const
{
    std::vector<Step> steps;
    std::copy_if (history.begin(), history.end(), std::back_inserter (steps), [=] (auto& s) { return s.revision > revision; });
    return steps;
}
}
