#pragma once

#include "engine/Metronome.h"
#include "engine/OutputLoudness.h"
#include "engine/OutputStage.h"
#include "model/SongLoop.h"

namespace daw
{
/** Playback of one project: position, loop, metronome, audition and levels.

    None of this is part of the song, so it isn't in the undo history and doesn't go through
    commands. The loop is saved with the project. Message thread only. The project must outlive it. */
class Transport : private juce::Timer
{
public:
    explicit Transport (const Project&);

    /** For another version of a project that is already open. It follows that project's playback. */
    Transport (const Project&, std::shared_ptr<SharedPlayback> ofOriginal);
    ~Transport() override;

    const std::shared_ptr<SharedPlayback>& sharedPlayback() const       { return shared; }

    //==============================================================================
    void play();

    /** Called just before play begins, for whoever plays along. */
    std::function<void()> onAboutToPlay;

    void stop();                                        // stays where it is
    void stopAndReturn();                               // to where play began, unless the user wants to stay
    void togglePlay();                                  // and returns too
    void returnToStart();                               // to where play began, then to the beginning
    bool isPlaying() const;

    /** Whether the playhead stays where it is when playing ends, rather than go back to where it began. */
    void setStaysWhereStopped (bool stays)              { staysWhereStopped = stays; }

    /** Starts recording what the engine's inputs are ready for, from the playhead on. Going around
        the whole song would cut a recording at its end, so then it plays on and the song grows.
        The clicks before it only come if nothing is playing yet. */
    bool record (int countInBars);

    /** The position that is heard now, allowing for the device's delay. */
    notation::Ticks position() const;
    double seconds() const;
    void setPosition (notation::Ticks);

    /** Called when the playhead went somewhere else, for whoever shows where it is. */
    std::function<void (notation::Ticks)> onJump;

    //==============================================================================
    /** What is changed here during a recording holds once that is over. */
    using Range = songloop::Range;

    /** Off, playback ends with the last bar that has a clip, once its sound has faded. */
    void setLooping (bool);
    bool isLooping() const;

    void setLoopMode (LoopMode);
    LoopMode loopMode() const;
    void setLoopRange (Range);                          // and goes around that

    /** Goes around the clip, or the pass of its notes that the playhead is in. To follow what is
        selected, let the round that plays end first. */
    enum class When { now, afterRound };
    void setLoopedClip (int number, When = When::now);
    int loopedClip() const;

    /** Everything that the user chose about it, to be set back when a drag is canceled. */
    songloop::Settings loopSettings() const             { return songloop::read (project); }
    void setLoopSettings (const songloop::Settings& s)  { change (s); applyLoop(); }

    /** The bars that were last set by hand. */
    Range chosenRange() const;

    /** What playback goes around, or would with the loop on. */
    Range loopRange() const;

    /** What it goes around at this moment, which a change of the loop may still wait for. */
    std::optional<Range> playingLoop() const;

    /** To be called after the song changed: the loop follows its bars and clips. The playhead
        only goes elsewhere for it when a round ends. */
    void refreshLoop();

    /** Goes around these bars or, without any, plays straight on. The user's loop is back when playback stops. */
    void borrowLoop (std::optional<Range>);

    //==============================================================================
    void setMetronome (bool);
    bool isMetronomeOn() const;
    metronome::Volume metronomeVolume() const;
    void setMetronomeVolume (metronome::Volume);

    /** Plays a note on a track's instrument, to hear what is being edited: for a moment, or
        until it is let go. */
    enum class Audition { brief, held };
    void audition (int trackNumber, int pitch, int velocity, Audition = Audition::brief);
    void endAudition();

    /** Lets a loop that has to wait take over, and ends playback after the song. This happens by
        itself many times a second. */
    void update();

    //==============================================================================
    /** The loudest sample since the last call, in decibels, for each side. */
    struct Level { float left = -100.0f, right = -100.0f; };
    struct TrackLevel { int track = 0; Level level; };

    /** Every track and group. Taking clears the readings, so only one place should do it. */
    const std::vector<TrackLevel>& takeTrackLevels();
    Level takeMasterLevel();

    /** The loudness of the song as it is heard, without the metronome and what the library plays.
        Integrated loudness, range and true peak are measured from when play began. */
    struct Loudness { float shortTerm = -100.0f, integrated = -100.0f, range = 0.0f, truePeak = -100.0f; };
    Loudness loudness() const;
    void restartLoudness();

private:
    static constexpr int updatesPerSecond = 30, fadeMeter = -1;
    struct Meter;
    struct Loop { bool isOn = false; Range range; };

    const Project& project;
    te::Edit& edit;
    te::TransportControl& control;
    std::shared_ptr<SharedPlayback> shared;
    OutputStage stage;
    notation::Ticks playedFrom = 0;
    bool staysWhereStopped = false;

    Loop own;                                           // the user's, worked out from the song when either changed
    std::optional<Loop> borrowed;
    bool isLoopWaiting = false;                         // for the end of the round
    notation::Ticks songEnd = 0;
    bool stopsAtSongEnd = false;                        // it was before the end at some time
    double soundUntil = 0;                              // seconds; when it was last heard after the end
    int auditioned = 0;                                 // the track
    std::map<int, std::unique_ptr<Meter>> meters;       // by track number; 0 is the master, and fadeMeter it again for the end of the song
    std::vector<TrackLevel> levels;
    std::shared_ptr<OutputLoudness> outputLoudness;

    te::TimePosition toTime (notation::Ticks) const;
    notation::Ticks toTicks (te::TimePosition) const;
    te::AudioTrack* audioTrack (int number) const;
    Level take (int meterNumber, te::LevelMeasurer*);

    Loop wantedLoop() const                             { return borrowed ? *borrowed : own; }
    void readLoop();
    void change (const songloop::Settings&);
    void applyLoop();
    void setEngineLoop (bool isOn, te::TimeRange);
    void takeLoopWhenReady();
    void stopAfterSong();
    te::TimePosition playhead() const;
    void timerCallback() override                       { update(); }
};
}
