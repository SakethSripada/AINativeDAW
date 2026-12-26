#include "ClipPainter.h"
#include "ui/support/FadePath.h"
#include "ui/support/NoteEdits.h"
#include "ui/theme/Icons.h"
#include "ui/theme/PixelGrid.h"
#include "ui/theme/Surface.h"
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
            const auto heightOf = [&] (int pitch) { return top + band * (1.0f - ((float) (pitch - lowest) + (range - (float) span) / 2.0f + 0.5f) / (range + 1.0f)); };
            if (isDrum) { result.marks.push_back ({ n.start, end, top, band, lane, true }); continue; }

            // A slide makes no sound of its own: it is the way from the note that it bends.
            const auto bent = n.slide ? edits::bentBy (notes, n) : std::vector<int>();
            result.marks.push_back ({ n.start, end, heightOf (n.pitch), 0.0f, lane, false, bent.empty() ? std::nullopt : std::optional (heightOf (bent.front())) });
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
    const PixelGrid grid (g);
    const float hitHeight = content.getHeight() / (float) juce::jmax (1, overview.laneCount) - 1.6f;

    // When the whole pattern is only a few pixels long its rhythm can't be read, and drawing
    // every pass would be slow, so passes are skipped.
    const double passWidth = axis.pixels (passLength);
    const Ticks stride = passWidth >= 6.0 ? 1 : (Ticks) std::ceil (6.0 / juce::jmax (0.01, passWidth));
    const Ticks into = from - block.start + block.offset;           // below 0 while a start moves
    const Ticks firstPass = into >= 0 ? into / passLength : -((passLength - 1 - into) / passLength);

    for (Ticks pass = firstPass - (firstPass % stride + stride) % stride; ; pass += stride)
    {
        const Ticks passStart = block.start - block.offset + pass * passLength;
        if (passStart >= to) break;
        int lane = -1;
        Ticks lastDrawn = 0;

        for (auto& m : overview.marks)
        {
            const auto start = std::max (passStart + m.start, block.start), end = std::min (passStart + m.end, block.end);
            if (start >= block.end || end <= block.start || (m.isHit && passStart + m.start < block.start)) continue;

            // Hits closer than two pixels would merge into a solid bar. Which ones are left out must not depend on
            // what is visible, because a picture that scrolls is painted in strips.
            if (m.lane == lane && axis.pixels ((m.isHit ? start : end) - lastDrawn) < (m.isHit ? 2.2 : 1.0)) continue;
            lane = m.lane;
            lastDrawn = start;
            if (end <= from || start >= to) continue;
            const double x = juce::jmax (axis.toX (start), content.getX() + 1.0);     // clear of the clip's edge

            if (m.isHit)
            {
                rectangles.addWithoutMerging ({ (float) x, content.getY() + m.y * content.getHeight(), 1.2f, juce::jmax (1.5f, hitHeight) });
            }
            else if (m.bentFrom)
            {
                const auto from = passStart + m.start, until = passStart + m.end;
                const auto heightAt = [&] (Ticks t) { return content.getY() + juce::jmap ((float) (t - from) / (float) juce::jmax<Ticks> (1, until - from), *m.bentFrom, m.y) * content.getHeight(); };
                g.drawLine ({ (float) x, heightAt (start), (float) axis.toX (end), heightAt (end) }, 1.6f);
            }
            else
            {
                const auto width = (float) juce::jmax (1.2, juce::jmin (axis.pixels (end - start) - 0.8, content.getRight() - 1.0 - x));
                rectangles.addWithoutMerging ({ (float) x, grid.y (content.getY() + m.y * content.getHeight() - 1.0f), width, 2.0f });
            }
        }
    }

    g.fillRectList (rectangles);
}

/** A picture of the wave on the body of the clip, column by column. Filling a shape with thousands of steps
    would take ten times as long. */
void ClipPainter::paintWaveform (juce::Graphics& g, const AudioItem& audio, const Waveform& waveform, const ArrangementLayout::Block& block,
                                 juce::Rectangle<float> content, const TimeAxis& axis, juce::Rectangle<int> visible, juce::Colour body, juce::Colour mark)
{
    const double total = waveform.seconds();
    if (total <= 0 || content.getHeight() < 3.0f || audio.lines.empty()) return;

    // One column for each pixel of the screen, which is finer than ours on some displays.
    const PixelGrid grid (g);
    const float left = grid.x (juce::jmax (content.getX(), (float) visible.getX())), right = grid.x (juce::jmin (content.getRight(), (float) visible.getRight())), top = grid.y (content.getY());
    const int width = grid.count (right - left), height = grid.count (grid.y (content.getBottom()) - top);
    if (width <= 0 || height <= 0) return;

    const double column = 1.0 / grid.scale(), start = axis.toX (block.start), end = axis.toX (block.end), fadeIn = axis.pixels (block.fadeIn), fadeOut = axis.pixels (block.fadeOut);
    const auto beginning = audio.lines.front().at;
    const Wave key { block.clip, block.edition, width, height, std::llround ((axis.origin + left * axis.ticksPerPixel - (double) beginning) / (axis.ticksPerPixel * column)), axis.ticksPerPixel, grid.scale(),
                     block.start - beginning, block.end - block.start, block.fadeIn, block.fadeOut, body.getARGB(), mark.getARGB(), (int) audio.fadeInCurve, (int) audio.fadeOutCurve, &waveform };
    if (const auto known = waves.find (key); known != waves.end()) return copyImage (g, grid, known->second, { left, top });

    const float half = (float) height / 2.0f, thinnest = 0.25f * grid.scale();
    waveTops.assign ((std::size_t) width, (float) height);
    waveBottoms.assign ((std::size_t) width, 0.0f);
    auto line = audio.lines.begin();

    for (int i = 0; i < width; ++i)
    {
        const double x = left + i * column, ticks = std::max ((double) block.start, axis.origin + x * axis.ticksPerPixel);
        while (line + 1 != audio.lines.end() && (double) (line + 1)->at <= ticks) ++line;
        const double at = line->seconds + (ticks - (double) line->at) * line->perTick, length = line->perTick * axis.ticksPerPixel * column;
        if (at >= total) continue;
        const auto peak = audio.reversed ? waveform.between (total - at - length, total - at) : waveform.between (at, at + length);

        float scale = audio.gain * half / 127.0f;
        if (fadeIn > 0 && x < start + fadeIn)    scale *= te::AudioFadeCurve::alphaToGainForType (audio.fadeInCurve, (float) juce::jlimit (0.0, 1.0, (x - start) / fadeIn));
        if (fadeOut > 0 && x > end - fadeOut) scale *= te::AudioFadeCurve::alphaToGainForType (audio.fadeOutCurve, (float) juce::jlimit (0.0, 1.0, (end - x) / fadeOut));
        waveTops[(std::size_t) i] = half - juce::jmin (half, (float) peak.high * scale) - thinnest;
        waveBottoms[(std::size_t) i] = half - juce::jmax (-half, (float) peak.low * scale) + thinnest;
    }

    auto picture = ImageCache::blank (g, width, height, body.isOpaque());

    {
        // How much of each pixel the wave covers, in steps that nobody can tell apart.
        constexpr int shades = 32;
        std::array<juce::Colour, shades + 1> colors;
        for (int i = 0; i <= shades; ++i) colors[(std::size_t) i] = body.overlaidWith (mark.withMultipliedAlpha ((float) i / shades));
        juce::Image::BitmapData pixels (picture, juce::Image::BitmapData::writeOnly);
        waveShades.resize ((std::size_t) width);

        const auto fill = [&]<class Pixel> (Pixel)
        {
            std::array<Pixel, shades + 1> known;
            for (std::size_t i = 0; i < known.size(); ++i) known[i].set (colors[i].getPixelARGB());

            for (int y = 0; y < height; ++y)
            {
                const auto from = (float) y, to = from + 1.0f;
                for (std::size_t x = 0; x < waveShades.size(); ++x)
                    waveShades[x] = (int) (juce::jmax (0.0f, juce::jmin (to, waveBottoms[x]) - juce::jmax (from, waveTops[x])) * (float) shades + 0.5f);

                auto* place = pixels.getLinePointer (y);
                for (const int shade : waveShades)
                {
                    *reinterpret_cast<Pixel*> (place) = known[(std::size_t) shade];
                    place += pixels.pixelStride;
                }
            }
        };

        if (pixels.pixelFormat == juce::Image::RGB) fill (juce::PixelRGB()); else fill (juce::PixelARGB());
    }

    copyImage (g, grid, picture, { left, top });

    if (isZooming) return;
    wavePixels += (juce::int64) width * height;
    waves[key] = std::move (picture);
}

/** While the view zooms no wave is the same again, and keeping them would only take memory again and again. */
void ClipPainter::begin (const TimeAxis& axis)
{
    isZooming = std::exchange (zoom, axis.ticksPerPixel) != axis.ticksPerPixel;
    if (! isZooming && wavePixels < mostWavePixels) return;
    waves.clear();
    wavePixels = 0;
}

void ClipPainter::paintFades (juce::Graphics& g, const AudioItem& audio, const ArrangementLayout::Block& block, juce::Rectangle<float> area, juce::Rectangle<float> content, const TimeAxis& axis, bool showHandles)
{
    const float top = content.getY(), bottom = content.getBottom();
    const auto line = [&] (Ticks silent, Ticks full, te::AudioFadeCurve::Type type)
    {
        const auto path = fadePath (type, { (float) axis.toX (silent), bottom }, { (float) axis.toX (full), top });
        g.strokePath (path, juce::PathStrokeType (1.0f));
    };
    if (block.fadeIn > 0)  line (block.start, block.start + block.fadeIn, audio.fadeInCurve);
    if (block.fadeOut > 0) line (block.end, block.end - block.fadeOut, audio.fadeOutCurve);
    if (! showHandles) return;

    const auto [fadeIn, fadeOut] = ArrangementLayout::fadeHandles (block, axis);
    for (const double x : { fadeIn, fadeOut }) drawDot (g, { (float) x, area.getY() + 5.0f }, 6.0f, color::ink);
}

void ClipPainter::drawChain (juce::Graphics& g, juce::Point<int> corner, juce::Colour c)
{
    constexpr float width = 10.0f;
    const PixelGrid grid (g);
    auto& picture = chains[{ grid.scale(), c.getARGB() }];

    if (picture.isNull())
    {
        const int pixels = juce::jmax (1, grid.count (width));
        picture = ImageCache::blank (g, pixels, pixels);
        juce::Graphics inner (picture);
        inner.addTransform (juce::AffineTransform::scale (grid.scale()));
        inner.setColour (c);
        drawIcon (inner, Icon::link, { width, width }, width);
    }

    copyImage (g, grid, picture, { grid.x ((float) corner.x), grid.y ((float) corner.y) });
}

void ClipPainter::paintTakes (juce::Graphics& g, const ArrangementLayout::Block& block, juce::Rectangle<float> area, juce::Colour band, const TimeAxis& axis)
{
    const auto control = ArrangementLayout::takeControl (block, axis);
    if (! control) return;
    const int height = area.getHeight() < (float) clipHeightForBody ? (int) area.getHeight() : clipBandHeight;
    auto takes = juce::Rectangle<int>::leftTopRightBottom ((int) control->first, (int) area.getY(), (int) control->second, (int) area.getY() + height);

    if (ArrangementLayout::isBesideClip (block, *control, axis))
    {
        g.setColour (band);
        g.fillRoundedRectangle (takes.toFloat(), size::radiusItem);
    }

    g.setColour (block.mute ? color::mutedName : color::ink);
    drawIcon (g, Icon::chevronLeft, takes.removeFromLeft ((int) ArrangementLayout::takeArrow).toFloat(), 10.0f);
    drawIcon (g, Icon::chevronRight, takes.removeFromRight ((int) ArrangementLayout::takeArrow).toFloat(), 10.0f);
    drawText (g, "Take " + juce::String (block.take.chosen) + " of " + juce::String (block.take.count), TextStyle::small, takes, juce::Justification::centred);
}

/** One that is cut off has only some widths, so that it stays the same picture while the view zooms. */
void ClipPainter::drawName (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> area, juce::Colour c)
{
    constexpr int step = 8;
    if (text.isEmpty() || area.isEmpty()) return;
    const int whole = (int) std::ceil (textWidth (text, TextStyle::smallStrong)) + 1;
    const int width = whole <= area.getWidth() ? whole : area.getWidth() / step * step;
    if (width == 0) return;

    const PixelGrid grid (g);
    if (names.size() > mostNames) names.clear();
    auto& picture = names[{ text, width, area.getHeight(), grid.scale(), c.getARGB() }];

    if (picture.isNull())
    {
        picture = ImageCache::blank (g, juce::jmax (1, grid.count ((float) width)), juce::jmax (1, grid.count ((float) area.getHeight())));
        juce::Graphics inner (picture);
        inner.addTransform (juce::AffineTransform::scale (grid.scale()));
        inner.setColour (c);
        drawText (inner, text, TextStyle::smallStrong, { width, area.getHeight() });
    }

    copyImage (g, grid, picture, { grid.x ((float) area.getX()), grid.y ((float) area.getY()) });
}

void ClipPainter::paint (juce::Graphics& g, const Scene& scene, const ArrangementLayout::Block& block, juce::Rectangle<float> area,
                         const TimeAxis& axis, juce::Rectangle<int> visible, Style style)
{
    using Type = ArrangementLayout::Block::Type;
    const auto* pattern = scene.pattern (block.pattern);
    const auto* track = scene.track (block.colorOf);
    const auto* clip = block.isAudio ? scene.clip (block.clip) : nullptr;
    if ((pattern == nullptr && ! block.isAudio) || track == nullptr) return;

    const auto& colors = TrackColors::of (track->color);
    const bool isPart = block.type == Type::lane;
    const auto band = block.mute ? color::mutedClip : style.light > 0.0f ? colors.base.interpolatedWith (colors.hover, std::round (style.light * 4.0f) / 4.0f) : colors.base;       // few steps, because corners are kept by color
    const auto body = block.mute ? color::mutedBody : style.isSelected ? colors.bodySelected : colors.body;
    const auto mark = block.mute ? color::mutedMark : style.isSelected ? colors.markSelected : colors.mark;

    if (area.getWidth() < 6.0f || block.type == Type::summary)
    {
        g.setColour (block.type == Type::summary ? body : band);
        g.fillRect (area);
    }
    else
    {
        // A part of a group's clip has no name, so it is only a body. A low clip is only a name.
        const int bandHeight = isPart ? 0 : area.getHeight() < (float) clipHeightForBody ? (int) area.getHeight() : clipBandHeight;
        drawClip (g, area, band, body, bandHeight);
        g.setColour (mark);
        const auto content = area.withTrimmedTop ((float) bandHeight + 3.0f).withTrimmedBottom (3.0f);
        const bool showsHandles = clip != nullptr && style.isHovered && area.getHeight() >= 32.0f && area.getWidth() >= 60.0f;
        juce::String title = clip != nullptr ? clip->audio->name : pattern != nullptr ? pattern->name : juce::String();      // audio that was just deleted

        if (clip != nullptr)
        {
            const auto entry = waveforms.get (clip->audio->file);
            if (entry.state == Waveforms::State::unreadable)                         title = "File missing: " + title;
            else if (entry.waveform != nullptr && area.getHeight() >= (float) clipHeightForBody)
            {
                paintWaveform (g, *clip->audio, *entry.waveform, block, content, axis, visible, body, mark);
                g.setColour (mark);
            }
            if (area.getHeight() >= 32.0f) paintFades (g, *clip->audio, block, area, content, axis, showsHandles);
        }
        else if (pattern != nullptr && (area.getHeight() >= (float) clipHeightForBody || isPart))
        {
            paintMarks (g, overviewOf (*pattern, block.channel), block, pattern->length, content, axis, visible);
        }

        if (! isPart)
        {
            // The name follows the view, so that a long clip can always be told apart.
            auto name = area.toNearestInt().withHeight (bandHeight).withTrimmedLeft (6).withTrimmedRight (3);
            name.setLeft (juce::jmin (juce::jmax (name.getX(), 6), name.getRight()));

            name.setWidth (juce::jmin (name.getWidth(), widestName - 12));

            // Clear of the handles that sit in the corners until there are fades.
            if (const auto [fadeIn, fadeOut] = ArrangementLayout::fadeHandles (block, axis); showsHandles)
            {
                if (fadeOut > area.getRight() - 40.0f)  name.setRight (juce::jlimit (name.getX(), name.getRight(), (int) fadeOut - 5));
                if (fadeIn < area.getX() + 40.0f)       name.setLeft (juce::jlimit (name.getX(), name.getRight(), (int) fadeIn + 6));
            }

            g.setColour (block.mute ? color::mutedName : color::ink);

            if (const auto control = ArrangementLayout::takeControl (block, axis)) name.setRight (juce::jlimit (name.getX(), name.getRight(), (int) control->first - 4));
            if (block.isLinked && name.getWidth() >= 30) drawChain (g, name.removeFromLeft (13).withSizeKeepingCentre (13, 10).getTopLeft(), block.mute ? color::mutedName : color::ink);
            if (name.getRight() > visible.getX() && name.getX() < visible.getRight()) drawName (g, title, name, block.mute ? color::mutedName : color::ink);
        }
    }

    paintTakes (g, block, area, band, axis);
    if (style.isSelected)      drawSolidRing (g, area, size::radiusItem);
    else if (style.isLinked)   drawSelectRing (g, area, size::radiusItem);
}

void ClipPainter::paintFadedInto (juce::Graphics& g, const Scene& scene, const ArrangementLayout::Block& block, juce::Rectangle<float> area, const ArrangementLayout::Block& next,
                                  const TimeAxis& axis, juce::Rectangle<int> visible, Style style)
{
    const auto* track = scene.track (block.colorOf);
    const auto* clip = scene.clip (block.clip);
    if (track == nullptr || clip == nullptr || ! clip->audio || area.getWidth() < 6.0f) return;
    const auto common = area.withLeft ((float) axis.toX (next.start));
    const juce::Graphics::ScopedSaveState state (g);
    if (! g.reduceClipRegion (common.getSmallestIntegerContainer())) return;

    if (area.getHeight() >= (float) clipHeightForBody)
    {
        const auto& colors = TrackColors::of (track->color);
        const auto mark = style.isSelected ? colors.markSelected : colors.mark;
        const auto content = area.withTrimmedTop ((float) clipBandHeight + 3.0f).withTrimmedBottom (3.0f);
        if (const auto entry = waveforms.get (clip->audio->file); entry.waveform != nullptr)
            paintWaveform (g, *clip->audio, *entry.waveform, block, content, axis, visible, juce::Colours::transparentBlack, mark);
        g.setColour (mark);
        if (area.getHeight() >= 32.0f) paintFades (g, *clip->audio, block, area, content, axis, false);
    }

    if (style.isSelected) drawSolidRing (g, area, size::radiusItem);
}

void ClipPainter::paintHeard (juce::Graphics& g, const recording::Heard& heard, int track, std::pair<Ticks, Ticks> range, Ticks now, juce::Rectangle<float> area,
                              const TimeAxis& axis, juce::Rectangle<int> visible)
{
    const auto& colors = TrackColors::of (color::record);
    const bool hasBody = area.getHeight() >= (float) clipHeightForBody;
    drawClip (g, area, colors.base, colors.body, hasBody ? clipBandHeight : (int) area.getHeight());
    if (! hasBody) return;
    g.setColour (colors.mark);
    const auto content = area.withTrimmedTop ((float) clipBandHeight + 3.0f).withTrimmedBottom (3.0f);

    if (heard.hasSound (track))
    {
        rectangles.clear();
        const float middle = content.getCentreY(), half = content.getHeight() / 2.0f;
        const int right = juce::jmin (visible.getRight(), (int) content.getRight());
        for (int x = juce::jmax (visible.getX(), (int) content.getX()); x < right; ++x)
            if (const auto peak = heard.peak (track, axis.toTicks (x), axis.toTicks (x + 1)))
            {
                const float top = juce::jmin (1.0f, peak->high) * half + 0.5f, bottom = juce::jmin (1.0f, -peak->low) * half + 0.5f;
                rectangles.addWithoutMerging ({ (float) x, middle - top, 1.0f, top + bottom });
            }
        g.fillRectList (rectangles);
        return;
    }

    PatternItem pattern;
    pattern.length = range.second - range.first;
    pattern.channels = { track };
    auto& notes = pattern.notes[track];
    for (auto& n : heard.notes (track))
    {
        notation::Note note;
        note.start = n.start - range.first;
        note.length = std::max<Ticks> (1, (n.isHeld ? std::max (now, n.start) : n.end) - n.start);
        note.pitch = n.pitch;
        notes.push_back (note);
    }

    ArrangementLayout::Block block;
    block.start = range.first;
    block.end = range.second;
    paintMarks (g, ClipOverview::of (pattern, track), block, pattern.length, content, axis, visible);
}
}
