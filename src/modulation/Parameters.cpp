#include "Parameters.h"
#include "dsp/control/Lfo.h"
#include "dsp/dynamics/SidechainFilter.h"
#include <algorithm>

namespace daw::modulation
{
namespace
{
using dsp::ParameterInfo;
using dsp::Unit;
constexpr auto linear = dsp::Scale::linear, logarithmic = dsp::Scale::logarithmic;

constexpr std::string_view offOn[] { "Off", "On" };
constexpr std::string_view shapes[] { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "Random", "Smooth Random", "Custom" };
constexpr std::string_view starts[] { "Song", "Note" };
constexpr std::string_view polarities[] { "Two-way", "Up" };
constexpr std::string_view modes[] { "Peak", "RMS", "Hits" };
constexpr std::string_view noteValues[] { "Pitch", "Velocity", "Count" };

constexpr ParameterInfo choice (std::string_view id, std::string_view name, std::span<const std::string_view> names, float defaultValue, std::string_view description)
{
    return { id, name, 0, (float) names.size() - 1.0f, defaultValue, Unit::none, linear, names, description };
}

constexpr ParameterInfo percent (std::string_view id, std::string_view name, float min, float defaultValue, std::string_view description)
{
    return { id, name, min, 100, defaultValue, Unit::percent, linear, {}, description };
}

/** One that works out where a cycle is. Moving it would jump to another place, further away
    the later in the song. */
constexpr ParameterInfo fixed (ParameterInfo p)     { p.automatable = false; return p; }

constexpr auto quarter = (float) dsp::noteLengthIndex ("1/4"), sixteenth = (float) dsp::noteLengthIndex ("1/16");
constexpr ParameterInfo freeRate { "rate", "Rate", 0.01f, 40, 1, Unit::hertz, logarithmic, {}, "Speed when it isn't synced.", false };
constexpr ParameterInfo seed { "seed", "Seed", 0, 9999, 1, Unit::none, linear, {}, "Another number gives other random values.", false };

constexpr ParameterInfo lfo[]
{
    choice ("shape", "Shape", shapes, 0, "The path of one cycle. Custom follows the curve."),
    fixed (choice ("sync", "Sync", offOn, 1, "Counts the cycles in the song's beats.")),
    choice ("length", "Length", dsp::LfoLength::names, quarter, "Length of one cycle when synced."),
    freeRate,
    percent ("phase", "Phase", 0, 0, "Where in the cycle it starts."),
    ParameterInfo { "swing", "Swing", -50, 50, 0, Unit::percent, linear, {}, "Makes every other cycle longer." },
    ParameterInfo { "smooth", "Smooth", 0, 500, 2, Unit::milliseconds, linear, {}, "Rounds off jumps." },
    fixed (choice ("start", "Start", starts, 0, "Runs with the song, or starts again at each note.")),
    ParameterInfo { "delay", "Delay", 0, 10, 0, Unit::seconds, linear, {}, "Time before it moves." },
    ParameterInfo { "rise", "Rise", 0, 10, 0, Unit::seconds, linear, {}, "Time until it moves all the way." },
    choice ("polarity", "Polarity", polarities, 0, "Moves both ways from the setting, or only up."),
    seed
};

constexpr ParameterInfo steps[]
{
    choice ("length", "Length", dsp::LfoLength::names, sixteenth, "Length of one step."),
    percent ("glide", "Glide", 0, 0, "How much of each step is spent moving there."),
    fixed (choice ("start", "Start", starts, 0, "Runs with the song, or starts again at each note."))
};

constexpr ParameterInfo envelope[]
{
    ParameterInfo { "delay", "Delay", 0, 5, 0, Unit::seconds, linear, {}, "Time between the note and the attack." },
    ParameterInfo { "attack", "Attack", 0.1f, 10000, 10, Unit::milliseconds, logarithmic, {}, "Time to the top." },
    ParameterInfo { "hold", "Hold", 0, 5000, 0, Unit::milliseconds, linear, {}, "Time at the top." },
    ParameterInfo { "decay", "Decay", 1, 10000, 300, Unit::milliseconds, logarithmic, {}, "Time from the top to the sustain level." },
    percent ("sustain", "Sustain", 0, 50, "Level while the note is held."),
    ParameterInfo { "release", "Release", 1, 10000, 300, Unit::milliseconds, logarithmic, {}, "Time to fall after the note." },
    fixed (choice ("retrigger", "Retrigger", offOn, 1, "Starts again at every note, also while another is held."))
};

constexpr ParameterInfo follower[]
{
    ParameterInfo { "gain", "Gain", -24, 48, 0, Unit::decibels, linear, {}, "Level of what it listens to." },
    ParameterInfo { "attack", "Attack", 0.1f, 500, 5, Unit::milliseconds, logarithmic, {}, "How fast it follows a rise." },
    ParameterInfo { "hold", "Hold", 0, 500, 0, Unit::milliseconds, linear, {}, "Time it stays up before it falls." },
    ParameterInfo { "release", "Release", 5, 5000, 150, Unit::milliseconds, logarithmic, {}, "How fast it falls." },
    ParameterInfo { "lowCut", "Low Cut", dsp::SidechainFilter::highPassOff, 2000, dsp::SidechainFilter::highPassOff, Unit::hertz, logarithmic, {}, "Leaves out what is lower." },
    ParameterInfo { "highCut", "High Cut", 100, dsp::SidechainFilter::lowPassOff, dsp::SidechainFilter::lowPassOff, Unit::hertz, logarithmic, {}, "Leaves out what is higher." },
    choice ("mode", "Mode", modes, 0, "Follows the peaks, the average level, or goes all the way up at every hit.")
};

constexpr ParameterInfo random[]
{
    fixed (choice ("sync", "Sync", offOn, 1, "Counts the steps in the song's beats.")),
    choice ("length", "Length", dsp::LfoLength::names, sixteenth, "Time between new values when synced."),
    freeRate,
    percent ("smooth", "Smooth", 0, 0, "How much of each step is spent moving there."),
    percent ("chance", "Chance", 0, 100, "How likely each step brings a new value."),
    ParameterInfo { "levels", "Levels", 0, 32, 0, Unit::none, linear, {}, "Rounds to so many different values; 0 doesn't." },
    choice ("polarity", "Polarity", polarities, 0, "Moves both ways from the setting, or only up."),
    seed
};

constexpr ParameterInfo notes[]
{
    choice ("follow", "Follow", noteValues, 0, "Uses the pitch or velocity of the last note, or counts notes."),
    ParameterInfo { "low", "Low", 0, 127, 36, Unit::none, linear, {}, "Pitch that gives the lowest value, as a note number." },
    ParameterInfo { "high", "High", 0, 127, 84, Unit::none, linear, {}, "Pitch that gives the highest value, as a note number." },
    ParameterInfo { "count", "Count", 2, 64, 4, Unit::none, linear, {}, "Notes until counting starts again." },
    ParameterInfo { "glide", "Glide", 0, 2000, 0, Unit::milliseconds, linear, {}, "Time to move from one note's value to the next." }
};

constexpr ParameterInfo macro[]
{
    percent ("value", "Value", 0, 0, "Moves everything it is routed to.")
};

constexpr TypeInfo list[]
{
    { Type::lfo, "lfo", "LFO", "Moves up and down in a steady cycle", lfo },
    { Type::steps, "steps", "Steps", "Goes through a list of values", steps },
    { Type::envelope, "envelope", "Envelope", "Rises and falls with each note of a track", envelope },
    { Type::follower, "follower", "Follower", "Follows how loud a track is", follower },
    { Type::random, "random", "Random", "Jumps or drifts to random values, the same ones every time", random },
    { Type::notes, "notes", "Notes", "Uses the pitch or velocity of a track's notes, or counts them", notes },
    { Type::macro, "macro", "Macro", "One knob for several settings", macro }
};
}

std::span<const TypeInfo> types()           { return list; }
const TypeInfo& infoFor (Type type)         { return list[(std::size_t) type]; }

const TypeInfo* findType (std::string_view id)
{
    const auto found = std::ranges::find (list, id, &TypeInfo::id);
    return found != std::end (list) ? found : nullptr;
}
}
