#pragma once

#include "ai/Proposals.h"
#include "engine/Comparison.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** What the user is deciding about: one proposal, which of its parts are ticked, and how it
    looks and sounds. It works on copies, so the project stays as it is until accept.

    Copies are only made while the review is open, a moment after the last change. */
class Review final : private ai::Proposals::Listener, private commands::Session::Listener, private FrameClock::Client
{
public:
    Review (Workspace&, ai::Proposals&);
    ~Review() override;

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void reviewChanged() = 0;
    };

    void addListener (Listener* l)              { listeners.add (l); }
    void removeListener (Listener* l)           { listeners.remove (l); }

    /** Closed, nothing is marked and only the project is heard. */
    void setOpen (bool);

    //==============================================================================
    int waiting() const                         { return (int) proposals.open().size(); }

    /** Null if nothing waits. */
    const ai::Proposal* shown() const           { return proposals.find (shownNumber); }
    int position() const;                       // of the one shown among those that wait, from 0
    void showNext (int by);

    /** One line of the list: a part of the proposal, or what it does to one track if its script
        has no parts. */
    struct Row
    {
        int track = 0;                          // 0 for the song
        juce::String trackName, title, detail, conflict;
        juce::Colour colour;
        std::optional<std::string> part;        // only parts can be ticked
        bool isChosen = true;
        std::optional<TimeRange> range;
        int clip = 0;                           // to show it by; 0 if it has none in the project yet
    };

    /** By track, in the order of the arrangement. */
    const std::vector<Row>& rows() const        { return rowList; }
    int chosenCount() const;
    bool isOutOfDate() const;

    /** Why the proposal can't be shown, if its script no longer works. */
    const juce::String& problem() const         { return problemText; }

    /** Ticking a part ticks those it needs, and unticking one unticks those that need it. */
    void setChosen (const std::string& part, bool);

    /** Shows a row in every view and loops it. */
    void go (const Row&);

    void accept();
    void reject();
    void renew();

    //==============================================================================
    /** Hears the proposal's result in place of the project, while it plays. */
    void listenToProposed (bool);
    bool isListeningToProposed() const          { return comparison != nullptr && comparison->isListeningToAlternative(); }
    std::optional<float> loudnessDifference() const     { return comparison != nullptr ? comparison->loudnessDifference() : std::nullopt; }
    bool matchesLoudness() const                { return shouldMatchLoudness; }
    void setMatchesLoudness (bool);

    //==============================================================================
    /** A step in the project's history. */
    struct PastStep
    {
        int number = 0;                         // in the log
        juce::String label, author;
        juce::Time time;
        bool isUndone = false;
        int undos = 0, redos = 0;               // how many it takes to take it back or bring it back; 0 if that can't be done
    };

    /** Newest first. */
    std::vector<PastStep> history (bool isOnlyAgents) const;

    /** What it changed, in a musician's words. */
    juce::StringArray describe (const PastStep&) const;

    /** What was run, if it was a script. */
    juce::String scriptOf (const PastStep&) const;

    /** Takes a step back with all that came after it, or brings it back with all that came before. */
    void undoOrRedo (const PastStep&);

private:
    struct Copy
    {
        std::unique_ptr<commands::Session> session;
        std::unique_ptr<Scene> scene;
        std::vector<commands::Change> changes;
    };

    Workspace& workspace;
    ai::Proposals& proposals;
    juce::ListenerList<Listener> listeners;

    bool isOpen = false, isDue = false, isSoundDue = false, shouldMatchLoudness = true;
    double dueAt = 0.0, now = 0.0;
    int shownNumber = 0;
    std::set<std::string> unticked;             // of the proposal shown
    std::vector<Row> rowList;
    juce::String problemText;

    std::unique_ptr<commands::Session> alternative;     // a playing copy, once the user has asked to hear it
    std::unique_ptr<Comparison> comparison;             // after what it plays

    /** Which parts are ticked, or nothing if none was left out and the script runs as written. */
    std::optional<std::set<std::string>> chosenParts() const;
    Result<std::vector<commands::Change>> run (commands::Session&, const ai::Proposal&, const std::optional<std::set<std::string>>& parts) const;
    Result<Copy> tryOut (const ai::Proposal&, const std::optional<std::set<std::string>>& parts) const;
    Status prepareSound();
    void stopListening();
    void update();
    void makeRows (const ai::Proposal&, const Copy& proposed);
    void later();
    void changed()                              { listeners.call ([] (Listener& l) { l.reviewChanged(); }); }

    void proposalsChanged() override;
    void projectChanged (const commands::Step&) override;
    void frame (double seconds) override;
};
}
