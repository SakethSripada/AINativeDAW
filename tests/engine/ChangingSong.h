#pragma once

#include "commands/SessionFixture.h"

namespace daw::test
{
/** 120 bpm for four bars of 4/4, then two bars of 3/4 in which the tempo rises to 180, which holds
    for two bars, and then 90. The beats are 16, 22 and 28. */
struct ChangingSong : SessionFixture
{
    static constexpr const char* setUp = "song.tempo = 120; meter.set(at=5, meter='3/4'); tempo.set(at=5, bpm=180, over=2bar); tempo.set(at=9, bpm=90)";

    ChangingSong() { run (setUp); }

    /** Worked out on paper: a tempo that rises does so once in every sixteenth, by 2.5 bpm here. */
    static double secondsAt (double b)
    {
        double t = std::min (b, 16.0) * 0.5;
        for (int step = 0; step < 24; ++step) t += std::clamp (b - 16.0 - step * 0.25, 0.0, 0.25) * 60.0 / (120.0 + 2.5 * step);
        if (b > 22) t += (std::min (b, 28.0) - 22.0) / 3.0;
        if (b > 28) t += (b - 28.0) / 1.5;
        return t;
    }
};
}
