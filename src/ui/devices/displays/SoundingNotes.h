#pragma once

#include "ui/devices/ShownDevice.h"

namespace daw::ui
{
/** The notes that a device plays and how long ago each began, for drawings that move with them. */
class SoundingNotes
{
public:
    /** Forgets a note this many seconds after its key was struck, or let go if that comes later. Notes that began while nobody
        looked, because the drawing was hidden, are left out. */
    explicit SoundingNotes (double secondsKept) : longest (secondsKept) {}

    struct Note
    {
        int key = 0;
        float velocity = 0.0f;
        bool isHeld = false;
        double struck = 0.0, released = 0.0;        // when, on the clock given to update()
        double age = 0.0, sinceRelease = 0.0;       // in seconds, at the last update; the second is 0 while it is held
    };

    /** Once per frame. True while there is something to draw, and once more when that ends. */
    bool update (const ShownDevice&, double seconds);

    /** One for each key, in the order in which they were struck. */
    const std::vector<Note>& all() const            { return notes; }
    const Note* latest() const                      { return notes.empty() ? nullptr : &notes.back(); }
    /** True in the frame in which at least one began. */
    bool hasNew() const                             { return isAnyNew; }

private:
    const double longest;
    std::vector<Note> notes;
    std::vector<std::uint32_t> strikes;             // of each key, as last seen; empty before the first look
    bool isAnyNew = false;
    const void* source = nullptr;                   // the engine's object, which undo can replace
    double lastLook = 0.0;
};

/** Plays a key of the device from its drawing, until the mouse is let go. */
class PlayingByMouse
{
public:
    explicit PlayingByMouse (ShownDevice& d) : device (d) {}
    ~PlayingByMouse()                               { release(); }

    void play (int key, int velocity);
    void release();
    std::optional<int> key() const                  { return playing; }

private:
    ShownDevice& device;
    std::optional<int> playing;
};

/** The time that drawings of notes go by, in seconds. */
inline double secondsNow()                          { return juce::Time::getMillisecondCounterHiRes() * 0.001; }
}
