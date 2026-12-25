#include "ActCommands.h"
#include "commands/RenderJobs.h"
#include "mcp/ProposalText.h"

namespace daw::mcp
{
namespace
{
using commands::arg;

std::string revision (const ActContext& c)          { return "r" + std::to_string (c.session.revision()); }

/** With "propose only" every way for an agent to change the project is closed, not just edit. */
Status mayChange (const ActContext& c)
{
    if (c.proposals.permission() == ai::Permission::applyDirectly) return Ok {};
    return Error { "the user has to approve changes by agents, so only they can do this" };
}

Result<int> proposalNumber (const std::string& text)
{
    if (const auto number = parseProposal (text)) return *number;
    return Error { "'" + text + "' isn't a proposal; write p1" };
}

struct Play
{
    static constexpr const char* name = "play";
    struct Args { std::optional<notation::Position> from; std::optional<commands::BarRange> loop; };
    static constexpr auto args = std::tuple { arg ("from", &Args::from, "Where to start"), arg ("loop", &Args::loop, "Bars to repeat") };

    static Result<std::string> run (const Args& a, const ActContext& c)
    {
        if (auto status = c.playback.play (a.from, a.loop); ! status) return status.error();
        return std::string ("playing");
    }
};

struct Stop
{
    static constexpr const char* name = "stop";
    struct Args {};
    static constexpr auto args = std::tuple {};

    static Result<std::string> run (const Args&, const ActContext& c)
    {
        c.playback.stop();
        return std::string ("stopped");
    }
};

struct Loop
{
    static constexpr const char* name = "loop";
    struct Args { std::optional<std::string> around; std::optional<commands::BarRange> bars; std::optional<ClipRef> clip; };
    static constexpr auto args = std::tuple { arg ("around", &Args::around, "song, or on and off"), arg ("bars", &Args::bars, "Bars to go around, e.g. 3..5"), arg ("clip", &Args::clip, "A clip to go around, e.g. c4") };

    static Result<std::string> run (const Args& a, const ActContext& c)
    {
        if (a.around.has_value() + a.bars.has_value() + a.clip.has_value() > 1) return Error { "say one of 'song', 'on', 'off', bars=3..5 or clip=c4" };

        if (a.bars)                         c.playback.loopBars (*a.bars);
        else if (a.clip)
        {
            if (! c.session.project().exists (*a.clip)) return Error { "there is no " + Ref (*a.clip).toString() };
            c.playback.loopClip (a.clip->number);
        }
        else if (a.around == "song")        c.playback.loopSong();
        else if (a.around == "on")          c.playback.setLooping (true);
        else if (a.around == "off")         c.playback.setLooping (false);
        else if (a.around) return Error { "'" + *a.around + "' isn't song, on or off" };

        return "loop=" + songloop::describe (c.session.project());
    }
};

struct Undo
{
    static constexpr const char* name = "undo";
    struct Args {};
    static constexpr auto args = std::tuple {};

    static Result<std::string> run (const Args&, const ActContext& c)
    {
        if (auto status = mayChange (c); ! status) return status.error();
        if (auto status = c.session.undo (c.client); ! status) return status.error();
        return revision (c) + " undone";
    }
};

struct Redo
{
    static constexpr const char* name = "redo";
    struct Args {};
    static constexpr auto args = std::tuple {};

    static Result<std::string> run (const Args&, const ActContext& c)
    {
        if (auto status = mayChange (c); ! status) return status.error();
        if (auto status = c.session.redo (c.client); ! status) return status.error();
        return revision (c) + " redone";
    }
};

struct Accept
{
    static constexpr const char* name = "accept";
    struct Args { std::string proposal; std::optional<std::vector<std::string>> parts; };
    static constexpr auto args = std::tuple { arg ("proposal", &Args::proposal, "The proposal, e.g. p1"), arg ("parts", &Args::parts, "Titles of the parts to accept") };

    static Result<std::string> run (const Args& a, const ActContext& c)
    {
        if (auto status = mayChange (c); ! status) return status.error();
        const auto number = proposalNumber (a.proposal);
        if (! number) return number.error();

        const auto parts = a.parts.value_or (std::vector<std::string>());
        const auto outcome = c.proposals.accept (*number, { parts.begin(), parts.end() });
        if (! outcome) return outcome.error();
        return outcome->toString();
    }
};

struct Reject
{
    static constexpr const char* name = "reject";
    struct Args { std::string proposal; };
    static constexpr auto args = std::tuple { arg ("proposal", &Args::proposal, "The proposal, e.g. p1") };

    static Result<std::string> run (const Args& a, const ActContext& c)
    {
        const auto number = proposalNumber (a.proposal);
        if (! number) return number.error();

        if (const auto* proposal = c.proposals.find (*number); proposal != nullptr && proposal->author != c.client)
            return Error { a.proposal + " was made by " + proposal->author + "; only they and the user can reject it" };

        if (auto status = c.proposals.reject (*number); ! status) return status.error();
        return a.proposal + " rejected";
    }
};

struct StartExport
{
    static constexpr const char* name = "export";
    using Args = AgentExports::Request;
    static constexpr auto args = std::tuple
    {
        arg ("file",   &Args::file,   "Where to, ending in .wav, .aiff, .flac or .mp3"),
        arg ("range",  &Args::range,  "Bars, instead of the whole song"),
        arg ("files",  &Args::files,  "mix, tracks or both").optional(),
        arg ("ending", &Args::ending, "ring, cut or loop").optional(),
        arg ("level",  &Args::level,  "mixed; headroom, turned down only if a true peak is above -1 dB; full, the highest at -1 dB; or a loudness in LUFS such as '-14', as far as peaks allow").optional(),
        arg ("bits",   &Args::bits,   "16, 24 or 32"),
        arg ("kbps",   &Args::kbps,   "The bit rate of MP3: 128, 192, 256 or 320"),
        arg ("rate",   &Args::rate,   "Samples per second")
    };

    static Result<std::string> run (const Args& a, const ActContext& c)     { return c.exports.start (c.session.project(), a); }
};

struct ExportStatus
{
    static constexpr const char* name = "exporting";
    struct Args {};
    static constexpr auto args = std::tuple {};

    static Result<std::string> run (const Args&, const ActContext& c)       { return c.exports.status(); }
};

struct RenderStatus
{
    static constexpr const char* name = "rendering";
    struct Args { std::optional<bool> cancel; };
    static constexpr auto args = std::tuple { arg ("cancel", &Args::cancel, "on stops it") };

    static Result<std::string> run (const Args& a, const ActContext& c)
    {
        auto& jobs = c.session.renderJobs();
        if (! a.cancel.value_or (false) || ! jobs.isBusy()) return jobs.status();
        if (jobs.author() != c.client) return Error { jobs.author() + " started it; only they and the user can cancel it" };
        jobs.cancel();
        return std::string ("canceled");
    }
};

struct Act
{
    std::string name;
    std::function<Result<std::string> (const script::Statement&, const ActContext&)> run;
};

template <class Command>
Act makeAct()
{
    return { Command::name, [] (const script::Statement& s, const ActContext& c) -> Result<std::string>
    {
        const commands::Bindings none;
        const auto args = commands::detail::readArguments<Command> (s.arguments, { c.session.project(), none }, commands::detail::describeArguments<Command>());
        if (! args) return args.error();
        return Command::run (*args, c);
    } };
}

const std::vector<Act>& acts()
{
    static const std::vector<Act> list { makeAct<Play>(), makeAct<Stop>(), makeAct<Loop>(), makeAct<Undo>(), makeAct<Redo>(), makeAct<Accept>(), makeAct<Reject>(),
                                         makeAct<StartExport>(), makeAct<ExportStatus>(), makeAct<RenderStatus>() };
    return list;
}

const Act* findAct (std::string_view name)
{
    const auto found = std::find_if (acts().begin(), acts().end(), [&] (auto& a) { return a.name == name; });
    return found != acts().end() ? &*found : nullptr;
}
}

bool isActCommand (std::string_view name)       { return findAct (name) != nullptr; }

ActOutcome runActs (const std::string& source, const ActContext& context)
{
    const auto statements = script::parse (source);
    if (! statements) return { {}, statements.error().message };
    if (statements->empty()) return { {}, "there is nothing to do" };

    // A name that doesn't exist stops everything before anything has happened.
    for (auto& s : *statements)
        if (findAct (s.command) == nullptr)
            return { {}, "line " + std::to_string (s.line) + (s.command.empty() ? ": changes to the project go through edit"
                                                                                : ": there is no '" + s.command + "' here; use play, stop, loop, undo, redo, accept, reject, export, exporting or rendering. Commands go through edit") };

    ActOutcome outcome;

    for (auto& s : *statements)
    {
        const auto reply = findAct (s.command)->run (s, context);

        if (! reply)
        {
            outcome.problem = "line " + std::to_string (s.line) + ": " + s.command + ": " + reply.error().message;
            break;
        }

        outcome.replies += (outcome.replies.empty() ? "" : "\n") + *reply;
    }

    return outcome;
}
}
