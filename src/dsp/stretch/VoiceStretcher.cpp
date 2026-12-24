#include "VoiceStretcher.h"
#include "dsp/core/Math.h"

namespace daw::dsp
{
namespace
{
/** Long enough for two periods of a low voice. */
int sizeFor (double sampleRate)
{
    int size = 512;
    while (size < sampleRate * 0.03) size *= 2;
    return size;
}

constexpr double reachSeconds = 0.0085;                 // half the longest period it looks for
constexpr int coarse = 4;

/** How alike two pieces are, from -1 to 1. */
float likeness (const float* a, const float* b, int n)
{
    float product = 0, energyA = 1.0e-12f, energyB = 1.0e-12f;
    for (int i = 0; i < n; ++i)
    {
        product += a[i] * b[i];
        energyA += a[i] * a[i];
        energyB += b[i] * b[i];
    }
    return product / std::sqrt (energyA * energyB);
}

/** Every fourth sample, each the mean of four. */
void makeCoarse (const std::vector<float>& from, std::vector<float>& to)
{
    to.resize (from.size() / coarse);
    for (std::size_t i = 0; i < to.size(); ++i) to[i] = 0.25f * (from[4 * i] + from[4 * i + 1] + from[4 * i + 2] + from[4 * i + 3]);
}
}

VoiceStretcher::VoiceStretcher (Recording& s, const TimeMap& m, double f)
    : source (s), map (m), size (sizeFor (s.sampleRate())), hop (size / 2), channels (s.channels()), reach ((int) (s.sampleRate() * reachSeconds) / coarse * coarse), faster (f),
      window ((std::size_t) size), time ((std::size_t) size), spectrum ((std::size_t) size), magnitudes ((std::size_t) size / 2 + 1), gains ((std::size_t) size / 2 + 1),
      nextFrame (-hop)
{
    for (int i = 0; i < size; ++i) window[(std::size_t) i] = (float) std::sin (pi * (i + 0.5) / size);
    for (auto* list : { &sum, &piece })
        for (auto& channel : *list) channel.assign ((std::size_t) size, 0.0f);
    if (std::abs (faster - 1) > 1.0e-6) envelope = std::make_unique<SpectralEnvelope> (window, s.sampleRate());
}

void VoiceStretcher::read (int count, float* const* destination)
{
    for (int done = 0; done < count;)
    {
        while (nextFrame <= position) add();

        const auto n = (int) std::min<std::int64_t> (count - done, nextFrame - position);
        for (int c = 0; c < channels; ++c)
        {
            auto& s = sum[c];
            std::copy_n (s.begin(), n, destination[c] + done);
            std::copy (s.begin() + n, s.end(), s.begin());
            std::fill (s.end() - n, s.end(), 0.0f);
        }

        position += n;
        done += n;
    }
}

void VoiceStretcher::readMono (std::int64_t from, int count, std::vector<float>& into)
{
    std::vector<float> other ((std::size_t) count);
    into.resize ((std::size_t) count);
    float* const pointers[] = { into.data(), other.data() };
    source.read (from, count, pointers);
    if (channels > 1)
        for (int i = 0; i < count; ++i) into[(std::size_t) i] += other[(std::size_t) i];
}

/** The place near `from` that goes on best after what was written last. */
int VoiceStretcher::bestShift (std::int64_t from)
{
    const auto goesOnAt = lastFrom + hop;
    if (from == goesOnAt) return 0;

    // Only the half that overlaps is compared.
    readMono (goesOnAt, hop, wanted);
    readMono (from - reach, hop + 2 * reach, offered);
    makeCoarse (wanted, coarseWanted);
    makeCoarse (offered, coarseOffered);

    // Among equals, the one closest to where it should be, or the timing would wander.
    const auto score = [&] (float like, int shift) { return like - 0.05f * (float) std::abs (shift) / (float) reach; };
    int best = 0;
    float highest = -2;

    for (int shift = -reach; shift <= reach; shift += coarse)
        if (const float s = score (likeness (coarseWanted.data(), coarseOffered.data() + (shift + reach) / coarse, hop / coarse), shift); s > highest)
        {
            highest = s;
            best = shift;
        }

    const int middle = best;
    highest = -2;
    for (int shift = std::max (-reach, middle - coarse); shift <= std::min (reach, middle + coarse); ++shift)
        if (const float s = score (likeness (wanted.data(), offered.data() + shift + reach, hop), shift); s > highest)
        {
            highest = s;
            best = shift;
        }

    return best;
}

/** The recording ran faster, which moved the formants up along with the pitch. */
void VoiceStretcher::moveFormants()
{
    std::vector<AlignedVector> spectra;
    std::fill (magnitudes.begin(), magnitudes.end(), 0.0f);

    for (int c = 0; c < channels; ++c)
    {
        std::copy_n (piece[c].begin(), size, time.begin());
        fft.forward (time.data(), spectrum.data());
        magnitudes[0] += std::abs (spectrum[0]);
        magnitudes[(std::size_t) size / 2] += std::abs (spectrum[1]);
        for (int b = 1; b < size / 2; ++b) magnitudes[(std::size_t) b] += std::hypot (spectrum[(std::size_t) (2 * b)], spectrum[(std::size_t) (2 * b + 1)]);
        spectra.push_back (spectrum);
    }

    envelope->measure (magnitudes);
    double before = 0, after = 0;

    for (int b = 0; b <= size / 2; ++b)
    {
        constexpr float most = 4.6f;                    // 40 dB
        const float gain = std::exp (std::clamp (envelope->at (b * faster) - envelope->at (b), -most, most)), level = magnitudes[(std::size_t) b];
        gains[(std::size_t) b] = gain;
        before += level * level;
        after += level * level * gain * gain;
    }

    // Partials move along the curve, which changes how much there is of all of them together.
    const float level = after > 0 ? (float) std::sqrt (before / after) : 1.0f;

    for (int c = 0; c < channels; ++c)
    {
        auto& s = spectra[(std::size_t) c];
        s[0] *= gains[0] * level;
        s[1] *= gains[(std::size_t) size / 2] * level;
        for (int i = 2; i < size; ++i) s[(std::size_t) i] *= gains[(std::size_t) i / 2] * level;
        fft.inverse (s.data(), time.data());
        std::copy_n (time.begin(), size, piece[c].begin());
    }
}

void VoiceStretcher::add()
{
    // The middle of the piece is what the map is about.
    auto from = (std::int64_t) std::llround (map.inputAt ((double) (nextFrame + hop))) - hop;
    if (! isFirst) from += bestShift (from);

    float* const pointers[] = { piece[0].data(), piece[1].data() };
    source.read (from, size, pointers);

    for (int c = 0; c < channels; ++c)
        for (int i = 0; i < size; ++i) piece[c][(std::size_t) i] *= window[(std::size_t) i];

    if (envelope != nullptr) moveFormants();
    const auto offset = (int) (nextFrame - position);

    for (int c = 0; c < channels; ++c)
        for (int i = std::max (0, -offset); i < size && offset + i < size; ++i)
            sum[c][(std::size_t) (offset + i)] += piece[c][(std::size_t) i] * window[(std::size_t) i];

    isFirst = false;
    lastFrom = from;
    nextFrame += hop;
}
}
