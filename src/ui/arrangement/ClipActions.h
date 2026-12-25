#pragma once

#include "ui/arrangement/ArrangementLayout.h"
#include "ui/support/Actions.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The edit actions as they apply to the selected clips: clipboard, slicing, moving by keys. */
class ClipActions
{
public:
    ClipActions (Workspace& w, ArrangementState& s) : workspace (w), state (s) {}

    std::function<void (TimeRange)> onReveal;           // brings what was just made into view

    bool canPerform (Action) const;
    void perform (Action);

    /** Cuts the selected clips at a time, or all clips there if none is selected. */
    void splitAt (Ticks);
    void split (int clip, Ticks);

    /** The part of a note clip that lies in the bar at this time, or nothing for audio. */
    std::optional<TimeRange> barIn (int clip, Ticks at) const;
    /** Cuts that bar out, gives it notes of its own and opens them. */
    void makeBarDifferent (int clip, Ticks at);

    /** Shows a clip in the editor for it, at what is heard of it, or else at this time in the song. */
    void openEditor (int clip, Ticks at) const;

    /** Turns the selected clips into audio, on a new track or, without the effects, in place. */
    void bounce (bool withEffects);

    /** Two audio clips on different tracks can go over into each other, as in a DJ mix. */
    bool canHandOver() const;
    void handOver();

    /** The first and last tick covered by the selected clips. */
    std::optional<TimeRange> extent() const;

private:
    struct Copied
    {
        int pattern = 0, track = 0;                 // audio has no pattern, but the track that it goes back to
        Ticks start = 0, length = 0, offset = 0;
        bool mute = false;
        juce::String file, settings;                // of audio: lines that begin with the name of a property
    };

    Workspace& workspace;
    ArrangementState& state;
    std::vector<Copied> clipboard;
    Ticks clipboardStart = 0;

    std::vector<const ClipItem*> selected() const;
    std::vector<ClipRef> refs() const;
    juce::String settled (const juce::StringArray& names) const;
    void copy();
    void paste();
    juce::String scriptFor (const Copied&, const juce::String& name, Ticks at) const;
    void duplicate();
    void nudge (Ticks);
    void resize (Ticks);
    void toggleMute();
    void makeUnique();
    juce::String positionText (Ticks) const;
    void split (const std::vector<const ClipItem*>&, Ticks);
    void select (const commands::Session::Outcome&);
};
}
