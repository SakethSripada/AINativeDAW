#pragma once

#include "engine/Export.h"

namespace daw
{
/** What a stretch of a project sounds like, in numbers. */
struct MixReport
{
    static constexpr std::size_t numBands = 7;
    static constexpr std::array<const char*, numBands> bandNames { "sub", "low", "lowmid", "mid", "himid", "presence", "air" };

    float loudness = 0, loudestShortTerm = 0, truePeak = 0, range = 0, crest = 0;
    std::array<float, numBands> bands {};       // dB against pink noise of the same level
    float sideShare = 0, correlation = 1, lowCorrelation = 1;       // low is below 160 Hz

    struct Track
    {
        int number = 0;
        std::string name;
        float loudness = 0;                     // after its fader and those of its groups
        float share = 0;                        // of the sum of all tracks, weighted like loudness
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

    std::vector<Track> tracks;                  // that make a sound, loudest first
    std::vector<Strip> strips;                  // that make a sound, in the order of the mixer, with the master last
    std::vector<Reduction> reductions;          // in the same order
    std::vector<Cover> covers;                  // worst first; estimates
};

/** Renders a stretch of a copy of a project once and measures the mix and every track in it.
    Playback and editing go on. Deleting it cancels. */
class MixAnalysis final : private juce::Thread
{
public:
    /** Message thread. Only looks for covering among these tracks, or among all if there are none. */
    static Result<std::unique_ptr<MixAnalysis>> create (const Project&, std::pair<notation::Ticks, notation::Ticks> range, std::set<int> among = {});
    ~MixAnalysis() override;

    /** The callback comes on the message thread, unless this is deleted first. */
    void start (std::function<void (const Result<MixReport>&)> callback);

    /** Measures before returning. For programs without a message loop. */
    Result<MixReport> runNow();

private:
    MixAnalysis (std::unique_ptr<juce::TemporaryFile>, std::unique_ptr<Export>, std::set<int> among);

    struct Source
    {
        int number = 0;
        std::string name;
        float groupGain = 1;
        te::Plugin::Ptr tap;
    };

    std::unique_ptr<juce::TemporaryFile> file;
    std::unique_ptr<Export> render;
    std::set<int> compared;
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
    void measureStrips (MixReport&) const;
    void run() override;
};
}
