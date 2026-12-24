#pragma once

#include "ai/Proposals.h"
#include "engine/MixAnalysis.h"
#include "mcp/protocol/Protocol.h"
#include <deque>

namespace daw::mcp
{
/** The tool "listen": renders a few bars of the project, or of what a proposal would make of it,
    and answers with numbers. One at a time; the others wait. Message thread only. */
class Listening final : private juce::Timer
{
public:
    Listening (commands::Session& s, ai::Proposals& p) : session (s), proposals (p) {}
    ~Listening() override;

    /** Answers later. */
    void call (ToolCall, ToolHandler::Reply);

    static constexpr int usualBars = 8, maxBars = 64;

private:
    struct Job
    {
        ToolCall call;
        ToolHandler::Reply reply;
    };

    /** For telling what changed since the last time. */
    struct Heard
    {
        std::string name;
        commands::BarRange bars;
        std::set<int> among;                    // the tracks that were compared for masking; none for all
        MixReport report;
    };

    commands::Session& session;
    ai::Proposals& proposals;
    std::deque<Job> jobs;                       // the first is being measured if there is an analysis
    std::unique_ptr<MixAnalysis> analysis;
    std::optional<Heard> last;

    void startNext();
    Status start (const Json& arguments);
    void finish (ToolResult);
    std::string describe (const Heard&) const;
    static std::string describeStrips (const Heard&);
    void timerCallback() override;
};

/** The bars where the most tracks play, no more than this many. */
commands::BarRange busiestBars (const Project&, int count);
}
