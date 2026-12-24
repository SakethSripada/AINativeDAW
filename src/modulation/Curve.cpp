#include "Curve.h"
#include <tracktion_engine/tracktion_engine.h>

namespace daw::modulation
{
namespace te = tracktion;

double bentShape (double x, double bend)
{
    if (x <= 0.0 || bend >= 1.0) return x < 1.0 ? 0.0 : 1.0;
    if (x >= 1.0) return 1.0;
    if (bend == 0.0) return x;

    // Beyond half way they also stay flat for a part of the time.
    te::core::BezierEnds ends { 0.0, 0.0, 1.0, 1.0 };
    if (std::abs (bend) > 0.5) ends = te::core::getBezierEnds (0.0, 0.0, 1.0, 1.0, bend);
    if (x <= ends.x1) return bend > 0.0 ? 0.0 : ends.y1;
    if (x >= ends.x2) return 1.0;

    const auto [middle, height] = te::core::getBezierPoint (0.0, 0.0, 1.0, 1.0, juce::jlimit (-1.0, 1.0, bend * 2.0));
    return te::core::getBezierYFromX (x, ends.x1, ends.y1, middle, height, ends.x2, ends.y2);
}

//==============================================================================
CycleShape::CycleShape (std::vector<Point> p) : points (std::move (p))
{
    jassert (! points.empty());
    const auto first = points.front(), last = points.back();
    const double seam = first.x + 1.0 - last.x;
    const double atSeam = seam > 0.0 ? last.y + (first.y - last.y) * (1.0 - last.x) / seam : last.y;

    if (first.x > 0.0) points.insert (points.begin(), { 0.0, atSeam });
    if (last.x < 1.0) points.push_back ({ 1.0, atSeam });

    areas.push_back (0.0);
    for (std::size_t i = 1; i < points.size(); ++i)
        areas.push_back (areas.back() + (points[i].x - points[i - 1].x) * 0.5 * (points[i].y + points[i - 1].y));
}

std::size_t CycleShape::lineAt (double x) const
{
    const auto next = std::upper_bound (points.begin(), points.end(), x, [] (double wanted, auto& p) { return wanted < p.x; });
    return (std::size_t) std::clamp<std::ptrdiff_t> (next - points.begin() - 1, 0, (std::ptrdiff_t) points.size() - 2);
}

double CycleShape::value (double x) const
{
    const auto i = lineAt (x);
    const auto a = points[i], b = points[i + 1];
    return b.x > a.x ? a.y + (b.y - a.y) * (x - a.x) / (b.x - a.x) : b.y;
}

double CycleShape::integral (double cycles) const
{
    const double whole = std::floor (cycles), x = cycles - whole;
    const auto i = lineAt (x);
    return whole * areas.back() + areas[i] + (x - points[i].x) * 0.5 * (points[i].y + value (x));
}

//==============================================================================
namespace
{
std::optional<double> readNumber (const juce::String& text)
{
    const auto digits = text.substring (text.startsWithChar ('-') || text.startsWithChar ('+') ? 1 : 0);
    if (! digits.containsAnyOf ("0123456789") || ! digits.containsOnly ("0123456789.") || digits.indexOfChar ('.') != digits.lastIndexOfChar ('.')) return {};
    return text.getDoubleValue();
}

juce::StringArray words (std::string_view text)
{
    auto list = juce::StringArray::fromTokens (juce::String (juce::CharPointer_UTF8 (std::string (text).c_str())), " ,\t\n", "");
    list.removeEmptyStrings();
    return list;
}
}

Result<CycleShape> parseCycle (std::string_view text)
{
    struct Node { double x, y, bend; };
    std::vector<Node> nodes;

    for (auto& word : words (text))
    {
        const auto wrong = [&] (const char* why) { return Error { "'" + word.toStdString() + "' " + why }; };
        const bool holds = word.endsWithChar ('_');
        const auto value = (holds ? word.dropLastCharacters (1) : word).fromFirstOccurrenceOf ("=", false, false);
        const auto x = readNumber (word.upToFirstOccurrenceOf ("=", false, false)), y = readNumber (value.upToFirstOccurrenceOf ("~", false, false));
        const auto bend = holds ? std::optional (1.0) : value.containsChar ('~') ? readNumber (value.fromFirstOccurrenceOf ("~", false, false)) : 0.0;

        if (! word.containsChar ('=') || ! x || ! y || ! bend) return wrong ("is not a point; write place=value, such as 0.25=1");
        if (*x < 0 || *x > 1) return wrong ("is not in the cycle, which goes from 0 to 1");
        if (*y < -1 || *y > 1) return wrong ("is not from -1 to 1");
        if (*bend < -1 || *bend > 1) return wrong ("bends by more than 1");
        if (! nodes.empty() && *x < nodes.back().x) return wrong ("comes after a later place");
        if (nodes.size() >= 256) return Error { "a curve has at most 256 points" };
        nodes.push_back ({ *x, *y, *bend });
    }

    if (nodes.empty()) return Error { "the curve has no points" };
    std::vector<CycleShape::Point> points;

    for (std::size_t i = 0; i < nodes.size(); ++i)
    {
        const auto& a = nodes[i];
        const bool isLast = i + 1 == nodes.size();
        const auto next = isLast ? Node { nodes.front().x + 1.0, nodes.front().y, 0 } : nodes[i + 1];
        points.push_back ({ a.x, a.y });

        // The way from the last point leads to the first one of the next cycle, so it is only
        // drawn up to the end of this one. A straight one is left to CycleShape.
        if (a.bend == 0.0 || next.x <= a.x) continue;
        constexpr int pieces = 32;

        for (int n = 1; n <= pieces; ++n)
        {
            const double part = (double) n / pieces, x = a.x + (next.x - a.x) * part;
            if (x > 1.0) break;
            if (a.bend >= 1.0 && n < pieces) continue;
            points.push_back ({ x, a.bend >= 1.0 ? a.y : a.y + (next.y - a.y) * bentShape (part, a.bend) });
        }

        if (isLast && a.bend >= 1.0 && a.x < 1.0) points.push_back ({ 1.0, a.y });
    }

    return CycleShape (std::move (points));
}

Result<std::vector<float>> parseSteps (std::string_view text)
{
    std::vector<float> values;

    for (auto& word : words (text))
    {
        const auto value = readNumber (word);
        if (! value || *value < -100 || *value > 100) return Error { "'" + word.toStdString() + "' is not a value from -100 to 100" };
        values.push_back ((float) (*value / 100.0));
    }

    if (values.empty()) return Error { "there are no values" };
    if (values.size() > 64) return Error { "there are more than 64 steps" };
    return values;
}
}
