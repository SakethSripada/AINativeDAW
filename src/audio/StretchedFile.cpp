#include "StretchedFile.h"
#include "audio/AudioFiles.h"
#include "audio/FileAnalysis.h"

namespace daw::audio
{
namespace
{
constexpr int madeLike = 1;                             // to be raised when the same order should sound different

/** The parts of a recording that are played, one after another, so that a loop is read straight on. */
class Unrolled final : public dsp::Recording
{
public:
    struct Part { std::int64_t at = 0, from = 0; };     // of this recording, and of the source

    Unrolled (dsp::Recording& s, std::vector<Part> p, std::int64_t frames) : Recording (s.channels(), frames, s.sampleRate()), source (s), parts (std::move (p)) {}

    void read (std::int64_t start, int count, float* const* destination) override
    {
        for (int done = 0; done < count;)
        {
            const auto at = start + done;
            const auto after = std::upper_bound (parts.begin() + 1, parts.end(), at, [] (auto a, auto& part) { return a < part.at; });
            const auto& part = *std::prev (after);
            const auto n = (int) std::min<std::int64_t> (count - done, after != parts.end() ? after->at - at : count);
            float* const pointers[] = { destination[0] + done, channels() > 1 ? destination[1] + done : nullptr };
            source.read (part.from + at - part.at, n, pointers);
            done += n;
        }
    }

private:
    dsp::Recording& source;
    const std::vector<Part> parts;
};
}

juce::String StretchOrder::key() const
{
    juce::MemoryOutputStream text;
    text << madeLike << "|" << source.getFullPathName() << "|" << source.getLastModificationTime().toMilliseconds() << "|" << source.getSize() << "|"
         << (material ? (int) *material : -1) << "|" << juce::roundToInt (semitones * 1000.0) << "|" << (isReversed ? 1 : 0) << "|" << juce::int64 (std::llround (length * 1.0e5));
    for (auto& line : lines) text << "|" << juce::int64 (std::llround (line.at * 1.0e6)) << " " << juce::int64 (std::llround (line.seconds * 1.0e6)) << " " << juce::int64 (std::llround (line.speed * 1.0e9));
    return juce::String::toHexString (text.toString().hashCode64()) + juce::String::toHexString (text.toString().hashCode());
}

Status writeStretched (const StretchOrder& order, const juce::File& destination, const std::atomic<bool>& isCanceled)
{
    const auto file = FileRecording::open (order.source, order.isReversed);
    if (! file) return file.error();
    const double rate = (*file)->sampleRate(), total = (double) (*file)->frames() / rate;

    // One line after another in what is read too, which has to go on without gaps for that.
    std::vector<Unrolled::Part> parts;
    std::vector<dsp::TimeMap::Point> points;
    double read = 0, expected = -1;

    for (std::size_t i = 0; i < order.lines.size(); ++i)
    {
        const auto& line = order.lines[i];
        if (std::abs (line.seconds - expected) > 0.0005) parts.push_back ({ std::llround (read * rate), std::llround (line.seconds * rate) });
        points.push_back ({ line.at * rate, read * rate });
        const double length = ((i + 1 < order.lines.size() ? order.lines[i + 1].at : order.length) - line.at) * line.speed;
        read += length;
        expected = line.seconds + length;
    }

    points.push_back ({ order.length * rate, read * rate });
    Unrolled recording (**file, parts, std::llround (read * rate));

    // A file that is too long to be looked at is still stretched, as a song.
    dsp::StretchSettings settings { order.material.value_or (dsp::Material::song), dsp::TimeMap { points }, std::llround (order.length * rate), order.semitones, {} };

    if (const auto found = analyze (order.source))
    {
        if (! order.material) settings.material = (*found)->material;

        // Turned around, a sound ends where it began.
        if (! order.isReversed)
            for (std::size_t i = 0; i < parts.size(); ++i)
            {
                // Where a loop starts again is as sudden as an attack.
                if (i > 0) settings.attacks.push_back ((double) parts[i].at);
                const double from = (double) parts[i].from, to = from + (double) ((i + 1 < parts.size() ? parts[i + 1].at : recording.frames()) - parts[i].at);
                for (double attack : (*found)->attacks)
                    if (const double frame = attack * rate; frame >= from + (i > 0 ? 0.005 * rate : 0.0) && frame < to && attack < total) settings.attacks.push_back ((double) parts[i].at + frame - from);
            }
    }

    auto result = NewFile::create (destination, recording.channels(), rate);
    if (! result) return result.error();
    if (! dsp::stretch (recording, settings, [&] (const float* const* channels, int count) { return (*result)->add (channels, count) && ! isCanceled; }) && isCanceled) return Error { "canceled" };
    return (*result)->finish();
}
}
