#pragma once

#include "engine/SoundPlayer.h"
#include "ui/library/LibraryItem.h"
#include "ui/library/MadePhrases.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Hearing what is in the library, one thing at a time and next to the project. Sounds play a short example in the
    song's key and tempo, and files play as they are or fitted to the song. */
class Previews
{
public:
    /** What stays the same from one project to the next. */
    struct Settings { bool isSynced = true; double volume = -6; };

    Previews (Workspace&, SoundPlayer&, MadePhrases&, Settings&);
    ~Previews()                             { player.stop(); }

    /** False for what can't be heard, such as a plugin. */
    bool play (const LibraryItem&);
    void stop()                             { player.stop(); }
    bool isPlaying() const                  { return player.isPlaying(); }
    std::optional<double> position() const  { return player.position(); }

    /** Starts making the examples of sounds that are likely to be wanted next, the likeliest first. */
    void prepare (const std::vector<library::SoundEntry>&);

    /** The key and tempo that examples have now. */
    commands::PhraseFit fit() const;

    /** What is heard, in words: "An example, in A minor like your bass", or what an effect does. Nothing if there is nothing to add. */
    juce::String describe (const LibraryItem&) const;

    bool isSynced() const                   { return settings.isSynced; }
    void setSynced (bool s)                 { settings.isSynced = s; }
    double volume() const                   { return settings.volume; }
    void setVolume (double decibels)        { settings.volume = decibels; player.setGain ((float) decibels); }

    /** How a thing is heard at a time of the computer's clock, in milliseconds. */
    SoundPlayer::Request requestFor (const LibraryItem&, double now) const;

    /** A preset by itself, made while it plays. */
    static SoundPlayer::Request requestFor (const presets::Preset&, const commands::PhraseFit&);

private:
    Workspace& workspace;
    SoundPlayer& player;
    MadePhrases& phrases;
    Settings& settings;
    mutable std::optional<std::pair<int, commands::PhraseFit>> known;       // with the revision it was worked out for

    std::optional<MadePhrases::Wanted> wantedFor (const library::SoundEntry&) const;
};
}
