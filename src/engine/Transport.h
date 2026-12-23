#pragma once

#include "engine/OutputLoudness.h"
#include "engine/OutputStage.h"

namespace daw
{
/** Playback of one project: position, loop, metronome, audition and levels.

    None of this is part of the song, so it isn't in the undo history and doesn't go through
    commands. Message thread only. The project must outlive it. */
class Transport
{
public:
    explicit Transport (const Project&);

    /** For another version of a project that is already open. It follows that project's playback. */
    Transport (const Project&, std::shared_ptr<SharedPlayback> ofOriginal);
    ~Transport();

    const std::shared_ptr<SharedPlayback>& sharedPlayback() const       { return shared; }

    //==============================================================================
    void play();

    /** Called just before play begins, for whoever plays along. */
    std::function<void()> onAboutToPlay;

    void stop();                                        // stays where it is
    void togglePlay();                                  // stopping goes back to where play began
    void returnToStart();                               // to where play began, then to the beginning
    bool isPlaying() const;

    /** The position that is heard now, allowing for the device's delay. */
    notation::Ticks position() const;
    double seconds() const;
    void setPosition (notation::Ticks);

    //==============================================================================
    struct Range
    {
        notation::Ticks start = 0, end = 0;
        bool operator== (const Range&) const = default;
    };

    void setLooping (bool);
    bool isLooping() const;
    void setLoopRange (Range);
    Range loopRange() const;

    void setMetronome (bool);
    bool isMetronomeOn() const;

    /** Plays a note on a track's instrument for a moment, to hear what is being edited. */
    void audition (int trackNumber, int pitch, int velocity);

    //==============================================================================
    /** The loudest sample since the last call, in decibels, for each side. */
    struct Level { float left = -100.0f, right = -100.0f; };
    struct TrackLevel { int track = 0; Level level; };

    /** Every track and group. Taking clears the readings, so only one place should do it. */
    const std::vector<TrackLevel>& takeTrackLevels();
    Level takeMasterLevel();

    /** The loudness of everything that goes to the audio device, so the metronome counts too.
        Integrated loudness, range and true peak are measured from when play began. */
    struct Loudness { float shortTerm = -100.0f, integrated = -100.0f, range = 0.0f, truePeak = -100.0f; };
    Loudness loudness() const;
    void restartLoudness();

private:
    struct Meter;

    te::Edit& edit;
    te::TransportControl& control;
    std::shared_ptr<SharedPlayback> shared;
    OutputStage stage;
    notation::Ticks playedFrom = 0;
    std::map<int, std::unique_ptr<Meter>> meters;       // by track number; 0 is the master
    std::vector<TrackLevel> levels;
    std::shared_ptr<OutputLoudness> outputLoudness;

    te::TimePosition toTime (notation::Ticks) const;
    notation::Ticks toTicks (te::TimePosition) const;
    Level take (int meterNumber, te::LevelMeasurer*);
};
}
