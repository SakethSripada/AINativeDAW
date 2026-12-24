#include "dsp/core/Rest.h"
#include <algorithm>
#include <cmath>

namespace daw::dsp
{
namespace
{
constexpr float silent = 1.0e-7f;
constexpr double shortestWait = 5.0;        // seconds, in which settings that glide arrive and compressors let go
constexpr double longestWait = 60.0;        // for devices that ever fall silent

// Not a number counts as loud, so that it is never hidden.
bool isLoud (float x)       { return ! (std::abs (x) <= silent); }

int lastLoud (const float* x, int count)
{
    while (count > 0 && ! isLoud (x[count - 1])) --count;
    return count;
}

int firstLoud (const float* x, int count)
{
    return (int) (std::find_if (x, x + count, isLoud) - x);
}
}

void Rest::prepare (double sampleRate, std::size_t maxEvents)
{
    rate = sampleRate;
    pieceEvents.resize (maxEvents);
    reset();
}

Block Rest::piece (const Block& block, int start, int count)
{
    if (start == 0 && count == block.numSamples) return block;

    Block result = block;
    result.left += start;
    result.right += start;
    result.numSamples = count;
    if (block.sidechainLeft != nullptr)  result.sidechainLeft += start;
    if (block.sidechainRight != nullptr) result.sidechainRight += start;
    if (block.transport.isPlaying) result.transport.beatPosition += start * block.transport.beatsPerMinute / (60.0 * rate);

    const auto from = std::ranges::lower_bound (block.events, start, {}, &NoteEvent::sampleOffset);
    const auto to = std::ranges::lower_bound (block.events, start + count, {}, &NoteEvent::sampleOffset);
    const auto end = std::ranges::copy (from, to, pieceEvents.begin()).out;
    for (auto e = pieceEvents.begin(); e != end; ++e) e->sampleOffset -= start;
    result.events = { pieceEvents.begin(), end };
    return result;
}

void Rest::process (Processor& device, const Block& block)
{
    const double wait = std::max ({ shortestWait, device.tailSeconds(), device.settleSeconds() });

    if (! (wait <= longestWait) || block.events.size() > pieceEvents.size())
    {
        wake();
        auto whole = block;
        device.process (whole);
        return;
    }

    const int needed = (int) (wait * rate) + device.latencySamples();

    for (int done = 0; done < block.numSamples;)
    {
        const int left = block.numSamples - done;

        if (isAsleep)
        {
            const auto next = std::ranges::lower_bound (block.events, done, {}, &NoteEvent::sampleOffset);
            int until = next != block.events.end() ? std::min (left, next->sampleOffset - done) : left;
            for (const float* input : { (const float*) block.left, (const float*) block.right, block.sidechainLeft, block.sidechainRight })
                if (input != nullptr) until = firstLoud (input + done, until);

            std::fill_n (block.left + done, until, 0.0f);
            std::fill_n (block.right + done, until, 0.0f);
            if (until > 0) device.skip (until);
            done += until;
            if (until < left) wake();
            continue;
        }

        const int count = std::clamp (needed - quiet, 1, left);
        work (device, piece (block, done, count), needed);
        done += count;
    }
}

void Rest::work (Processor& device, Block part, int needed)
{
    int loud = 0;

    for (auto& e : part.events)
    {
        if (e.type == NoteEvent::Type::on)          ++held;
        else if (e.type == NoteEvent::Type::off)    held = std::max (0, held - 1);
        else if (e.type == NoteEvent::Type::allOff) held = 0;
        loud = e.sampleOffset + 1;
    }

    const auto listen = [&] (const float* x) { if (x != nullptr) loud = std::max (loud, lastLoud (x, part.numSamples)); };
    for (const float* x : { (const float*) part.left, (const float*) part.right, part.sidechainLeft, part.sidechainRight }) listen (x);
    device.process (part);
    listen (part.left);
    listen (part.right);

    quiet = held > 0 ? 0 : loud > 0 ? part.numSamples - loud : quiet + part.numSamples;
    isAsleep = quiet >= needed;
}
}
