#pragma once

#include "modulation/FollowerTap.h"
#include "modulation/Published.h"
#include "modulation/Shapes.h"
#include <tracktion_engine/tracktion_engine.h>

namespace daw::modulation
{
namespace te = tracktion;

/** The taps of one follower, by the device each listens for. */
struct FollowerTaps
{
    using List = std::vector<std::pair<te::EditItemID, std::shared_ptr<FollowerTap>>>;
    Published<List> list;
};

/** When a value is wanted, and for which device. */
struct Moment
{
    double seconds = 0;                         // from the start of the song
    double sinceStop = 0;                       // while the song stands still, how long; else 0
    te::EditItemID device {};
};

/** Everything that the value of one modulator depends on, copied out of the project so that any
    thread can work it out for any moment. Never changes once it is made. */
class Plan
{
public:
    struct Point { double seconds = 0; float level = 0, bend = 0; };
    struct Route { std::size_t source = 0; float offset = 0, amount = 0, bend = 0; };

    /** A setting of a modulator, which can be automated and driven by other modulators. */
    struct Setting
    {
        float value = 0;                        // unless it moves
        float level = 0;                        // the same from 0 to 1
        juce::NormalisableRange<float> range;
        std::vector<Point> points;
        std::vector<Route> routes;

        bool moves() const                      { return ! points.empty() || ! routes.empty(); }
    };

    struct Source
    {
        Type type = Type::macro;
        std::vector<Setting> settings;          // in the order of the type's parameters
        std::shared_ptr<const std::vector<SongNote>> notes;
        std::optional<CycleShape> curve;
        std::vector<float> steps;
        std::shared_ptr<const FollowerTaps> taps;
    };

    explicit Plan (const te::tempo::Sequence& t) : tempo (t) {}

    /** The modulator itself is the last, and each comes after those that move it. */
    std::vector<Source> sources;

    float valueAt (const Moment&) const;
    FollowerSettings followerSettingsAt (const Moment&) const;

private:
    /** A moment with the values that the sources have then, as far as they are worked out. Each is
        worked out once, however many others it moves. */
    struct Now : Moment { std::span<float> values; };

    /** Calls a function with the values of all that move this modulator. */
    template <typename Function>
    auto with (const Moment&, Function&&) const;
    double valueOf (const Source&, const Now&) const;
    double movingSetting (const Setting&, const Now&) const;

    /** Read a dozen times for each value, and few settings ever move. */
    double setting (const Source& source, int index, const Now& moment) const
    {
        const auto& s = source.settings[(std::size_t) index];
        return s.moves() ? movingSetting (s, moment) : s.value;
    }

    double lfo (const Source&, const Now&) const;
    double steps (const Source&, const Now&) const;
    double envelope (const Source&, const Now&) const;
    double random (const Source&, const Now&) const;
    double notes (const Source&, const Now&) const;
    double follower (const Source&, const Moment&) const;

    /** How many cycles of a length or rate have passed since the start of the song. */
    struct Clock { bool isSynced = true; double beats = 1, hertz = 1; };
    struct Cycles { double passed = 0, perSecond = 0; };
    Cycles cyclesAt (const Clock&, const Moment&) const;

    const te::tempo::Sequence tempo;
};
}
