#pragma once

#include "dsp/Processor.h"
#include <optional>
#include <string>
#include <vector>

namespace daw::dsp
{
/** What somebody changed about the slices of a recording. It refers to places in the recording, in
    seconds, rather than to slice numbers, so it survives a change of settings.

    As text it is a list such as "+0.512 -1.25 0.7:pitch=2,gain=-6,reverse": a cut that was added, one
    that was taken out, and changes to the slice that sounds at a place. */
struct SliceEdits final : PreparedData
{
    /** Applies to whichever slice contains the place. */
    struct Tweak
    {
        double seconds = 0;
        float decibels = 0, pan = 0, semitones = 0;     // pan from -1 to 1
        bool reverse = false;

        bool operator== (const Tweak&) const = default;
        bool isPlain() const                            { return *this == Tweak { seconds }; }
    };

    static constexpr std::size_t mostOfEach = 128;

    std::vector<double> added, removed;                 // where slices start
    std::vector<Tweak> tweaks;

    static constexpr double sameSeconds = 0.002;        // closer than this, two cuts are one

    /** A new cut. */
    void add (double seconds);

    /** No cut there any more. */
    void remove (double seconds);

    /** What is changed about a slice, plain if nothing is yet. */
    Tweak tweakIn (double start, double end) const;
    void setTweak (double start, double end, Tweak);

    /** Null if the text is wrong, with the reason. */
    static std::shared_ptr<const SliceEdits> parse (std::string_view, std::string& error);
    std::string toString() const;
};
}
