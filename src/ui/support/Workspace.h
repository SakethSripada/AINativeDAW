#pragma once

#include "commands/Session.h"
#include "engine/Transport.h"
#include "recording/Knobs.h"
#include "library/PresetText.h"
#include "ui/support/Hints.h"
#include "ui/support/Levels.h"
#include "ui/support/Marks.h"
#include "ui/support/PluginScan.h"
#include "ui/support/Recording.h"
#include "ui/support/Scene.h"
#include "ui/support/Selection.h"

namespace daw::ui
{
enum class Tool { pointer, draw, slice };
enum class Editor { steps, notes, mixer, devices };

inline Ref channelRef (int number)          { return number == masterChannel ? Ref { Kind::master, 0 } : Ref { Kind::track, number }; }

/** What the views of one open project share. */
class Workspace final : private commands::Session::Listener, private Selection::Listener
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
    PluginScan pluginScan;
    Recording recording { session, transport, scene, selection };
    daw::recording::Knobs knobs { session, [this] { return channelRef (selection.track()); } };

    //==============================================================================
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void sceneChanged (int /*parts*/) {}        // a set of Scene::Part
        virtual void toolChanged() {}
        virtual void marksChanged() {}
        virtual void recordingChanged() {}
    };

    void addListener (Listener* l)          { listeners.add (l); }
    void removeListener (Listener* l)       { listeners.remove (l); }

    Tool tool() const                       { return currentTool; }
    void setTool (Tool);

    /** What the proposal under review would change. */
    const Marks& marks() const              { return currentMarks; }
    void setMarks (Marks);

    std::function<void (Editor)> onOpenEditor;
    std::function<void (Ticks inPattern)> onLookAt;         // brings a time of the current pattern into view in the note editor
    std::function<void (TimeRange)> onReveal;               // brings a part of the song into view
    std::function<void (AutomationKey)> onShowAutomation;   // opens its lane in the arrangement
    std::function<void (int modulator, const std::optional<AutomationKey>& moved)> onShowModulator;     // in the Devices editor, with a control it moves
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

    void report (const Error&);

    //==============================================================================
    /** Makes a track or the master current, and shows a pattern that it plays. */
    void selectTrack (int number);

    /** The pattern to show for a track: the current one if it plays the track, else the one
        under the playhead, else any of them, else 0. */
    int patternFor (int track) const;

    /** The lane of the current pattern to edit: the current track's, or if a group is current
        the first melody (or the first lane) in it. 0 without a pattern. */
    int currentLane() const;

    bool playsTrack (const PatternItem&, int track) const;

    /** The position within a pattern that is heard now, or nothing if it isn't playing. */
    std::optional<Ticks> positionInPattern (int pattern) const;

    /** Goes around the clip in the editors, and from then on around whichever is shown there. */
    void loopCurrentClip();

    /** The clip in the editors: the selected one, or else the one of its pattern at the playhead. 0 for none. */
    int currentClip() const;

private:
    juce::ListenerList<Listener> listeners;
    Tool currentTool = Tool::pointer;
    Marks currentMarks;

    void projectChanged (const commands::Step&) override;
    void projectPreviewed (const std::vector<commands::Change>&) override;
    void apply (const std::vector<commands::Change>&);
    void selectionChanged() override;

    JUCE_DECLARE_WEAK_REFERENCEABLE (Workspace)

public:
    Hints hints { *this };                  // last, because it reads all the others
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

    Status update (const std::vector<commands::Session::PropertyValue>& values)     { return workspace.session.updateGesture (values); }

    Status updateWith (const std::function<Status (commands::Transaction&)>& body)  { return workspace.session.updateGestureWith (body); }

    void commit()                           { if (std::exchange (isOpen, false)) workspace.session.commitGesture(); }
    void cancel()                           { if (std::exchange (isOpen, false)) workspace.session.cancelGesture(); }

private:
    Workspace& workspace;
    bool isOpen;

    JUCE_DECLARE_NON_COPYABLE (ProjectDrag)
};

inline Ref trackRef (int number)            { return { Kind::track, number }; }
inline Ref deviceRef (int number)           { return { Kind::device, number }; }
juce::String toJuce (std::string_view);          // from UTF-8
}
