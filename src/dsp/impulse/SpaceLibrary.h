#pragma once

#include "dsp/impulse/Impulse.h"
#include <mutex>
#include <string_view>

namespace daw::dsp
{
/** The spaces that come with the program. All of them are worked out here, from the shape of a room, a
    sheet of metal, a coil or a box, and none is a recording. Each is made when it is first needed, which
    takes up to half a second, and is then shared until the program ends. */
class SpaceLibrary
{
public:
    // Projects save positions in this list, so entries may only be added at the end.
    static constexpr std::array<std::string_view, 30> names
    {
        "Vocal Booth", "Tiled Bathroom", "Bedroom", "Wooden Studio", "Drum Room", "Stone Stairwell",
        "Chamber Hall", "Concert Hall", "Church", "Cathedral", "Warehouse",
        "Bright Plate", "Dark Plate", "Small Foil",
        "Short Spring", "Long Spring", "Loose Spring",
        "Telephone", "Pocket Radio", "Laptop", "Megaphone", "Television", "Car Stereo",
        "Metal Tank", "Glass Bowls", "Open Strings", "Endless Fog", "Sudden Stop", "Falling Drops", "Singing Cave"
    };

    static const SpaceLibrary& shared();

    /** Any thread but the audio thread. */
    ImpulsePtr space (int index) const;

private:
    struct Entry
    {
        std::once_flag once;
        ImpulsePtr impulse;
    };

    mutable std::array<Entry, names.size()> entries;
};
}
