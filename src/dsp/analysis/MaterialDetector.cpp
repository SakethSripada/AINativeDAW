#include "MaterialDetector.h"
#include "dsp/pitch/VoicePitchTracker.h"
#include "dsp/stretch/PartSplitter.h"

namespace daw::dsp
{
namespace
{
constexpr double longestSeconds = 30;
constexpr float manyHits = 0.12f, mostlyNotes = 0.72f, isClear = 0.8f;

/** One channel of a part of the audio. */
class Excerpt final : public Recording
{
public:
    Excerpt (const SampleBuffer& b, std::int64_t f, std::int64_t frames) : Recording (1, frames, b.sampleRate()), audio (b.channel (0) + f) {}

    void read (std::int64_t start, int count, float* const* destination) override
    {
        for (int i = 0; i < count; ++i) destination[0][i] = start + i >= 0 && start + i < frames() ? audio[start + i] : 0.0f;
    }

private:
    const float* audio;
};

float shareOfHits (Recording& excerpt)
{
    PartSplitter parts (excerpt);
    std::vector<float> audio (4096);
    float* const destination[] = { audio.data() };
    double tones = 1.0e-12, hits = 0;

    for (std::int64_t at = 0; at < excerpt.frames(); at += (std::int64_t) audio.size())
        for (auto* part : { &parts.tones(), &parts.hits() })
        {
            part->read (at, (int) audio.size(), destination);
            for (float x : audio) (part == &parts.hits() ? hits : tones) += x * x;
        }

    return (float) (hits / (hits + tones));
}

float shareOfSingleNotes (Recording& excerpt, float peak)
{
    VoicePitchTracker tracker;
    tracker.prepare (excerpt.sampleRate(), {});
    std::vector<float> audio (4096);
    float* const destination[] = { audio.data() };
    const float quiet = peak * peak * 0.0006f;          // about 32 dB below the peak
    double level = 0;
    int sounding = 0, notes = 0;

    for (std::int64_t at = 0; at < excerpt.frames(); at += (std::int64_t) audio.size())
    {
        excerpt.read (at, (int) audio.size(), destination);

        for (float x : audio)
        {
            level += 0.001 * (x * x - level);
            if (! tracker.push (x) || level < quiet) continue;
            ++sounding;
            if (tracker.reading().isVoiced && tracker.reading().clarity > isClear) ++notes;
        }
    }

    return sounding > 0 ? (float) notes / (float) sounding : 0.0f;
}
}

MaterialEstimate detectMaterial (const SampleBuffer& audio, bool hasKey)
{
    // The middle, as songs begin with something else.
    const auto length = std::min (audio.numFrames(), (std::int64_t) (longestSeconds * audio.sampleRate()));
    Excerpt excerpt (audio, (audio.numFrames() - length) / 2, length);
    MaterialEstimate result { Material::song, shareOfHits (excerpt), shareOfSingleNotes (excerpt, audio.peak()) };
    if (result.singleNotes > mostlyNotes)        result.material = Material::voice;
    else if (! hasKey && result.hits > manyHits) result.material = Material::drums;
    return result;
}
}
