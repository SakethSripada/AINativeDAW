#pragma once

#include "dsp/sample/SampleBuffer.h"
#include "dsp/stretch/Stretch.h"

namespace daw::dsp
{
/** What a recording was measured to be like. Shares go from 0 to 1. */
struct MaterialEstimate
{
    Material material = Material::song;
    float hits = 0;                                     // of the energy, in short sounds without a pitch
    float singleNotes = 0;                              // of the time that sounds, with one note alone
};

/** Message or background thread. Tells how to stretch a recording best. A tune played one note at a time
    counts as a voice, because the same way of stretching suits it. What hits a lot and has no key is
    drums; see detectKey(). Listens to half a minute at most. */
MaterialEstimate detectMaterial (const SampleBuffer&, bool hasKey);
}
