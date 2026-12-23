#include "Curve.h"
#include "base/Text.h"
#include <algorithm>
#include <cctype>
#include <cmath>

namespace daw::notation
{
namespace
{
Error problem (std::string_view point, const std::string& what)
{
    return { "'" + std::string (point) + "' " + what + "; write points like 5=-6dB, 5=-6dB~.5 or 5=-6dB_" };
}

/** Up to the next space outside quotes. */
std::string_view takePoint (std::string_view& text)
{
    std::size_t end = 0;
    bool isQuoted = false;

    for (; end < text.size() && (isQuoted || ! std::isspace ((unsigned char) text[end])); ++end)
    {
        if (text[end] == '\\' && isQuoted) ++end;
        else if (text[end] == '"') isQuoted = ! isQuoted;
    }

    end = std::min (end, text.size());
    const auto point = text.substr (0, end);
    text.remove_prefix (end);
    return point;
}

/** Takes a value in quotes off the front. Empty when its end is missing. */
std::optional<std::string> takeQuoted (std::string_view& text)
{
    std::string value;

    for (std::size_t i = 1; i < text.size(); ++i)
    {
        if (text[i] == '"') { text.remove_prefix (i + 1); return value; }
        if (text[i] == '\\' && i + 1 < text.size()) ++i;
        value += text[i];
    }

    return {};
}

std::optional<float> readBend (std::string_view text)
{
    const bool isNegative = text.starts_with ('-');
    if (isNegative) text.remove_prefix (1);
    if (text.empty() || text.find_first_not_of ("0123456789.") != std::string_view::npos) return {};

    // Written without from_chars for floats, which some standard libraries still lack.
    double value = 0, place = 1;
    bool isFraction = false;

    for (const char c : text)
    {
        if (c == '.')           { if (isFraction) return {}; isFraction = true; }
        else if (isFraction)    value += (c - '0') * (place /= 10);
        else                    value = value * 10 + (c - '0');
    }

    if (value > 1) return {};
    return (float) (isNegative ? -value : value);
}

std::string printBend (float bend)
{
    const auto thousandths = std::lround (std::abs (bend) * 1000);
    if (thousandths == 0) return {};
    if (bend >= hold)     return "_";
    auto digits = std::to_string (thousandths);
    digits = thousandths >= 1000 ? "1" : "." + std::string (3 - digits.size(), '0') + digits;
    while (digits.size() > 1 && digits.back() == '0') digits.pop_back();
    return "~" + std::string (bend < 0 ? "-" : "") + digits;
}
}

Result<std::vector<CurvePoint>> parseCurve (std::string_view text)
{
    std::vector<CurvePoint> points;

    for (;;)
    {
        while (! text.empty() && std::isspace ((unsigned char) text.front())) text.remove_prefix (1);
        if (text.empty()) break;

        const auto point = takePoint (text);
        const auto equals = point.find ('=');
        if (equals == std::string_view::npos) return problem (point, "has no value");

        const auto at = parsePosition (point.substr (0, equals));
        if (! at) return at.error();

        CurvePoint result { *at, {}, 0 };
        auto rest = point.substr (equals + 1);

        if (rest.starts_with ('"'))
        {
            auto value = takeQuoted (rest);
            if (! value) return problem (point, "never closes its quote");
            result.value = std::move (*value);
        }
        else
        {
            const auto end = rest.ends_with ('_') ? rest.size() - 1 : std::min (rest.find ('~'), rest.size());
            result.value = rest.substr (0, end);
            rest.remove_prefix (end);
        }

        if (result.value.empty()) return problem (point, "has no value");

        if (rest == "_")
            result.bend = hold;
        else if (rest.starts_with ('~'))
        {
            const auto bend = readBend (rest.substr (1));
            if (! bend) return problem (point, "bends by something outside -1 to 1");
            result.bend = *bend;
        }
        else if (! rest.empty())
            return problem (point, "has something after its value");

        points.push_back (std::move (result));
    }

    std::stable_sort (points.begin(), points.end(), [] (auto& a, auto& b) { return a.at < b.at; });
    return points;
}

std::string printCurve (const std::vector<CurvePoint>& points)
{
    std::string text;

    for (auto& p : points)
        text += (text.empty() ? "" : " ") + printPosition (p.at) + "=" + (p.value.ends_with ('_') ? quoteText (p.value) : quoteUnlessWord (p.value)) + printBend (p.bend);

    return text;
}
}
