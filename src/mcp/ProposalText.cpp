#include "ProposalText.h"
#include "base/Text.h"

namespace daw::mcp
{
namespace
{
std::string summary (const ai::Proposal& p)
{
    std::string text = p.name() + " " + quoteText (p.label) + " by " + p.author + ", written for r" + std::to_string (p.base) + ", ";

    switch (p.state)
    {
        case ai::Proposal::State::open:      text += "open"; break;
        case ai::Proposal::State::accepted:  text += "accepted in r" + std::to_string (p.acceptedRevision); break;
        case ai::Proposal::State::rejected:  text += "rejected"; break;
    }

    if (! p.parts.empty())
    {
        text += ", parts";
        for (auto& part : p.parts) text += " " + quoteText (part);
    }

    return text;
}
}

std::string listProposals (const ai::Proposals& proposals)
{
    std::string text;
    for (auto& p : proposals.all()) text += (text.empty() ? "" : "\n") + summary (p);
    return text.empty() ? "no proposals" : text;
}

std::string describe (const ai::Proposal& p)
{
    return summary (p) + "\nchanges: " + listChanges (p.changes) + "\nscript:\n" + p.script;
}

std::optional<int> parseProposal (std::string_view text)
{
    if (text.size() < 2 || text.size() > 9 || text.front() != 'p') return {};
    if (! std::all_of (text.begin() + 1, text.end(), [] (unsigned char c) { return std::isdigit (c); })) return {};
    return std::stoi (std::string (text.substr (1)));
}

std::string listChanges (const std::vector<commands::Change>& changes)
{
    constexpr std::size_t maxShown = 40;
    std::string text;

    for (std::size_t i = 0; i < std::min (maxShown, changes.size()); ++i)
        text += (i == 0 ? "" : "; ") + changes[i].toString();

    if (changes.size() > maxShown) text += "; and " + std::to_string (changes.size() - maxShown) + " more";
    return text.empty() ? "none" : text;
}
}
