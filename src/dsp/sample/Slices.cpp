#include "Slices.h"
#include "dsp/core/Math.h"
#include <utility>

namespace daw::dsp
{
std::shared_ptr<SliceSource> SliceSource::analyze (std::shared_ptr<const SampleBuffer> buffer)
{
    auto source = std::make_shared<SliceSource>();
    source->rhythm = analyzeRhythm (*buffer);
    source->beatsPerMinute = source->rhythm.beatsPerMinute;

    constexpr float silent = 1.0e-5f;
    const auto isSilentAt = [&] (std::int64_t i) { return std::abs (buffer->channel (0)[i]) < silent && std::abs (buffer->channel (1)[i]) < silent; };

    while (source->firstSound < buffer->numFrames() && isSilentAt (source->firstSound))
        ++source->firstSound;

    source->audio = std::move (buffer);
    return source;
}

SliceList findSlices (const SliceSource& source, const SliceSettings& settings, const SliceEdits& edits)
{
    SliceList list;

    if (source.audio == nullptr || source.audio->numFrames() == 0)
        return list;

    const auto numFrames = source.audio->numFrames();
    const double rate = source.audio->sampleRate();
    std::array<std::int64_t, SliceList::capacity + 1> starts {};
    std::size_t count = 0;

    const auto isRemoved = [&] (std::int64_t frame)
    {
        const auto near = (std::int64_t) (0.002 * rate);
        return std::any_of (edits.removed.begin(), edits.removed.end(), [&] (double r) { return std::abs (std::llround (r * rate) - frame) <= near; });
    };

    const auto add = [&] (std::int64_t frame)
    {
        if (count < SliceList::capacity && frame >= 0 && frame < numFrames)
            starts[count++] = frame;
    };

    // Users' own markers go first, so that a crowded sample can't push them out.
    for (double seconds : edits.added)
        add (std::llround (seconds * rate));

    const auto addFound = [&] (std::int64_t frame) { if (! isRemoved (frame)) add (frame); };
    auto mode = settings.mode;

    if (mode == SliceMode::grid && source.beatsPerMinute <= 0.0)
        mode = SliceMode::equal;

    // The audio is covered from its start, except for silence that would leave the first key dead.
    std::int64_t opening = 0;

    switch (mode)
    {
        case SliceMode::transients:
        {
            const float strongEnough = minimumStrength (settings.sensitivity);
            const auto shortest = (std::int64_t) (settings.shortestSeconds * rate);
            bool isFirst = true;
            std::int64_t previous = 0;

            for (auto& onset : source.rhythm.onsets)
            {
                if (onset.strength < strongEnough)
                    continue;

                if (std::exchange (isFirst, false) && onset.frame <= source.firstSound + shortest / 4)
                    opening = previous = onset.frame;
                else if (onset.frame - previous >= shortest)
                    addFound (previous = onset.frame);
            }
            break;
        }

        case SliceMode::grid:
        {
            const double spacing = std::max (1.0, settings.gridBeats * 60.0 / source.beatsPerMinute * rate);

            for (double frame = (double) source.firstBeat - std::floor ((double) source.firstBeat / spacing) * spacing; frame < (double) numFrames; frame += spacing)
            {
                if (count >= SliceList::capacity)
                    break;

                // A sliver at the end is rounding, or the tail of a loop cut a little long.
                if (frame >= 1.0 && (double) numFrames - frame > spacing * 0.05)
                    addFound (std::llround (frame));
            }
            break;
        }

        case SliceMode::equal:
            for (int i = 1; i < settings.parts; ++i)
                addFound (numFrames * i / settings.parts);
            break;

        case SliceMode::manual:
            break;
    }

    starts[count++] = opening;
    std::sort (starts.begin(), starts.begin() + (long) count);
    const auto last = std::unique (starts.begin(), starts.begin() + (long) count);
    count = std::min ((std::size_t) (last - starts.begin()), SliceList::capacity);

    for (std::size_t i = 0; i < count; ++i)
        list.slices[i] = { starts[i], i + 1 < count ? starts[i + 1] : numFrames };

    list.count = count;
    return list;
}
}
