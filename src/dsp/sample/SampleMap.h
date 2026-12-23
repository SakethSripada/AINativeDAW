#pragma once

#include "SampleBuffer.h"
#include <optional>

namespace daw::dsp
{
/** A sample and the notes it answers to. */
struct SampleZone
{
    std::shared_ptr<const SampleBuffer> buffer;
    int lowKey = 0, highKey = 127;
    float lowVelocity = 0, highVelocity = 1;
    std::optional<float> root {};                       // the pitch at original speed; unset uses the device's root
    float tuning = 0;                                   // semitones
    float gain = 1, pan = 0;
    int chokeGroup = 0;                                 // 0 uses the device's group
    int roundRobinPosition = 0, roundRobinLength = 1;   // plays on every nth press of a key

    struct Loop { std::int64_t start = 0, end = 0; };   // frames
    std::optional<Loop> loop {};                        // unset uses the device's loop points
};

/** Everything a sampler plays. Build it on the message thread, then hand it over whole. */
struct SampleMap
{
    std::vector<SampleZone> zones;

    static std::shared_ptr<const SampleMap> single (std::shared_ptr<const SampleBuffer> buffer)
    {
        auto map = std::make_shared<SampleMap>();
        map->zones.push_back ({ .buffer = std::move (buffer) });
        return map;
    }
};
}
