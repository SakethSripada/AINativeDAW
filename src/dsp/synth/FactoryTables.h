#pragma once

#include "dsp/synth/Wavetable.h"
#include <array>
#include <string_view>

namespace daw::dsp
{
/** The built-in wavetables and noise loops, generated in code. They are built once per process,
    on the first call, and shared by every instance. Not for the audio thread. */
class FactoryTables
{
public:
    // Projects save positions in these lists, so entries may only be added at the end.
    static constexpr std::array<std::string_view, 16> names {
        "Basic shapes", "Pulse width", "Harmonic sweep", "Vowels", "Growl", "FM bell", "FM reese", "Sync lead",
        "Wavefold", "Drawbars", "Bit steps", "Phaser", "Glass", "Strings", "Saturated sub", "Hollow" };

    static constexpr std::array<std::string_view, 6> noiseNames {
        "White", "Pink", "Brown", "Breath", "Crackle", "Digital" };

    /** Frames of the first table. */
    enum BasicShape { saw, square, triangle, sine };

    /** The rate at which noise loops have their intended colour. */
    static constexpr double noiseRate = 96000;

    static const FactoryTables& shared();

    const Wavetable& table (int index) const    { return *tables[(std::size_t) index]; }
    const Wavetable& noise (int index) const    { return *noises[(std::size_t) index]; }

private:
    FactoryTables();

    std::array<std::shared_ptr<const Wavetable>, names.size()> tables;
    std::array<std::shared_ptr<const Wavetable>, noiseNames.size()> noises;
};
}
