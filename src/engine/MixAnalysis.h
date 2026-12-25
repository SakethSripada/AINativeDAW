#pragma once

#include "engine/Export.h"

namespace daw
{
namespace dsp { class SoundMeasurement; }

/** What a mix, a track or a recording sounds like, in numbers. */
struct SoundReport
{
    static constexpr std::size_t numBands = 7;
    static constexpr std::array<const char*, numBands> bandNames { "sub", "low", "lowmid", "mid", "himid", "presence", "air" };

    float loudness = -100, loudestShortTerm = -100, truePeak = -100, range = 0, crest = 0;
    std::array<float, numBands> bands {};       // dB against pink noise of the same level
    float sideShare = 0, correlation = 1, lowCorrelation = 1;       // low is below 160 Hz
    float lostInMono = 0, lostOnPhone = 0;      // dB that it is quieter there; the speaker of a phone starts at about 320 Hz

    /** Finished measurements only. */
    static SoundReport of (const dsp::SoundMeasurement&);
};

/** What a stretch of a project sounds like. The report itself is about the mix. */
struct MixReport : SoundReport
{
    struct Track
    {
        int number = 0;
        std::string name;
        float loudness = 0;                     // after its fader and those of its groups
        float share = 0;                        // of the sum of all tracks, weighted like loudness
        SoundReport sound;                      // at the same level
    };

    /** One of the parts that were asked for. */
    struct Part
    {
        SoundReport mix;
        std::vector<std::pair<int, float>> tracks;      // number and loudness, loudest first
    };

    /** The part of another recording that the mix is held against. */
    struct Reference
    {
        SoundReport sound;
        double start = 0, end = 0;              // seconds in its file
    };

    /** What the mixer shows of a track, a group or the master: what comes out of its own fader. */
    struct Strip
    {
        Ref channel;
        std::string name;
        float fader = 0, truePeak = 0, loudness = 0;
    };

    /** The most that a device turned down. */
    struct Reduction
    {
        int device = 0;
        Ref channel;
        std::string name;
        float most = 0;
    };

    struct Cover
    {
        int by = 0, covered = 0;                // tracks
        float lowest = 0, highest = 0, share = 0;
    };

    /** Two tracks that cancel each other below 150 Hz where both play, in decibels against waves that are unrelated. */
    struct LowClash
    {
        int first = 0, second = 0;              // tracks
        float now = 0;
        float best = 0, delay = 0;              // with the second this many milliseconds later
        float flipped = 0;                      // with its polarity the other way
    };

    std::vector<Track> tracks;                  // that make a sound, loudest first
    std::vector<Strip> strips;                  // that make a sound, in the order of the mixer, with the master last
    std::vector<Reduction> reductions;          // in the same order
    std::vector<Cover> covers;                  // worst first; estimates
    std::vector<LowClash> lowClashes;           // worst first
    std::vector<Part> parts;
    std::optional<Reference> reference;
};

/** Renders a stretch of a copy of a project once and measures the mix and every track in it.
    Playback and editing go on. Deleting it cancels. */
class MixAnalysis final : private juce::Thread
{
public:
    struct Reference
    {
        juce::File file;
        std::optional<double> start;            // seconds; its loudest stretch otherwise
    };

    struct Options
    {
        std::set<int> among;                    // looks for covering only among these tracks, or among all if there are none
        std::vector<notation::Ticks> parts;     // where a part starts that is also measured by itself, in order; each lasts until the next one
        std::optional<Reference> reference;     // a stretch as long as the range is measured
    };

    /** Message thread. */
    static Result<std::unique_ptr<MixAnalysis>> create (const Project&, std::pair<notation::Ticks, notation::Ticks> range, Options = {});
    ~MixAnalysis() override;

    /** The callback comes on the message thread, unless this is deleted first. */
    void start (std::function<void (const Result<MixReport>&)> callback);

    /** Measures before returning. For programs without a message loop. */
    Result<MixReport> runNow();

private:
    MixAnalysis (std::unique_ptr<juce::TemporaryFile>, std::unique_ptr<Export>, Options);

    struct Source
    {
        int number = 0;
        std::string name;
        float groupGain = 1;
        te::Plugin::Ptr tap;
    };

    std::unique_ptr<juce::TemporaryFile> file;
    std::unique_ptr<Export> render;
    Options options;
    std::vector<double> partStarts;             // seconds after the start of the range
    std::vector<Source> sources;

    struct Channel
    {
        Ref ref;
        std::string name;
        float fader = 0;
        te::Plugin::Ptr tap;
    };
    std::vector<Channel> channels;              // with the tracks among them
    std::function<void (const Result<MixReport>&)> onFinished;
    std::shared_ptr<bool> isAlive = std::make_shared<bool> (true);      // message thread only

    Status measureMix (MixReport&) const;
    void measureTracks (MixReport&) const;
    void findLowClashes (MixReport&, const std::vector<const Source*>& heard) const;
    void measureStrips (MixReport&) const;
    Status measureReference (MixReport&) const;
    void run() override;
};
}
