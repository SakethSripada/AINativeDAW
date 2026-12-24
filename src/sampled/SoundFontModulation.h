#pragma once

#include <vector>

namespace daw::sampled
{
/** What a SoundFont lets the velocity, the key or a controller change in a zone. */
struct FontModulator
{
    int source = 0, target = 0, amount = 0, scale = 0;  // as the file has them

    /** How much it adds for this note, with every controller where it rests. */
    double at (int key, int velocity) const;

    /** Its place is taken by another of the same kind. */
    bool replaces (const FontModulator&) const;

    /** The format's own rule that softer notes are quieter, with another strength. */
    bool isLevelByVelocity() const;

    /** Follows the velocity along a curve instead of a line, other than the level. */
    bool isBentByVelocity() const;

    /** Silent unless somebody blows into a breath controller. */
    bool needsBreath() const;
};

using FontModulators = std::vector<FontModulator>;

/** Adds one, in the place of another of its kind. */
void replaceOrAdd (FontModulators&, const FontModulator&);
}
