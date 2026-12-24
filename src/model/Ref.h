#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace daw
{
enum class Kind : char { song, master, track, pattern, clip, device, section, modulator };

std::string_view kindName (Kind);

/** The permanent short name of an object: t3, pat2, c14, d7, s2, m1, song or master.
    Numbers are stored in the project and never reused, so a ref held by a script
    or an agent can't come to mean something else. */
struct Ref
{
    Kind kind = Kind::song;
    int number = 0;

    auto operator<=> (const Ref&) const = default;

    std::string toString() const;
    static std::optional<Ref> parse (std::string_view);
};

/** A ref known at compile time to be of one kind. */
template <Kind K>
struct RefTo
{
    int number = 0;
    static constexpr Kind kind = K;
    operator Ref() const { return { K, number }; }
};

using TrackRef = RefTo<Kind::track>;
using PatternRef = RefTo<Kind::pattern>;
using ClipRef = RefTo<Kind::clip>;
using DeviceRef = RefTo<Kind::device>;
using SectionRef = RefTo<Kind::section>;
using ModulatorRef = RefTo<Kind::modulator>;
}
