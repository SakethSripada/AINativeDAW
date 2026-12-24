#pragma once

#include "dsp/synth/TableFormulas.h"
#include "dsp/synth/Wavetable.h"
#include <atomic>
#include <memory>
#include <mutex>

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

    /** The rate at which noise loops have their intended colour. */
    static constexpr double noiseRate = 96000;

    static const FactoryTables& shared();

    /** Builds what isn't there yet, so not for the audio thread. */
    const Wavetable& table (int index) const    { return tables[(std::size_t) index].get(); }
    const Wavetable& noise (int index) const    { return noises[(std::size_t) index].get(); }

    /** For the audio thread: null if it isn't built yet, and then a worker builds it. */
    const Wavetable* tableIfReady (int index) const     { return ifReady (tables[(std::size_t) index]); }
    const Wavetable* noiseIfReady (int index) const     { return ifReady (noises[(std::size_t) index]); }

    ~FactoryTables();

private:
    FactoryTables();

    using Build = std::shared_ptr<const Wavetable> (*) (int index);

    struct Entry
    {
        const Wavetable& get() const;

        Build build = nullptr;
        int index = 0;
        mutable std::once_flag once;
        mutable std::shared_ptr<const Wavetable> owned;
        mutable std::atomic<const Wavetable*> ready { nullptr };
        mutable std::atomic<bool> isWanted { false };
    };

    class Worker;

    std::array<Entry, names.size()> tables;
    std::array<Entry, noiseNames.size()> noises;
    std::unique_ptr<Worker> worker;

    const Wavetable* ifReady (const Entry&) const;
};
}
