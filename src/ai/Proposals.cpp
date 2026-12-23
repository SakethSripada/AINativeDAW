#include "Proposals.h"
#include "ai/ScriptParts.h"
#include <filesystem>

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

namespace fs = std::filesystem;

fs::path pathOf (const juce::File& file)
{
    const auto name = file.getFullPathName();
    return fs::path (reinterpret_cast<const char8_t*> (name.toRawUTF8())).lexically_normal();
}

bool isInside (const fs::path& file, const fs::path& folder)
{
    const auto relative = file.lexically_relative (folder);
    return ! relative.empty() && *relative.begin() != "..";
}

/** The path as written is checked first: following links in a network path would already
    connect to that computer. */
bool isAllowed (const juce::File& file, const juce::File& folder)
{
    if (! isInside (pathOf (file), pathOf (folder))) return false;

    std::error_code fileError, folderError;
    const auto realFile = fs::weakly_canonical (pathOf (file), fileError), realFolder = fs::weakly_canonical (pathOf (folder), folderError);
    return ! fileError && ! folderError && isInside (realFile, realFolder);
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

    auto outcome = session.run (proposal.script, options);
    if (! outcome) return outcome;

    // Listeners of the session may have changed the list, so look it up again.
    if (const auto still = findOpen (number))
    {
        (*still)->state = Proposal::State::accepted;
        (*still)->acceptedRevision = outcome->revision;
        changed();
    }

    return outcome;
}

Status Proposals::reject (int number)
{
    const auto found = findOpen (number);
    if (! found) return found.error();
    (*found)->state = Proposal::State::rejected;
    changed();
    return Ok {};
}

Session::ScriptOptions Proposals::optionsFor (const std::string& label, const commands::Author& author) const
{
    Session::ScriptOptions options { label, author };
    options.timeLimit = scriptTimeLimit;
    options.mayUseFile = [folders = sampleFolders] (const juce::File& file)
    {
        return std::any_of (folders.begin(), folders.end(), [&] (auto& folder) { return isAllowed (file, folder); });
    };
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
