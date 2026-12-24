#pragma once

#include "modulation/Curve.h"
#include "modulation/Parameters.h"
#include <cstdint>
#include <span>

/** The formulas behind the modulators. Each gives the value at one moment from numbers alone, so
    a value doesn't depend on what was asked before: not on the size of the blocks, nor on where
    playback began, nor on which thread asks first. */
namespace daw::modulation
{
/** A note of the song, in seconds. */
struct SongNote
{
    double start = 0, end = 0;
    float pitch = 60, velocity = 100;
};

/** How many of the notes have started by then. */
int notesStarted (std::span<const SongNote>, double time);

/** Makes every other cycle longer, from -0.5 to 0.5. */
double withSwing (double cycles, double swing);

/** From -1 to 1. The width is the number of cycles to average over, around the place. */
double cycleValue (LfoShape, const CycleShape* custom, int seed, double cycles, double width);

/** Values from -1 to 1 that glide for a part of each step, from 0 to 1. */
double stepValue (std::span<const float> steps, double position, double glide);

struct RandomSettings
{
    int seed = 1;
    double glide = 0;                   // part of each step, 0 to 1
    double chance = 1;                  // of a new value, 0 to 1
    int levels = 0;                     // 0 or 1 doesn't round
};

double randomValue (const RandomSettings&, double position);

struct EnvelopeSettings
{
    double delay = 0, attack = 0.01, hold = 0, decay = 0.3, release = 0.3;      // seconds
    double sustain = 0.5;
};

/** Lets every note last until the ones before it have ended too, so that an envelope is only let go
    when nothing is held any more. The notes are in the order they start. */
std::vector<SongNote> heldTogether (std::vector<SongNote>);

/** From 0 to 1. A note that starts before the last one has faded goes on from there. */
double envelopeValue (const EnvelopeSettings&, std::span<const SongNote>, double time);

struct NotesSettings
{
    NotesFollow follow = NotesFollow::pitch;
    double low = 36, high = 84;
    int count = 4;
    double glide = 0;                   // seconds
};

/** From 0 to 1. */
double notesValue (const NotesSettings&, std::span<const SongNote>, double time);
}
