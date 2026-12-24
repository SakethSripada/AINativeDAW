#include "Tools.h"
#include "base/Text.h"
#include "commands/Query.h"
#include "commands/RenderJobs.h"
#include "mcp/ActCommands.h"
#include "mcp/ProposalText.h"
#include "mcp/protocol/ToolDefinitions.h"

namespace daw::mcp
{
using commands::Session;

namespace
{
std::string textAt (const Json& arguments, const char* name)       { return arguments.value (name, std::string()); }

std::optional<int> numberAt (const Json& arguments, const char* name)
{
    const auto found = arguments.find (name);
    if (found == arguments.end()) return {};
    return found->get<int>();
}

ToolResult failure (const std::string& message)
{
    // One for each line of a long script would fill an agent's memory with the same mistake.
    constexpr std::size_t maxLength = 4000;
    return { "error: " + message.substr (0, maxLength) + (message.size() > maxLength ? "\n..." : ""), true };
}

std::string count (std::size_t n, const char* noun) { return std::to_string (n) + " " + noun + (n == 1 ? "" : "s"); }

/** What others did after a revision, so that an agent notices without asking. */
std::string changesByOthers (const Session& session, int since, const std::string& client)
{
    std::vector<commands::Change> changes;

    for (auto& step : session.stepsSince (since))
        if (step.author != client)
            changes.insert (changes.end(), step.changes.begin(), step.changes.end());

    return changes.empty() ? "" : "\nothers changed since r" + std::to_string (since) + ": " + listChanges (changes);
}
}

Tools::Tools (Session& s, ai::Proposals& p, Playback& b, AgentExports& e) : session (s), proposals (p), playback (b), exports (e)
{
    session.addListener (this);
    proposals.addListener (this);
}

Tools::~Tools()
{
    session.removeListener (this);
    proposals.removeListener (this);
    for (auto& w : waiting) w.reply (failure ("the project was closed"));
    for (auto& r : rendering) if (const auto last = std::exchange (*r.answer, std::nullopt)) (*last) (failure ("the project was closed"));
}

void Tools::call (ToolCall c, Reply reply)
{
    if (*c.isCanceled) return;
    if (c.client.empty()) c.client = "agent";

    if (c.tool == "read" && shouldWait (c))
    {
        const auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32) *numberAt (c.arguments, "wait") * 1000;
        waiting.push_back ({ std::move (c), std::move (reply), deadline });
        startTimer (250);
        return;
    }

    if (c.tool == "read")       return reply (read (c));
    if (c.tool == "edit" && isRendering (c)) return render (std::move (c), std::move (reply));
    if (c.tool == "edit")       return reply (edit (c));
    if (c.tool == "act")        return reply (act (c));
    if (c.tool == "listen")     return listening.call (std::move (c), std::move (reply));

    const auto topic = textAt (c.arguments, "topic");
    reply ({ isActCommand (topic) ? toolDefinitions()[2]["description"].get<std::string>() : commands::help (topic) });
}

//==============================================================================
ToolResult Tools::read (const ToolCall& c)
{
    const auto query = textAt (c.arguments, "q");
    commands::ReadOptions options;
    options.since = numberAt (c.arguments, "since");
    options.maxCharacters = numberAt (c.arguments, "max").value_or (2000) * 4;
    options.sounds = sounds;
    options.mayUseFile = proposals.optionsFor ({}, c.client).mayUseFile;

    if (query.empty() && ! options.since)
        return failure ("needs q or since; start with q='song'");

    if (query.size() > maxQueryBytes)
        return failure ("q is too long; ask for less at a time");

    if (options.since)
        if (const auto known = session.canCompareWith (*options.since); ! known)
            return failure (known.error().message);

    // Proposals aren't part of the project, so the query language doesn't know them.
    std::string projectQuery, answer;

    for (auto& token : juce::StringArray::fromTokens (juce::String (juce::CharPointer_UTF8 (query.c_str())), ";", "\"'"))
    {
        const auto item = token.trim().toStdString();

        if (item == "proposals")
        {
            answer += "\n" + listProposals (proposals);
        }
        else if (const auto number = parseProposal (item))
        {
            const auto* proposal = proposals.find (*number);
            if (proposal == nullptr) return failure ("there is no proposal " + item);
            answer += "\n" + describe (*proposal);
        }
        else
        {
            projectQuery += item + ";";
        }
    }

    auto text = commands::read (session, projectQuery, options);
    if (! text) return failure (text.error().message);
    *text += answer;

    if (text->size() > (std::size_t) options.maxCharacters + 200)
        *text = text->substr (0, (std::size_t) options.maxCharacters) + "\n... cut here; ask for less or raise max";

    return { std::move (*text) };
}

ToolResult Tools::edit (const ToolCall& c)
{
    const auto script = textAt (c.arguments, "script");
    const auto label = juce::String (juce::CharPointer_UTF8 (textAt (c.arguments, "label").c_str())).trim().substring (0, 80).toStdString();
    const auto base = numberAt (c.arguments, "base");
    auto mode = textAt (c.arguments, "mode");

    if (script.size() > maxScriptBytes)
        return failure ("the script is longer than 64 KB; send it in smaller parts");

    const bool mustPropose = mode != "check" && proposals.permission() == ai::Permission::proposeOnly;
    const auto others = base ? changesByOthers (session, *base, c.client) : std::string();

    if (mode == "propose" || mustPropose)
    {
        const auto proposal = proposals.create (script, label, c.client, base);
        if (! proposal) return failure ("nothing proposed\n" + proposal.error().message);

        std::string text = proposal->name() + (mustPropose && mode != "propose" ? " proposed instead, as the user has to approve changes by agents." : " proposed.")
                             + " The project is still r" + std::to_string (session.revision()) + ". Accepting makes "
                             + count (proposal->changes.size(), "change") + ": " + listChanges (proposal->changes);
        for (auto& notice : proposal->notices) text += "\n" + notice;
        return { text + others };
    }

    auto options = proposals.optionsFor (label, c.client);
    options.mode = mode == "check" ? Session::Mode::check : Session::Mode::apply;
    options.base = base;
    const auto outcome = session.run (script, options);
    if (! outcome) return failure ("nothing applied\n" + outcome.error().message);

    if (mode != "check") return { outcome->toString() + others };

    std::string text = "r" + std::to_string (outcome->revision) + " checked, nothing applied. It makes " + count (outcome->changes.size(), "change")
                         + ": " + listChanges (outcome->changes);
    for (auto& notice : outcome->notices) text += "\n" + notice;
    return { text + others };
}

/** Whether an edit has to record something before it can change the project. */
bool Tools::isRendering (const ToolCall& c) const
{
    const auto mode = textAt (c.arguments, "mode");
    return mode != "check" && mode != "propose" && proposals.permission() == ai::Permission::applyDirectly
        && textAt (c.arguments, "script").size() <= maxScriptBytes && commands::RenderJobs::isNeededFor (textAt (c.arguments, "script"));
}

/** Answers when it is done, or after a while that it goes on. */
void Tools::render (ToolCall c, Reply reply)
{
    const auto base = numberAt (c.arguments, "base");
    auto options = proposals.optionsFor (juce::String (juce::CharPointer_UTF8 (textAt (c.arguments, "label").c_str())).trim().substring (0, 80).toStdString(), c.client);
    options.base = base;
    const auto others = base ? changesByOthers (session, *base, c.client) : std::string();
    const auto answer = std::make_shared<std::optional<Reply>> (std::move (reply));

    const auto started = session.renderJobs().start (textAt (c.arguments, "script"), options, [answer, others] (const auto& outcome)
    {
        if (const auto last = std::exchange (*answer, std::nullopt)) (*last) (outcome ? ToolResult { outcome->toString() + others } : failure ("nothing applied\n" + outcome.error().message));
    });

    if (! started)
    {
        if (const auto last = std::exchange (*answer, std::nullopt)) (*last) (failure ("nothing applied\n" + started.error().message));
        return;
    }

    if (! *answer) return;
    rendering.push_back ({ answer, juce::Time::getMillisecondCounter() + renderPatience });
    startTimer (250);
}

ToolResult Tools::act (const ToolCall& c)
{
    const auto script = textAt (c.arguments, "script");
    if (script.size() > maxScriptBytes) return failure ("the script is longer than 64 KB");

    const auto done = runActs (script, { session, proposals, playback, exports, c.client });
    if (done.problem.empty()) return { done.replies };
    return failure (done.problem + (done.replies.empty() ? "" : "\nbefore that: " + done.replies));
}

//==============================================================================
bool Tools::shouldWait (const ToolCall& c) const
{
    const auto since = numberAt (c.arguments, "since");
    return since && *since == session.revision() && numberAt (c.arguments, "wait").value_or (0) > 0;
}

void Tools::finishWaiting (bool isAboutProposals)
{
    // Replying may start another call, so take them out of the list first.
    for (auto& w : std::exchange (waiting, {}))
    {
        if (*w.call.isCanceled) continue;

        if (isAboutProposals)
            w.call.arguments["q"] = textAt (w.call.arguments, "q") + ";proposals";

        w.reply (read (w.call));
    }

    if (waiting.empty() && rendering.empty()) stopTimer();
}

void Tools::projectChanged (const commands::Step&)      { finishWaiting (false); }
void Tools::proposalsChanged()                          { finishWaiting (true); }

void Tools::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();

    std::erase_if (rendering, [&] (auto& r)
    {
        if (*r.answer && now >= r.deadline) (*std::exchange (*r.answer, std::nullopt)) ({ session.renderJobs().status() + "; act rendering() says when it is done, and rendering(cancel=on) stops it" });
        return ! *r.answer;
    });

    for (auto& w : std::exchange (waiting, {}))
    {
        if (*w.call.isCanceled) continue;
        if (now >= w.deadline) w.reply (read (w.call));
        else                   waiting.push_back (std::move (w));
    }

    if (waiting.empty() && rendering.empty()) stopTimer();
}
}
