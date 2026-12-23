#pragma once

#include "ai/Proposals.h"

namespace daw::mcp
{
/** Proposals as agents read them: a line for each, or all about one. */
std::string listProposals (const ai::Proposals&);
std::string describe (const ai::Proposal&);

/** The number in "p3". */
std::optional<int> parseProposal (std::string_view);

/** "+ t3 "Kick"; t3.vol 0dB > -4dB", stopping after a few dozen. */
std::string listChanges (const std::vector<commands::Change>&);
}
