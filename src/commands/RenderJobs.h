#pragma once

#include "commands/Renders.h"
#include "commands/Session.h"

namespace daw::commands
{
/** Runs scripts that record parts of the song, such as a freeze, without holding anybody up. One at a time, and
    the project can be played and changed meanwhile. The result is one undo step, as if the script had just run;
    if the tracks that were recorded have changed by then, it fails instead.

    Message thread only. The message loop has to run. */
class RenderJobs final : private juce::Thread, private juce::Timer
{
public:
    explicit RenderJobs (Session&);
    ~RenderJobs() override;                             // cancels

    using Done = std::function<void (const Result<Session::Outcome>&)>;

    /** Fails at once if the script can't work or something else is being recorded. A script that records nothing
        is done before this returns. */
    Status start (const std::string& script, const Session::ScriptOptions&, Done);

    /** Whether the script has a command that records something. Others needn't be started here. */
    static bool isNeededFor (const std::string& script);

    /** Told of every end, whoever started it, before the one who did. */
    std::function<void (const std::string& label, const Result<Session::Outcome>&)> onOver;

    bool isBusy() const                                 { return job != nullptr; }
    float progress() const;
    Author author() const                               { return job != nullptr ? job->options.author : Author(); }
    std::string label() const                           { return job != nullptr ? job->options.label : std::string(); }
    void cancel()                                       { isCanceled = true; }

    /** For agents: how far it is, or how the last one ended. */
    std::string status() const;

private:
    struct Job
    {
        std::string script;
        Session::ScriptOptions options;
        Done done;
        std::shared_ptr<Renders> renders;
        std::vector<std::string> before;                // what each order goes by, when it was collected
        Status outcome = Ok {};
    };

    Session& session;
    std::unique_ptr<Job> job;
    std::string last = "nothing has been rendered";
    std::atomic<bool> isCanceled { false }, isOver { false };
    std::atomic<int> ordersDone { 0 };
    std::atomic<float> orderProgress { 0 };

    void run() override;
    void timerCallback() override;
    void finish();
    std::vector<std::string> states() const;
};
}
