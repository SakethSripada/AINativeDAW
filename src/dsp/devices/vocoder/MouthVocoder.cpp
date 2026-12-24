#include "MouthVocoder.h"
#include "dsp/core/Math.h"
#include <bit>
#include <utility>

namespace daw::dsp
{
namespace
{
constexpr double windowSeconds = 0.022, hopSeconds = 0.004;
constexpr double silence = 1.0e-9;

/** The level at which the played sound counts as full. */
constexpr double usualLevel = 0.17;
}

void MouthVocoder::prepare (double sampleRate)
{
    halvings = sampleRate > 120000 ? 3 : sampleRate > 60000 ? 2 : 1;
    rate = sampleRate / (1 << halvings);
    double delay = 0;

    for (int i = 0; i < halvings; ++i)
    {
        const auto n = (std::size_t) i;
        halvesVoice[n].prepare (0.21, 60, piece >> (i + 1));
        halvesSound[n].prepare (0.21, 60, piece >> (i + 1));

        // Down and up again: each time half the length of the filter, at the higher rate of the two.
        delay += 2.0 * halvesSound[n].delay() * (1 << i);
    }

    thaw.prepare (rate, 0.08);
    hop = (int) std::lround (hopSeconds * rate);
    window.resize ((std::size_t) std::lround (windowSeconds * rate));
    for (std::size_t i = 0; i < window.size(); ++i)
        window[i] = (float) (0.5 - 0.5 * std::cos (twoPi * ((double) i + 0.5) / (double) window.size()));
    frame.assign (window.size(), 0.0f);

    // Twice the window, as raising the vowels by an octave reads twice as far.
    history.assign (std::bit_ceil (window.size() * 2 + 8), 0.0f);

    // A shape counts for the middle of its window, and is reached at the end of the next hop.
    const auto late = window.size() / 2 + (std::size_t) hop;
    lateLeft.assign (late, 0.0f);
    lateRight.assign (late, 0.0f);
    totalDelay = piece + (int) std::lround (delay) + (int) late * (1 << halvings);
    reset();
}

void MouthVocoder::reset()
{
    for (auto& h : halvesVoice) if (h.delay() > 0) h.reset();
    for (auto& h : halvesSound) if (h.delay() > 0) h.reset();
    for (auto* v : { &history, &lateLeft, &lateRight }) std::fill (v->begin(), v->end(), 0.0f);
    incoming = outgoing = {};
    filled = 0;
    written = latest = 0;
    untilHop = 0;
    from = to = now = {};
    mouth.reset();
    thaw.snap (1.0f);
    voicePower = soundPower = spokenPower = 0;
}

void MouthVocoder::process (const float* voice, float* left, float* right, const Settings& s, int numSamples)
{
    for (int n = 0; n < numSamples; ++n)
    {
        const auto i = (std::size_t) filled;
        incoming[0][i] = voice[n];
        incoming[1][i] = left[n];
        incoming[2][i] = right[n];
        left[n] = outgoing[1][i];
        right[n] = outgoing[2][i];
        if (++filled < piece) continue;
        filled = 0;
        processPiece (s);
    }
}

void MouthVocoder::processPiece (const Settings& s)
{
    auto spoken = incoming[0], unused = incoming[0], left = incoming[1], right = incoming[2];
    int count = piece;

    for (int i = 0; i < halvings; ++i)
    {
        std::array<float, piece> a, b, c, d;
        const float* voiceIn[] { spoken.data(), unused.data() };
        const float* soundIn[] { left.data(), right.data() };
        float* voiceOut[] { a.data(), b.data() };
        float* soundOut[] { c.data(), d.data() };
        count /= 2;
        halvesVoice[(std::size_t) i].down (voiceIn, voiceOut, count);
        halvesSound[(std::size_t) i].down (soundIn, soundOut, count);
        std::copy_n (a.data(), count, spoken.data());
        std::copy_n (b.data(), count, unused.data());
        std::copy_n (c.data(), count, left.data());
        std::copy_n (d.data(), count, right.data());
    }

    for (int n = 0; n < count; ++n)
        processFrame (spoken[(std::size_t) n], left[(std::size_t) n], right[(std::size_t) n], s);

    for (int i = halvings; i-- > 0;)
    {
        std::array<float, piece> c, d;
        const float* in[] { left.data(), right.data() };
        float* out[] { c.data(), d.data() };
        halvesSound[(std::size_t) i].up (in, out, count);
        count *= 2;
        std::copy_n (c.data(), count, left.data());
        std::copy_n (d.data(), count, right.data());
    }

    outgoing[1] = left;
    outgoing[2] = right;
}

/** Listens to the last moments of the voice. Reading them faster raises the resonances. */
void MouthVocoder::readShape (double shiftSemitones)
{
    const double speed = std::exp2 (shiftSemitones / 12.0), length = (double) window.size();
    const double middle = (double) written - 2.0 - 0.5 * length * std::max (1.0, speed);
    const auto sample = [this] (std::int64_t i) { return history[(std::size_t) i & (history.size() - 1)]; };

    for (std::size_t i = 0; i < window.size(); ++i)
    {
        const double at = middle + ((double) i - 0.5 * length) * speed;
        const auto whole = (std::int64_t) std::floor (at);
        const auto t = (float) (at - (double) whole);
        const float a = sample (whole - 1), b = sample (whole), c = sample (whole + 1), d = sample (whole + 2);
        const float y = b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
        frame[i] = window[i] * y;
    }

    to = MouthShape::of (frame, rate);
}

void MouthVocoder::processFrame (float voice, float& left, float& right, const Settings& s)
{
    history[written++ & (history.size() - 1)] = voice;

    if (--untilHop <= 0)
    {
        untilHop = hop;
        from = to;
        if (! s.isFrozen) readShape (s.shiftSemitones);
    }

    if (untilHop % 4 == 0)
    {
        const double x = 1.0 - (double) untilHop / hop;
        for (std::size_t i = 0; i < MouthShape::order; ++i)
            now.reflections[i] = from.reflections[i] + (to.reflections[i] - from.reflections[i]) * x;
    }

    const auto place = written % lateLeft.size();
    const Double2 sound (std::exchange (lateLeft[place], left), std::exchange (lateRight[place], right));
    const Double2 y = mouth.process (sound, now);
    const auto powerOf = [] (Double2 z) { return 0.5 * (z.first() * z.first() + z.second() * z.second()); };

    // The filter changes the level of the sound depending on where its harmonics fall. That is taken back, so that
    // only the voice and the player decide how loud it is.
    const double steady = 1.0 / (0.012 * rate);

    // A freeze takes hold at once and lets go gently.
    if (s.isFrozen) thaw.snap (0.0f);
    else thaw.setTarget (1.0f);
    const double follow = thaw.next();
    const auto then = (double) history[(written - 1 - lateLeft.size()) & (history.size() - 1)];
    const double power = then * then, seconds = power > voicePower ? s.attackSeconds : s.releaseSeconds;
    voicePower += (power - voicePower) * follow * follow * std::min (1.0, 1.0 / (seconds * rate));
    soundPower += (powerOf (sound) - soundPower) * steady;
    spokenPower += (powerOf (y) - spokenPower) * steady;

    const double gain = std::sqrt (voicePower * (soundPower + silence) / (spokenPower + silence)) / usualLevel;
    left = (float) (y.first() * gain);
    right = (float) (y.second() * gain);
}
}
