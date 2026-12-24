#pragma once

#include "dsp/core/BuiltOnDemand.h"
#include "dsp/synth/TableFormulas.h"
#include "dsp/synth/Wavetable.h"

namespace daw::dsp
{
/** The built-in wavetables and noise loops, generated in code. Each is built when it is first
    needed, because all of them would take a second and a hundred megabytes, and is then shared
    by every instance until the program ends. */
class FactoryTables
{
    static constexpr std::array<std::string_view, 16> ownNames {
        "Basic shapes", "Pulse width", "Harmonic sweep", "Vowels", "Growl", "FM bell", "FM reese", "Sync lead",
        "Wavefold", "Drawbars", "Bit steps", "Phaser", "Glass", "Strings", "Saturated sub", "Hollow" };

public:
    // Projects save positions in these lists, so entries may only be added at the end.
    static constexpr auto names = []
    {
        std::array<std::string_view, ownNames.size() + tableFormulas.size()> all {};
        for (std::size_t i = 0; i < all.size(); ++i) all[i] = i < ownNames.size() ? ownNames[i] : tableFormulas[i - ownNames.size()].name;
        return all;
    }();

    static constexpr std::array<std::string_view, 6> noiseNames {
        "White", "Pink", "Brown", "Breath", "Crackle", "Digital" };

    /** Frames of the first table. */
    enum BasicShape { saw, square, triangle, sine };

    /** The rate at which noise loops have their intended color. */
    static constexpr double noiseRate = 96000;

    static const FactoryTables& shared();

    /** Builds what isn't there yet, so not for the audio thread. */
    const Wavetable& table (int index) const            { return tables.get (index); }
    const Wavetable& noise (int index) const            { return noises.get (index); }

    /** For the audio thread: null if it isn't built yet, and then a worker builds it. */
    const Wavetable* tableIfReady (int index) const     { return tables.ifReady (index); }
    const Wavetable* noiseIfReady (int index) const     { return noises.ifReady (index); }

private:
    FactoryTables();

    BuiltOnDemand<Wavetable> tables, noises;
};
}
