#pragma once

#include "dsp/delay/FixedSincTable.h"
#include "dsp/grain/GrainSource.h"
#include <cmath>

namespace daw::dsp
{
/** A loaded sound for grains that wander freely (see GrainSource.h): a place before its start, or too
    close to its end for the whole grain, is moved as far as it has to be.

    Many grains sound at once, so it reads with short kernels. They are accurate up to about half of the
    sound's own top frequency for each octave copy, which suits a voice that runs at twice the output's rate. */
class BoundedSound
{
public:
    explicit BoundedSound (const SampleBuffer& b) : buffer (&b), table (&FixedSincTable<8>::shared()), numFrames ((double) b.numFrames()) {}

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
        const double span = std::min (numFrames, std::abs (speed) * length);
        return speed < 0.0 ? std::clamp (position, span, numFrames) : std::clamp (position, 0.0, numFrames - span);
    }

    /** From one end to the other. The cloud keeps a little free for live recordings, which isn't needed here. */
    double longestGrain (double speed, double) const                { return (numFrames + LiveRecording::fade) / std::max (1.0e-9, std::abs (speed)); }
    double samplesLeft (double, double, double, int) const          { return 1.0e9; }

private:
    const SampleBuffer* buffer;
    const FixedSincTable<8>* table;
    double numFrames;
};
}
