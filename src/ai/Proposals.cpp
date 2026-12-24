#include "Proposals.h"
#include "ai/AllowedFolders.h"
#include "commands/RenderJobs.h"
#include "ai/ScriptParts.h"

namespace daw::ai
{
using commands::Session;

namespace
{
constexpr std::size_t maxClosed = 50;

const char* describe (Proposal::State state)
{
    return state == Proposal::State::accepted ? "accepted" : "rejected";
}
}

Proposals::Proposals (Session& s) : session (s) {}

Result<Proposal> Proposals::create (const std::string& script, const std::string& label, const commands::Author& author, std::optional<int> base)
{
    if ((int) open().size() >= maxOpen)
        return Error { "there are " + std::to_string (maxOpen) + " open proposals already; the user has to decide about some, or reject your own" };

    auto options = optionsFor (label, author);
    options.mode = Session::Mode::check;
    const auto outcome = session.run (script, options);
    if (! outcome) return outcome.error();

    const auto statements = script::parse (script);
    if (! statements) return statements.error();

    Proposal p;
    p.number = ++lastNumber;
    p.label = label;
    p.script = script;
    p.author = author;
    p.base = base.value_or (session.revision());
    p.parts = partsOf (*statements);
    p.changes = outcome->changes;
    p.notices = outcome->notices;
    list.push_back (p);

    changed();
    return p;
}

Result<Session::Outcome> Proposals::accept (int number, std::set<std::string> parts)
{
    const auto found = findOpen (number);
    if (! found) return found.error();
    const auto proposal = **found;

    auto options = optionsFor (proposal.label, proposal.author);
    options.base = proposal.base;

    if (! parts.empty())
    {
        const auto statements = script::parse (proposal.script);
        if (! statements) return statements.error();
        const auto selected = withNeededParts (*statements, std::move (parts));
        if (! selected) return selected.error();
        options.groups = *selected;
    }

    // What has to be recorded first is accepted once that is done.
    if (commands::RenderJobs::isNeededFor (proposal.script))
    {
        auto status = session.renderJobs().start (proposal.script, options, [this, number, alive = std::weak_ptr<bool> (isAlive)] (const auto& outcome)
        {
            if (outcome && ! alive.expired()) markAccepted (number, outcome->revision);
        });
        if (! status) return status.error();
        Session::Outcome now;
        now.revision = session.revision();
        if (session.renderJobs().isBusy()) now.notices.push_back (proposal.name() + " is being rendered and applies once that is done");
        return now;
    }

    const auto outcome = session.run (proposal.script, options);
    if (outcome) markAccepted (number, outcome->revision);
    return outcome;
}

/** Listeners of the session may have changed the list, so it is looked up again. */
void Proposals::markAccepted (int number, int revision)
{
    const auto still = findOpen (number);
    if (! still) return;
    (*still)->state = Proposal::State::accepted;
    (*still)->acceptedRevision = revision;
    changed();
}

Status Proposals::reject (int number)
{
    const auto found = findOpen (number);
    if (! found) return found.error();
    (*found)->state = Proposal::State::rejected;
    changed();
    return Ok {};
}

Status Proposals::renew (int number)
{
    const auto found = findOpen (number);
    if (! found) return found.error();

    auto options = optionsFor ((*found)->label, (*found)->author);
    options.mode = Session::Mode::check;
    const auto outcome = session.run ((*found)->script, options);
    if (! outcome) return outcome.error();

    (*found)->base = session.revision();
    (*found)->changes = outcome->changes;
    (*found)->notices = outcome->notices;
    changed();
    return Ok {};
}

std::optional<std::string> Proposals::conflictIn (const Proposal& p, const std::optional<std::string>& part) const
{
    auto changes = p.changes;
    if (part) std::erase_if (changes, [&] (auto& c) { return c.part != *part; });
    if (const auto status = session.checkConflicts (changes, p.author, p.base); ! status) return status.error().message;
    return {};
}

Session::ScriptOptions Proposals::optionsFor (const std::string& label, const commands::Author& author) const
{
    Session::ScriptOptions options { label, author };
    options.timeLimit = scriptTimeLimit;
    options.mayUseFile = [folders = sampleFolders] (const juce::File& file) { return isInAny (folders, file); };
    options.mayWriteFile = [folders = exportFolders] (const juce::File& file) { return isInAny (folders, file); };
    return options;
}

std::vector<Proposal> Proposals::open() const
{
    std::vector<Proposal> result;
    std::copy_if (list.begin(), list.end(), std::back_inserter (result), [] (auto& p) { return p.state == Proposal::State::open; });
    return result;
}

const Proposal* Proposals::find (int number) const
{
    const auto p = std::find_if (list.begin(), list.end(), [=] (auto& x) { return x.number == number; });
    return p != list.end() ? &*p : nullptr;
}

Result<Proposal*> Proposals::findOpen (int number)
{
    const auto p = std::find_if (list.begin(), list.end(), [=] (auto& x) { return x.number == number; });
    if (p == list.end())                    return Error { "there is no proposal p" + std::to_string (number) };
    if (p->state != Proposal::State::open)  return Error { p->name() + " was already " + describe (p->state) };
    return &*p;
}

void Proposals::setPermission (Permission p)
{
    if (currentPermission == p) return;
    currentPermission = p;
    changed();
}

void Proposals::changed()
{
    auto closed = list.size() - open().size();
    std::erase_if (list, [&] (auto& p) { return p.state != Proposal::State::open && closed > maxClosed && closed-- > 0; });
    listeners.call ([] (Listener& l) { l.proposalsChanged(); });
}
}
