#pragma once

#include "engine/Transport.h"
#include "model/Project.h"

namespace daw::recording
{
using notation::Ticks;

/** What a recording has taken in so far, to be shown while it runs. The clips are made from what the engine
    keeps, not from this. Message thread only. */
class Heard
{
public:
    struct Note { int pitch = 0; Ticks start = 0, end = 0; bool isHeld = false; };

    /** The highest and lowest of the sound at a place in the song. */
    struct Peak { float low = 0.0f, high = 0.0f; };

    Heard (te::TransportControl&, const Transport&);

    /** Before a recording. With takes, only the round that runs is shown. */
    void start (Ticks from, bool showsOneRound);

    /** To be called for every frame. True if notes began or ended. */
    bool update();

    const std::vector<Note>& notes (int track) const;
    bool hasSound (int track) const                 { return waves.contains (track); }
    std::optional<Peak> peak (int track, Ticks from, Ticks to) const;

    /** The furthest place in the song that it has come to. */
    Ticks reached() const                           { return furthest; }

private:
    te::TransportControl& control;
    const Transport& transport;
    std::map<int, std::vector<Note>> played;
    std::map<int, te::RecordingThumbnailManager::Thumbnail::Ptr> waves;
    Ticks first = 0, last = 0, furthest = 0;
    bool isOneRound = false;

    void take (int track, const juce::MidiMessage&);
    void nextRound (Ticks end);
};
}
