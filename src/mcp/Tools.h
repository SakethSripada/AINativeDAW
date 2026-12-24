#pragma once

#include "ai/Proposals.h"
#include "commands/Query.h"
#include "mcp/AgentExports.h"
#include "mcp/Listening.h"
#include "mcp/Playback.h"
#include "mcp/protocol/Protocol.h"

namespace daw::mcp
{
/** The tools that agents call, working on one open project. The server uses it for clients outside
    the application, and an assistant inside it can call it directly.

    Message thread only. */
class Tools final : public ToolHandler,
                    private commands::Session::Listener,
                    private ai::Proposals::Listener,
                    private juce::Timer
{
public:
    Tools (commands::Session&, ai::Proposals&, Playback&, AgentExports&);
    ~Tools() override;

    /** The user's sounds, which must outlive this. Agents see those in the folders they may use. */
    void setSounds (const library::SoundLibrary* s)         { sounds = s; }

    /** Replies before returning, except to listen and to a read that waits for a change. */
    void call (ToolCall, Reply) override;

    static constexpr std::size_t maxScriptBytes = 64 * 1024, maxQueryBytes = 2000;

private:
    struct Waiting
    {
        ToolCall call;
        Reply reply;
        juce::uint32 deadline = 0;
    };

    /** An edit that is being rendered. Its answer is empty once it was given. */
    struct Rendering { std::shared_ptr<std::optional<Reply>> answer; juce::uint32 deadline = 0; };
    static constexpr juce::uint32 renderPatience = 20000;

    commands::Session& session;
    ai::Proposals& proposals;
    Playback& playback;
    const library::SoundLibrary* sounds = nullptr;
    AgentExports& exports;
    std::vector<Waiting> waiting;
    std::vector<Rendering> rendering;
    Listening listening { session, proposals };

    ToolResult read (const ToolCall&);
    ToolResult edit (const ToolCall&);
    ToolResult act (const ToolCall&);
    bool isRendering (const ToolCall&) const;
    void render (ToolCall, Reply);

    bool shouldWait (const ToolCall&) const;
    void finishWaiting (bool proposalsChanged);

    void projectChanged (const commands::Step&) override;
    void proposalsChanged() override;
    void timerCallback() override;
};
}
