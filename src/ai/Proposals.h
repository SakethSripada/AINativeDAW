#pragma once

#include "commands/Session.h"

namespace daw::ai
{
/** A change that an agent offers and the user decides about. */
struct Proposal
{
    enum class State { open, accepted, rejected };

    int number = 0;
    std::string label;
    std::string script;
    commands::Author author;
    int base = 0;                               // the revision it was written for

    /** The "## titles" in the script, each of which can be accepted on its own. Lines above the
        first title are a part too, called "". Empty when the script has no titles. */
    std::vector<std::string> parts;

    std::vector<commands::Change> changes;      // what accepting all of it would do
    std::vector<std::string> notices;

    State state = State::open;
    int acceptedRevision = 0;

    std::string name() const                    { return "p" + std::to_string (number); }
};

/** Whether agents may change the project themselves. */
enum class Permission { proposeOnly, applyDirectly };

/** The changes on offer in an open project. The project stays as it is until one is accepted.

    Message thread only. */
class Proposals
{
public:
    explicit Proposals (commands::Session&);

    static constexpr int maxOpen = 20;
    static constexpr std::chrono::milliseconds scriptTimeLimit { 2000 };

    /** Tries the script on a copy of the project and keeps it if it works. Without a base it is
        taken to be written for the current revision. */
    Result<Proposal> create (const std::string& script, const std::string& label,
                             const commands::Author&, std::optional<int> base = {});

    /** Runs the script on the project as one undo step in the name of the agent that wrote it.
        Given parts, runs only those and the parts whose objects they use. Fails, and leaves the
        proposal open, if someone has changed the same things since it was written. */
    Result<commands::Session::Outcome> accept (int number, std::set<std::string> parts = {});

    Status reject (int number);

    /** Tries an open proposal again on the project as it is now, which makes it up to date. Fails
        if its script no longer works. */
    Status renew (int number);

    /** Why a part can't be accepted any more: someone has changed the same things since it was
        written. Without a part it is about the whole proposal. */
    std::optional<std::string> conflictIn (const Proposal&, const std::optional<std::string>& part = {}) const;

    //==============================================================================
    /** Open ones and the latest closed ones, oldest first. */
    const std::vector<Proposal>& all() const    { return list; }
    std::vector<Proposal> open() const;
    const Proposal* find (int number) const;

    //==============================================================================
    /** The user's setting. Everything an agent does can be undone, so the default is to let it. */
    Permission permission() const               { return currentPermission; }
    void setPermission (Permission);

    /** The user's other setting: agents may use audio files in these folders and nowhere else. */
    void setSampleFolders (std::vector<juce::File> folders)     { sampleFolders = std::move (folders); }

    /** The folders that agents may write files into. */
    void setExportFolders (std::vector<juce::File> folders)     { exportFolders = std::move (folders); }

    /** What applies to every script that an agent wrote. */
    commands::Session::ScriptOptions optionsFor (const std::string& label, const commands::Author&) const;

    struct Listener
    {
        virtual ~Listener() = default;

        /** A proposal was made or decided, or the permission changed. */
        virtual void proposalsChanged() = 0;
    };

    void addListener (Listener* l)              { listeners.add (l); }
    void removeListener (Listener* l)           { listeners.remove (l); }

private:
    commands::Session& session;
    std::vector<Proposal> list;
    int lastNumber = 0;
    Permission currentPermission = Permission::applyDirectly;
    std::vector<juce::File> sampleFolders, exportFolders;
    juce::ListenerList<Listener> listeners;

    Result<Proposal*> findOpen (int number);
    void markAccepted (int number, int revision);
    void changed();
    std::shared_ptr<bool> isAlive = std::make_shared<bool> (true);
};
}
