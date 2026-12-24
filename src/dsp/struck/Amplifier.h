#pragma once

#include "dsp/filter/DcBlocker.h"
#include "dsp/filter/Shelf.h"
#include "dsp/nonlinear/Drive.h"
#include "dsp/struck/FollowedSettings.h"
#include "dsp/struck/KeyedVoices.h"

namespace daw::dsp::struck
{
/** The amplifier inside an electric instrument: bass and treble, a tube that can be pushed into
    distortion, and a level for each side. Works at the voices' rate. */
class Amplifier
{
public:
    void prepare (double voiceRate)
    {
        for (auto& d : dcBlockers) d.prepare (voiceRate);
        low = Shelf::Settings::make (1.0, 1.0, std::tan (pi * 250.0 / voiceRate));
        high = Shelf::Settings::make (1.0, 1.0, std::tan (pi * 2500.0 / voiceRate));
        reset();
    }

    void reset()
    {
        for (auto& d : drives) d.reset();
        for (auto& d : dcBlockers) d.reset();
        for (auto* pair : { &lows, &highs }) for (auto& s : *pair) s.reset();
    }

    /** All in dB, for the end of the tick that begins. */
    void aim (float driveDb, float bassDb, float trebleDb, double samples, bool isFirst)
    {
        // Drive keeps full scale where it is. The second gain keeps the level of music instead.
        const double push = (double) dbToGain (driveDb) - 1.0;
        drive.aim (push, samples, isFirst);
        makeup.aim (push < 1.0e-3 ? 1.0 : usual * std::tanh (push) / std::tanh (push * usual), samples, isFirst);
        bass.aim ((double) dbToGain (bassDb), samples, isFirst);
        treble.aim ((double) dbToGain (trebleDb), samples, isFirst);
    }

    std::array<Slope, 2> gains;                         // left and right, after everything else

    void process (Piece& piece, int samples)
    {
        for (std::size_t side = 0; side < 2; ++side)
        {
            auto& audio = side == 0 ? piece.left : piece.right;
            auto g = gains[side], push = drive, level = makeup, boom = bass, shine = treble;

            for (std::size_t i = 0; i < (std::size_t) samples; ++i)
            {
                low.low = boom.value;
                high.high = shine.value;
                const double x = highs[side].process (lows[side].process ((double) audio[i], low), high);
                audio[i] = (float) (dcBlockers[side].process (drives[side].process (x, push.value, Drive::Curve::tube)) * level.value * g.value);
                for (auto* each : { &g, &push, &level, &boom, &shine }) each->value += each->step;
            }

            gains[side] = g;
        }

        for (auto* each : { &drive, &makeup, &bass, &treble }) each->advance (samples);
    }

private:
    static constexpr double usual = 0.35;               // of peaks, for the level of music
    Slope drive, makeup, bass, treble;
    Shelf::Settings low, high;
    std::array<Shelf, 2> lows, highs;
    std::array<Drive, 2> drives;
    std::array<DcBlocker<>, 2> dcBlockers;              // the uneven curve of the tube leaves some
};
}
