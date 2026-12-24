#pragma once

#include "engine/Transport.h"
#include "ui/controls/Meter.h"
#include "ui/support/FrameClock.h"
#include "ui/support/Selection.h"
#include <unordered_map>

namespace daw::ui
{
/** The levels that every meter in the window shows. Reading a level clears it, so it is read
    here once per frame and views look at the result. Add it to the clock before any view. */
class Levels final : public FrameClock::Client
{
public:
    explicit Levels (Transport& t) : source (&t) {}

    /** Shows another project's levels, while that is what is heard. It must outlive this or the next call. */
    void setSource (Transport& t)       { source = &t; }

    struct Channel
    {
        Ballistics left, right;
        float highest = -100.0f;            // since play began, or since it was cleared
        bool hasClipped = false;            // until it is cleared
    };

    /** A track, or the master for masterChannel. */
    const Channel& track (int number) const
    {
        if (number == masterChannel) return masterChannelLevels;
        static const Channel silent;
        const auto c = channels.find (number);
        return c != channels.end() ? c->second : silent;
    }

    const Channel& master() const       { return masterChannelLevels; }

    void clearHighest (int number)      { if (number == masterChannel) forget (masterChannelLevels); else forget (channels[number]); }

    void clearAllHighest()
    {
        for (auto& [number, c] : channels) forget (c);
        forget (masterChannelLevels);
    }

    void frame (double seconds) override
    {
        const bool isPlaying = source->isPlaying();
        if (isPlaying && ! wasPlaying) forgetPeaks();
        wasPlaying = isPlaying;

        for (auto& [number, level] : source->takeTrackLevels()) hear (number, level, seconds);
        hear (masterChannel, source->takeMasterLevel(), seconds);
    }

    /** The loudest of a channel since the frame before. */
    void hear (int number, Transport::Level level, double seconds)
    {
        update (number == masterChannel ? masterChannelLevels : channels[number], level, seconds);
    }

private:
    Transport* source;
    std::unordered_map<int, Channel> channels;
    Channel masterChannelLevels;
    bool wasPlaying = false;

    /** What clipped stays marked until someone has seen it. */
    void forgetPeaks()
    {
        for (auto& [number, c] : channels) c.highest = -100.0f;
        masterChannelLevels.highest = -100.0f;
    }

    static void forget (Channel& c)     { c.highest = -100.0f; c.hasClipped = false; }

    static void update (Channel& c, Transport::Level level, double seconds)
    {
        c.left.update (level.left, seconds);
        c.right.update (level.right, seconds);
        const auto loudest = juce::jmax (level.left, level.right);
        c.highest = juce::jmax (c.highest, loudest);
        c.hasClipped = c.hasClipped || loudest > 0.0f;
    }
};
}
