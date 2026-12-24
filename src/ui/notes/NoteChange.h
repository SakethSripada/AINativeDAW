#pragma once

#include "ui/notes/NotesCanvas.h"
#include "ui/support/NoteDrag.h"

namespace daw::ui
{
/** What the drags that change notes share: one undo step, notes that fly to where they are put, and the
    way back if the drag is abandoned. */
class NoteChange : public CanvasDrag
{
public:
    explicit NoteChange (NotesCanvas& c)
        : canvas (c), workspace (c.workspace), channel (c.shown().track()), lengthBefore (c.state.nextLength), velocityBefore (c.state.nextVelocity) {}

    ~NoteChange() override
    {
        canvas.sound.release();
        if (! change) return;
        const auto expected = canvas.state.motion.expect ({ places, first, motion::time::appear });
        change.reset();
        workspace.selection.setNotes (selected);
        canvas.state.nextLength = lengthBefore;
        canvas.state.nextVelocity = velocityBefore;
    }

    void finish() override
    {
        if (change) change->commit();
        change.reset();
    }

    juce::String describe() const override      { return text; }

protected:
    NotesCanvas& canvas;
    Workspace& workspace;
    const int channel;
    std::optional<NoteDrag> change;
    juce::String text;

    void begin (const char* label)
    {
        if (change) return;
        selected = workspace.selection.notes();
        change.emplace (workspace, canvas.shown().pattern(), label);
    }

    /** From here on, the notes that this drag moves are known by their order. */
    void follow (const NoteList& notes)         { first = places = placesOf (notes); }

    void set (NoteList notes, NoteMotion::Act act = {})
    {
        if (std::exchange (hasWritten, true) && notes == canvas.notes()) return;
        const auto expected = canvas.state.motion.expect (std::move (act));
        if (const auto status = change->update ({ { channel, std::move (notes) } }); ! status) workspace.report (status.error());
    }

    /** Writes the notes that are followed, in their order, among the others. */
    void setMoved (NoteList moved, NoteList others)
    {
        auto now = placesOf (moved);
        const NoteMotion::Act act { places, now };
        set (edits::join ({ std::move (moved), std::move (others) }), act);
        places = std::move (now);
    }

    void hear (int pitch, int velocity)
    {
        if (std::exchange (heard, pitch) != pitch && canvas.state.playsNotes) canvas.sound.press (channel, pitch, velocity);
    }

    /** Of a note that is pressed. While the song plays it sounds by itself. */
    void hearNote (int pitch, int velocity)     { if (! workspace.transport.isPlaying()) hear (pitch, velocity); }

    juce::String nameOf (int pitch) const       { return pitchName (pitch, canvas.state.key); }

private:
    std::vector<NoteKey> selected;              // before the drag
    std::vector<NotePlace> first, places;
    const Ticks lengthBefore;
    const int velocityBefore;
    int heard = -1;
    bool hasWritten = false;
};
}
