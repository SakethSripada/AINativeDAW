#pragma once

#include "ui/support/Destination.h"
#include "ui/support/FrameClock.h"
#include "ui/support/Selection.h"
#include <array>

namespace daw::ui
{
class Workspace;

/** Decides which one hint the window shows, from what the project and the editors are like.

    A hint goes as soon as its action is done, and doesn't return after that was done twice. The
    views draw the hint that is about them, near what it is about. */
class Hints final : private FrameClock::Client
{
public:
    /** The first that applies is shown. The names are kept in the settings by number. */
    enum class Topic { nothingToHear, placeHits, addNote, removeNote, spacePlays, none };

    explicit Hints (Workspace&);
    ~Hints() override;

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void hintChanged() = 0;
    };

    void addListener (Listener* l)          { listeners.add (l); }
    void removeListener (Listener* l)       { listeners.remove (l); }

    bool shows (Topic t) const              { return current == t; }

    /** What it says, in the words of a musician. */
    static const char* textOf (Topic);

    /** The views that can be seen. */
    void setViews (std::vector<View>);

    /** A note was clicked without moving it. Twice the same one looks like a try to remove it. */
    void noteClicked (const NoteKey&);
    void noteRemoved();

    /** Shows all hints again. */
    void reset();

    /** How often each was followed, to be kept for the next start. */
    juce::String learned() const;
    void setLearned (const juce::String&);
    std::function<void()> onLearned;

private:
    static constexpr int enough = 2, count = (int) Topic::none;

    Workspace& workspace;
    juce::ListenerList<Listener> listeners;
    Topic current = Topic::none;
    std::array<int, count> followed {};
    std::vector<View> views;
    std::pair<NoteKey, int> clicked;                // and how often in a row
    bool wasPlayed = false;
    int revisionAtStart;

    /** What the state is judged by. A hint that applied before and doesn't now was followed. */
    struct State { int pattern = 0, channel = 0; bool isPlaying = false, isPatternEmpty = false, isLaneEmpty = false, wasEdited = false; bool operator== (const State&) const = default; };
    State last;

    State read() const;
    bool isSeen (View v) const              { return std::find (views.begin(), views.end(), v) != views.end(); }
    bool applies (Topic, const State&) const;
    void finish (Topic);
    void choose();
    void frame (double) override;
};
}
