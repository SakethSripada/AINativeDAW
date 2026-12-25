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

    static constexpr int usualBars = 8, maxBars = 64, maxBarsOverTime = 256, maxTries = 10;

private:
    struct Job
    {
        ToolCall call;
        ToolHandler::Reply reply;
    };

    /** What was asked for. */
    struct Request
    {
        commands::BarRange bars;
        std::set<int> among;                    // the tracks that are compared for masking; none for all
        std::optional<int> track;               // that the numbers are about, instead of the mix
        std::vector<std::string> tries;         // scripts, each measured on a copy of its own
        std::vector<std::string> partNames;     // for measurements over time
        MixAnalysis::Options options;
        std::string proposal;                   // its script, or nothing
        commands::Session::ScriptOptions scriptOptions;
        bool showsStrips = false;
        std::string missing;                    // lines about what can't be heard
    };

    struct Heard
    {
        std::string name;
        commands::BarRange bars;
        std::set<int> among;
        std::optional<int> track;
        MixReport report;
    };

    commands::Session& session;
    ai::Proposals& proposals;
    std::deque<Job> jobs;                       // the first is being measured if there is a request
    std::optional<Request> request;
    std::unique_ptr<MixAnalysis> analysis;
    std::optional<Heard> current, last;         // last is for telling what changed since then
    std::string answer;
    std::size_t nextTry = 0;

    void startNext();
    Status start (const Json& arguments);
    Result<Request> understand (const Json& arguments, std::string& name) const;
    Result<std::unique_ptr<commands::Session>> copyWith (const std::string& script) const;
    Status measure (const Project&, MixAnalysis::Options, std::function<void (const MixReport&)>);
    void measureNextTry();
    void finish (ToolResult);
    std::string describe (const Heard&) const;
    static std::string describeStrips (const Heard&);
    static std::string describeParts (const MixReport&, const std::vector<std::string>& names);
    static std::string describeReference (const MixReport&, const std::string& file);
    void timerCallback() override;
};

/** The bars where the most tracks play, no more than this many. */
commands::BarRange busiestBars (const Project&, int count);
}
