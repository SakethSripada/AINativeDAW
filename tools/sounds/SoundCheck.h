#pragma once

#include "commands/PresetSound.h"
#include "sampled/Packs.h"

/** Playing every key of a recorded instrument and measuring what comes out. */
namespace daw::tools
{
struct Problem
{
    std::string kind;                                   // "pitch", "click"
    int key = 0, velocity = 0;
    double amount = 0;
};

struct CheckResult
{
    std::string error;                                  // it couldn't be loaded
    double loadSeconds = 0;                             // until it can play
    int numNotes = 0, numRegions = 0;
    double loudness = -100, peak = -100;                // of a phrase that shows the sound; drums go by their peak
    double loudest = -100;                              // the highest peak of any single note, dB
    double worstPitch = 0;                              // cents
    std::vector<Problem> problems;

    /** What to do with it. A broken one has something that anybody hears as a fault. A rough one isn't even across
        its keys or not quite in tune, and belongs behind the others. */
    enum class Verdict { fine, rough, broken };
    Verdict verdict() const;
};

/** The instrument with this sound, as it is without any settings. */
Result<commands::PresetSound> playerFor (const sampled::Sound&);

/** From soft to loud. */
inline constexpr std::array allVelocities { 20, 50, 80, 105, 127 };
inline constexpr std::array loudestVelocity { 127 };

/** With a step of more than one, some keys are left out. */
CheckResult checkSound (const sampled::Sound&, int keyStep, std::span<const int> velocities);
}
