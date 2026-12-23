#include "Ref.h"
#include <array>
#include <charconv>

namespace daw
{
namespace
{
struct KindInfo { Kind kind; std::string_view prefix, name; };

constexpr std::array<KindInfo, 6> numbered
{{
    { Kind::track, "t", "track" },
    { Kind::pattern, "pat", "pattern" },
    { Kind::clip, "c", "clip" },
    { Kind::device, "d", "device" },
    { Kind::section, "s", "section" },
    { Kind::modulator, "m", "modulator" }
}};
}

std::string_view kindName (Kind kind)
{
    for (auto& k : numbered)
        if (k.kind == kind)
            return k.name;

    return kind == Kind::song ? "song" : "master";
}

std::string Ref::toString() const
{
    for (auto& k : numbered)
        if (k.kind == kind)
            return std::string (k.prefix) + std::to_string (number);

    return std::string (kindName (kind));
}

std::optional<Ref> Ref::parse (std::string_view text)
{
    if (text == "song")   return Ref { Kind::song };
    if (text == "master") return Ref { Kind::master };

    for (auto& k : numbered)
    {
        if (! text.starts_with (k.prefix)) continue;
        const auto digits = text.substr (k.prefix.size());
        int number = 0;
        const auto [end, error] = std::from_chars (digits.data(), digits.data() + digits.size(), number);

        if (error == std::errc() && end == digits.data() + digits.size() && number > 0)
            return Ref { k.kind, number };
    }

    return {};
}
}
