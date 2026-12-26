#pragma once

#include "commands/Session.h"
#include "engine/Transport.h"
#include "recording/Knobs.h"
#include "library/PresetText.h"
#include "ui/support/AutomationWriter.h"
#include "ui/support/Destination.h"
#include "ui/support/EditorTarget.h"
#include "ui/support/Levels.h"
#include "ui/support/Marks.h"
#include "ui/support/Recording.h"
#include "ui/support/Scene.h"
#include "ui/support/Selection.h"

namespace daw::ui
{
enum class Tool { pointer, draw, slice };

inline Ref channelRef (int number)          { return number == masterChannel ? Ref { Kind::master, 0 } : Ref { Kind::track, number }; }

/** What the views of one open project share. */
class Workspace final : private commands::Session::Listener, private Selection::Listener, private juce::ChangeListener
{
public:
    Workspace (commands::Session&, Transport&, FrameClock&);
    ~Workspace() override;

    commands::Session& session;
    Transport& transport;
    FrameClock& clock;
    Levels levels;
    Scene scene;
    Selection selection;
    Recording recording { session, transport, scene, selection };
    daw::recording::Knobs knobs { session, [this] { return channelRef (selection.track()); } };

    //==============================================================================
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void sceneChanged (int /*parts*/) {}        // a set of Scene::Part
        virtual void targetChanged() {}                     // after the scene and the selection, which it follows from
        virtual void toolChanged() {}                       // or whether automation is written
        virtual void marksChanged() {}
        virtual void recordingChanged() {}
        virtual void pluginsChanged() {}                    // the catalog has those that are installed now, or a search goes on
    };

    void addListener (Listener* l)          { listeners.add (l); }
    void removeListener (Listener* l)       { listeners.remove (l); }

    Tool tool() const                       { return currentTool; }
    void setTool (Tool);

    /** Whether controls that are moved while the song plays draw automation. */
    bool writesAutomation() const           { return isWriting; }
    void setWritesAutomation (bool);

    /** What was drawn that way is shown when the song stops, so that nothing moves below a hand that is busy. */
    void showWhenStopped (const AutomationKey&);
    void showWritten();                                             // many times a second

    /** The value that was changed last by hand and can be automated, or null. */
    const AutomationKey* lastTouched() const    { return touched && session.project().exists (touched->ref) ? &*touched : nullptr; }
    void touch (const std::vector<commands::Session::PropertyValue>&);

    const Marks& marks() const              { return currentMarks; }
    void setMarks (Marks);

    /** The editor for what a track plays: Steps for drums, and Notes for melodies and recordings.
        For one that plays nothing itself there is only the song. */
    View viewFor (int track) const;

    /** Goes to a place: selects what it names, brings its view to the front and shows it there. */
    void open (const Destination&, bool toFront = true);

    /** The track, and the clip on it, that a step has added. */
    std::optional<Destination> placeOfAdded (const std::vector<commands::Change>&) const;

    /** Goes to what a step has just added: a track or clip in the editor for it, an effect in its chain. If not `toFront`
        it is selected, and seen where a view for it is open. That is all for a sound that took the place of another. */
    void openAdded (const std::vector<commands::Change>&, bool toFront = true);

    /** Shows a place if its view is open anyway. Nothing comes to the front and nothing is selected. */
    void reveal (const Destination& d)      { if (onGo) onGo (d, false); }

    std::function<void (const Destination&, bool toFront)> onGo;        // how the window does both
    std::function<void (int track)> onNameTrack;            // lets the user type its name where it stands in the song
    std::function<void (AutomationKey)> onShowAutomation;   // opens its lane in the arrangement
    std::function<void (int modulator, const std::optional<AutomationKey>& moved)> onShowModulator;     // in the Sound and effects view, with a control it moves
    std::function<void (const presets::Preset*)> onAudition;    // plays a preset next to the project; null stops it
    std::function<void (juce::String)> onProblem;           // a sentence for the hint bar
    std::function<void (juce::String)> onDone;              // the same for something that can't be seen otherwise

    //==============================================================================
    /** Runs a command for the user, and says why if it can't be done. The history shows the label. */
    template <class Command>
    std::optional<typename Command::Out> perform (const typename Command::Args& args, const juce::String& label = labelFor (Command::id))
    {
        auto result = session.perform<Command> (args, "user", label.toStdString());
        if (result) return std::move (*result);
        report (result.error());
        return {};
    }

    /** "Delete clip" for clip.delete. */
    static juce::String labelFor (std::string_view command);

    void setProperty (Ref, std::string_view name, const juce::String& value);

    /** Several changes as one undo step. */
    std::optional<commands::Session::Outcome> run (const juce::String& label, const juce::String& script);

    /** The same for what has to be recorded first, such as a freeze. It goes on in the background, and the bottom
        line says how far it is. */
    void render (const juce::String& label, const juce::String& script);

    void report (const Error&);

    /** Undo goes back to the track and clip that were shown when the step was made, and redo to what it changes. What
        is taken back or brought back comes into view in the song. */
    void undo();
    void redo();

    //==============================================================================
    /** What the editors show. The pattern of the selection is that of this. */
    const EditorTarget& target() const      { return shown; }

    /** Whether a pattern is what became of another, because the first note was written or taken back.
        For an editor that stays as it is then. */
    bool isSameClip (int pattern, int other) const;

    /** Makes a track or the master current, and shows a clip that it plays, or a new one. */
    void selectTrack (int number)           { selection.setTrack (number); }

    /** Offers a new clip on the track of the one that is shown, at the next free place from the playhead on. */
    void addClip();

    /** Of the new clip that is shown. */
    void setLoopOfNewClip (Ticks);

    /** The lane of the current pattern to edit: the current track's, or if a group is current
        the first melody (or the first lane) in it. 0 without a pattern. */
    int currentLane() const;

    bool playsTrack (const PatternItem&, int track) const;

    /** Where the playhead is within a pattern, or nothing if it isn't in one of its clips. */
    std::optional<Ticks> positionInPattern (int pattern) const;

    /** The same, but nothing unless the song plays. */
    std::optional<Ticks> playedPosition (int pattern) const;

    /** Goes around the clip in the editors, and from then on around whichever is shown there. */
    void loopCurrentClip();

private:
    juce::ListenerList<Listener> listeners;
    Tool currentTool = Tool::pointer;
    bool isWriting = false;
    std::optional<AutomationKey> touched;
    std::vector<AutomationKey> newCurves;        // since the song began to play
    Marks currentMarks;
    EditorTarget shown, announced;

    struct Place { EditorTarget target; std::vector<int> clips; };
    std::map<int, Place> placesBefore;      // each step that can be undone, by its revision
    std::optional<Place> placeBeforeDrag;

    void goBackTo (const Place&);
    void revealChanged (const std::vector<commands::Change>&, bool shouldSelect);

    struct Written { NewClip from; int clip = 0, pattern = 0; };
    std::optional<Written> written;         // the new clip that got its first note last, and what it became

    int follow (int track, const std::vector<int>& clips, int pattern);
    void show (EditorTarget);
    void announce();
    EditorTarget targetOn (int track) const;
    EditorTarget targetOf (const ClipItem&, int track) const;
    EditorTarget targetOf (const NewClip&, int track) const;
    EditorTarget targetNow (int parts);
    std::optional<NewClip> newClipOn (int track, Ticks at) const;

    void projectChanged (const commands::Step&) override;
    void projectPreviewed (const std::vector<commands::Change>&) override;
    void apply (const std::vector<commands::Change>&);
    void selectionChanged() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;    // a missing plugin may be back
    bool wasLookingForPlugins = false;

public:
    JUCE_DECLARE_WEAK_REFERENCEABLE (Workspace)
};

/** A drag that changes the project. It becomes one undo step when finished, and is taken back
    if the drag is abandoned or its view goes away. */
class ProjectDrag
{
public:
    ProjectDrag (Workspace& w, const juce::String& label) : workspace (w), isOpen ((bool) w.session.beginGesture (label.toStdString())) {}
    ~ProjectDrag()                          { cancel(); }

    template <class Command>
    Result<typename Command::Out> update (const typename Command::Args& args)       { return workspace.session.updateGesture<Command> (args); }

    /** Values that a control has now. While the song plays they may become automation. */
    Status update (const std::vector<commands::Session::PropertyValue>&);

    Status updateWith (const std::function<Status (commands::Transaction&)>& body)  { return workspace.session.updateGestureWith (body); }

    void commit();
    void cancel()                           { if (std::exchange (isOpen, false)) workspace.session.cancelGesture(); }

private:
    Workspace& workspace;
    bool isOpen;
    std::optional<AutomationWriter> writer;

    JUCE_DECLARE_NON_COPYABLE (ProjectDrag)
};

inline Ref trackRef (int number)            { return { Kind::track, number }; }
inline Ref deviceRef (int number)           { return { Kind::device, number }; }
juce::String toJuce (std::string_view);          // from UTF-8
juce::String capitalized (std::string_view);     // the same, for a name that scripts write in small letters
}
