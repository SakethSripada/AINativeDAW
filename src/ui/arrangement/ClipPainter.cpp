#include "ClipPainter.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
ClipOverview ClipOverview::of (const PatternItem& pattern, int onlyChannel)
{
    ClipOverview result;
    std::vector<int> channels;
    if (onlyChannel != 0) channels.push_back (onlyChannel); else channels = pattern.channels;
    result.laneCount = (int) channels.size();
    const float band = 1.0f / (float) juce::jmax (1, result.laneCount);

    for (int lane = 0; lane < result.laneCount; ++lane)
    {
        const auto found = pattern.notes.find (channels[(std::size_t) lane]);
        if (found == pattern.notes.end() || found->second.empty()) continue;
        const auto& notes = found->second;

        const auto [low, high] = std::minmax_element (notes.begin(), notes.end(), [] (auto& a, auto& b) { return a.pitch < b.pitch; });
        const int lowest = low->pitch, span = high->pitch - lowest;
        const bool isDrum = span == 0 && std::all_of (notes.begin(), notes.end(), [] (auto& n) { return n.length <= notation::ticksPerBeat / 2; });
        const float top = band * (float) lane;

        for (auto& n : notes)
        {
            if (n.start >= pattern.length) continue;
            const auto end = std::min (pattern.length, n.start + n.length);

            // Few pitches are kept close together, so that a two note riff doesn't look like leaps.
            const float range = (float) juce::jmax (span, 7);
            const float height = (float) (n.pitch - lowest) + (range - (float) span) / 2.0f;
            result.marks.push_back (isDrum ? Mark { n.start, end, top, band, lane, true }
                                           : Mark { n.start, end, top + band * (1.0f - (height + 0.5f) / (range + 1.0f)), 0.0f, lane, false });
        }
    }

    return result;
}

const ClipOverview& ClipPainter::overviewOf (const PatternItem& pattern, int channel)
{
    auto& entry = overviews[{ pattern.number, channel }];

    if (entry.edition != pattern.edition)
    {
        entry.overview = ClipOverview::of (pattern, channel);
        entry.edition = pattern.edition;
    }

    return entry.overview;
}

void ClipPainter::paintMarks (juce::Graphics& g, const ClipOverview& overview, const ArrangementLayout::Block& block, Ticks passLength,
                              juce::Rectangle<float> content, const TimeAxis& axis, juce::Rectangle<int> visible)
{
    if (passLength <= 0 || overview.marks.empty() || content.getHeight() < 3.0f) return;
    rectangles.clear();

    const double left = juce::jmax (content.getX(), (float) visible.getX() - 1.0f), right = juce::jmin (content.getRight(), (float) visible.getRight() + 1.0f);
    const auto from = std::max (block.start, axis.toTicks (left)), to = std::min (block.end, axis.toTicks (right));
    const float hitHeight = content.getHeight() / (float) juce::jmax (1, overview.laneCount) - 1.6f;

    // When the whole pattern is only a few pixels long its rhythm can't be read, and drawing
    // every pass would be slow, so passes are skipped.
    const double passWidth = axis.pixels (passLength);
    const Ticks stride = passWidth >= 6.0 ? 1 : (Ticks) std::ceil (6.0 / juce::jmax (0.01, passWidth));
    const Ticks firstPass = (from - block.start + block.offset) / passLength;

    for (Ticks pass = firstPass - firstPass % stride; ; pass += stride)
    {
        const Ticks passStart = block.start - block.offset + pass * passLength;
        if (passStart >= to) break;
        int lane = -1;
        double lastX = -10.0;

        for (auto& m : overview.marks)
        {
            const auto start = std::max (passStart + m.start, block.start), end = std::min (passStart + m.end, block.end);
            if (end <= from || start >= to || (m.isHit && passStart + m.start < block.start)) continue;
            const double x = juce::jmax (axis.toX (start), content.getX() + 1.0);     // clear of the clip's edge

            if (m.isHit)
            {
                // Hits closer than two pixels would merge into a solid bar.
                if (m.lane == lane && x - lastX < 2.2) continue;
                rectangles.addWithoutMerging ({ (float) x, content.getY() + m.y * content.getHeight(), 1.2f, juce::jmax (1.5f, hitHeight) });
            }
            else
            {
                const auto width = (float) juce::jmax (1.2, axis.pixels (end - start) - 0.8);
                if (m.lane == lane && x + width - lastX < 1.0) continue;
                rectangles.addWithoutMerging ({ (float) x, content.getY() + m.y * content.getHeight() - 1.0f, width, 2.0f });
            }

            lane = m.lane;
            lastX = x;
        }
    }

    g.fillRectList (rectangles);
}

void ClipPainter::paint (juce::Graphics& g, const Scene& scene, const ArrangementLayout::Block& block, juce::Rectangle<float> area,
                         const TimeAxis& axis, juce::Rectangle<int> visible, Style style)
{
    using Type = ArrangementLayout::Block::Type;
    const auto* pattern = scene.pattern (block.pattern);
    const auto* track = scene.track (block.colourOf);
    if (pattern == nullptr || track == nullptr) return;

    const auto& colours = TrackColours::of (track->colour);
    const bool isPart = block.type == Type::lane;
    const auto face = block.mute ? colour::mutedClip : isPart ? colours.tint : style.isHovered ? colours.hover : colours.base;

    if (area.getWidth() < 6.0f || block.type == Type::summary)
    {
        g.setColour (block.type == Type::summary ? face.withMultipliedAlpha (0.55f) : face);
        g.fillRect (area);
    }
    else
    {
        g.setColour (face);
        g.fillRoundedRectangle (area, size::radiusItem);
        g.setColour (isPart && ! block.mute ? colours.base : colour::ink);

        const bool hasName = ! isPart, isRoomy = area.getHeight() > 36.0f;
        const float nameHeight = ! hasName ? 4.0f : isRoomy ? 17.0f : 15.0f;
        if (area.getHeight() >= 28.0f || isPart)
            paintMarks (g, overviewOf (*pattern, block.channel), block, pattern->length,
                        area.withTrimmedTop (nameHeight).withTrimmedBottom (4.0f), axis, visible);

        if (hasName)
        {
            // The name follows the view, so that a long clip can always be told apart.
            auto name = area.toNearestInt().withHeight (juce::jmin (17, (int) area.getHeight())).reduced (5, 0);
            name.setLeft (juce::jmin (juce::jmax (name.getX(), 5), name.getRight()));
            if (name.getRight() > visible.getX() && name.getX() < visible.getRight()) drawText (g, pattern->name, TextStyle::smallStrong, name);
        }
    }

    if (style.isSelected || style.isLinked)
    {
        const float width = style.isSelected ? 1.75f : 1.0f;
        g.setColour (style.isSelected ? colour::select : colour::select.withAlpha (0.6f));
        g.drawRoundedRectangle (area.reduced (width / 2.0f), size::radiusItem, width);
    }
}
}
