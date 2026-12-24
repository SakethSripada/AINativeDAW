#pragma once

#include "commands/Silence.h"
#include "commands/Transaction.h"
#include "model/ClipTakes.h"
#include "model/SongTime.h"
#include "notation/Notes.h"
#include "ui/support/Automation.h"
#include "ui/support/Selection.h"
#include "ui/support/TimeAxis.h"
#include <map>
#include <optional>
#include <set>
#include <unordered_map>
#include <vector>

namespace daw::ui
{
/** Part of a track's sound that also goes to another track. */
struct SendItem
{
    int number = 0, to = 0;                                 // a device number, and the track that receives
    double level = 0.0;
    bool isBeforeFader = false, isActive = true;
};

struct TrackItem
{
    int number = 0, parent = 0, depth = 0, children = 0;    // parent 0 is the top level
    bool isGroup = false, mute = false, solo = false;
    bool isSoloSafe = false;                                // heard whatever is soloed, as a shared reverb is
    bool isSilenced = false;                                // because another track is soloed
    juce::String name;
    std::string soundKind;                                  // "keys", see library/SoundKinds.h; empty for a group and without an instrument
    juce::Colour color;
    double volume = 0.0, pan = 0.0, width = 100.0;          // of the stereo image, in percent
    bool isDrums = false;                                   // a drum, or a group with nothing but drums in it
    bool isDown = false;                                    // see commands::isDown
    int root = 60;
    std::vector<SendItem> sends;
};

struct PatternItem
{
    int number = 0, owner = 0, uses = 0;
    Ticks length = 0;
    juce::String name;
    std::vector<int> channels;                              // the tracks it plays, in lane order
    notation::ChannelNotes notes;
    int edition = 0;                                        // goes up whenever notes or lanes change
};

/** What an audio clip plays. */
struct AudioItem
{
    juce::File file;
    juce::String name;
    double offset = 0, total = 0;                           // seconds in the file, turned around if reversed
    std::vector<daw::audioclips::Timing::Line> lines;       // the way through the file, over the length of the clip
    bool loops = false, reversed = false;
    float gain = 1.0f;
    Ticks fadeIn = 0, fadeOut = 0;
    te::AudioFadeCurve::Type fadeInCurve = te::AudioFadeCurve::linear, fadeOutCurve = te::AudioFadeCurve::linear;
};

struct ClipItem
{
    int number = 0, pattern = 0, owner = 0;                 // owner is the track or group it plays on; pattern is 0 for audio
    Ticks start = 0, length = 0, offset = 0;
    bool mute = false;
    daw::takes::Choice take;
    daw::takes::Window takesIn;         // the place that the takes share
    std::optional<AudioItem> audio;
    int edition = 0;                                        // goes up whenever the audio is read again

    Ticks end() const       { return start + length; }
};

struct DeviceItem
{
    int number = 0;
    std::string type;                                       // the id of a built-in device; empty for a plugin
    juce::String name;
    bool isInstrument = false, isActive = true;
    bool isBroken = false;                                  // a plugin that isn't installed or didn't load
    bool hasWindow = false;                                 // not a plugin that draws nothing of its own
    bool canListen = false;                                 // to another track in place of its own input
    int listensTo = 0;                                      // the track, or 0
    bool showsReduction = false;                            // it can say by how much it turns down
};

struct SectionItem
{
    int number = 0;
    juce::String name;
    Ticks start = 0, end = 0;
    juce::Colour color;
};

/** The project as flat arrays that views draw from, kept up to date from the changes that
    commands report. Reading the engine's own objects while painting would be far too slow. */
class Scene
{
public:
    enum Part { tracks = 1, mixer = 2, clips = 4, patterns = 8, song = 16, devices = 32, sections = 64, automation = 128, modulation = 256, everything = 511 };

    explicit Scene (const Project&);

    void reload();

    /** Reads again what these changes touched and returns the parts that differ. */
    int update (const std::vector<commands::Change>&);

    const std::vector<TrackItem>& trackList() const         { return trackItems; }
    const std::vector<ClipItem>& clipList() const           { return clipItems; }       // by start
    const std::vector<PatternItem>& patternList() const     { return patternItems; }

    /** In the order that sound passes through them. The master is masterChannel. */
    const std::vector<DeviceItem>& devicesOn (int track) const;
    const DeviceItem* device (int number) const;
    int channelOf (int device) const;                       // the track it is on, or 0

    /** The tracks that something is sent to, in track order. */
    const std::vector<int>& receivers() const               { return receiverList; }
    const std::vector<SectionItem>& sectionList() const     { return sectionItems; }    // by start

    /** By channel, in the order of the track list, and in the order of the devices on it. */
    const std::vector<AutomationItem>& automationList() const   { return automationItems; }
    const AutomationItem* curve (const AutomationKey&) const;   // null if it isn't automated
    bool isAutomated (int channel) const;

    const TrackItem* track (int number) const;

    /** False if it is muted, or its group, or left out because others are soloed. True for the master. */
    bool isHeard (int track) const;

    /** Why the clips of a track can't be heard. Its cause is none if they can, or if it has none. */
    commands::Silence silenceOf (int track) const           { const auto found = silent.find (track); return found != silent.end() ? found->second : commands::Silence(); }

    /** In a few words, such as "Bass is soloed". */
    juce::String silenceText (int track) const              { return juce::String::fromUTF8 (commands::describe (project, silenceOf (track)).c_str()); }

    const PatternItem* pattern (int number) const;
    const ClipItem* clip (int number) const;
    const SectionItem* section (int number) const;

    /** A clip that isn't in the project, for the editors to write in. It and its pattern are found as
        newNumber, but no list has them. */
    void setNew (std::optional<std::pair<ClipItem, PatternItem>> made)      { added = std::move (made); }

    /** The clip of a pattern that plays at this time, or nullptr. */
    const ClipItem* clipAt (int pattern, Ticks) const;

    /** Where the last clip ends. */
    Ticks length() const                                    { return songEnd; }

    /** The first bar's length, which grids are measured in. */
    Ticks bar() const                                       { return ticksPerBar; }
    const notation::BarMap& bars() const                    { return barMap; }

    /** The bars that a pattern's notes are written in: the meter where it plays first. */
    notation::BarMap barsIn (int pattern) const;
    Ticks barIn (int pattern) const                         { return barsIn (pattern).changes().front().meter.bar(); }
    double masterVolume() const                             { return masterLevel; }
    /** At the start of the song. */
    double tempo() const                                    { return tempoList.front().bpm; }
    double tempoAt (Ticks t) const                          { return daw::songtime::tempoAt (tempoList, t); }
    const std::vector<daw::songtime::TempoChange>& tempos() const  { return tempoList; }
    const juce::String& meter() const                       { return songMeter; }
    const juce::String& key() const                         { return songKey; }

private:
    const Project& project;
    std::map<int, commands::Silence> silent;
    std::vector<TrackItem> trackItems;
    std::vector<int> receiverList;
    std::vector<ClipItem> clipItems;
    std::vector<PatternItem> patternItems;
    std::map<int, std::vector<DeviceItem>> deviceItems;     // by track
    std::vector<SectionItem> sectionItems;
    std::vector<AutomationItem> automationItems;
    std::unordered_map<int, std::size_t> trackPlaces, patternPlaces, clipPlaces;
    Ticks ticksPerBar = 4 * notation::ticksPerBeat;
    double masterLevel = 0.0;
    notation::BarMap barMap;
    std::vector<daw::songtime::TempoChange> tempoList { {} };
    juce::String songMeter, songKey;
    int editions = 0;
    Ticks songEnd = 0;
    std::set<int> drumTracks;
    std::vector<int> drumsReadFrom;                         // the tracks and instruments that it was found from
    std::optional<std::pair<ClipItem, PatternItem>> added;

    bool isSend (int device) const;
    void readTracks();
    void readDevices();
    void readDrums (bool isForced);
    bool readSilence();
    void readPatterns();
    void readPatterns (const std::set<int>& numbers);
    void readPattern (PatternItem&, const juce::ValueTree&);
    void readClips();
    void readClips (const std::vector<int>& numbers);
    void readSong();
    void readSections();
    void readAutomation();
    void readAutomation (const std::vector<AutomationKey>&);
    void indexClips();
};
}
