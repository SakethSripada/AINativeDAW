#pragma once

#include "dsp/delay/FixedSincTable.h"
#include "dsp/sample/SampleReader.h"
#include <cmath>

namespace daw::dsp
{
/** A loaded sound for grains that wander freely (see GrainSource.h): a place before its start or behind
    its end is moved into it, with room for the whole grain where the sound is long enough.

    Many grains sound at once, so it reads with short kernels. They are accurate up to about half of the
    sound's own top frequency for each octave copy, which suits a voice that runs at twice the output's rate. */
class WrappedSound
{
public:
    explicit WrappedSound (const SampleBuffer& b) : buffer (&b), table (&FixedSincTable<8>::shared()), numFrames ((double) b.numFrames()) {}

    struct Speed { int octave = 0; double scale = 1; };

    Speed speedFor (double framesPerSample) const
    {
        Speed s;
        for (double left = std::abs (framesPerSample); left > 1.0 && s.octave < SampleBuffer::numOctaves - 1; left *= 0.5)
        {
            ++s.octave;
            s.scale *= 0.5;
        }
        return s;
    }

    /** Outside the sound there is silence. */
    StereoFrame read (double position, const Speed& s) const
    {
        const double place = position * s.scale;
        if (! (place > -1.0 && place < (double) buffer->numFrames (s.octave))) return {};
        const auto before = (std::int64_t) (place + 1.0) - 1;
        const auto [left, right] = table->read (buffer->channel (0, s.octave) + before, buffer->channel (1, s.octave) + before, place - (double) before, 0);
        return { left, right };
    }

    double limitStart (double position, double speed, double, double length, int) const
    {
        if (position > 1.0e14) return position;                     // asks for the latest possible place, and there is none
        const double span = std::min (numFrames, std::abs (speed) * length), room = numFrames - span;
        const double wrapped = position - std::floor (position / numFrames) * numFrames;
        return speed < 0.0 ? std::max (wrapped, span) : std::min (wrapped, room);
    }

    double longestGrain (double, double) const                      { return 1.0e9; }
    double samplesLeft (double, double, double, int) const          { return 1.0e9; }

private:
    const SampleBuffer* buffer;
    const FixedSincTable<8>* table;
    double numFrames;
};
}
