#pragma once

#include "dsp/Processor.h"
#include <vector>

namespace daw::dsp
{
/** Lets a device rest while nothing goes in and everything it had to say has died away, so that a track
    costs nothing where it is silent. A device rests once its input and its output have been below -140 dB
    for as long as its tail and whatever else it has to settle, and works again from the very sample at which something arrives. That is counted
    in samples, so block sizes don't change the result. What moves by itself goes on meanwhile. */
class Rest
{
public:
    /** Pieces of a block with more events than that aren't cut, so a device may begin a little early. */
    void prepare (double sampleRate, std::size_t maxEvents);

    /** After the device was reset. */
    void reset()                    { quiet = held = 0; isAsleep = false; }

    /** When something about the device changed, which it may take a while to get to. */
    void wake()                     { quiet = 0; isAsleep = false; }

    bool isResting() const          { return isAsleep; }

    void process (Processor&, const Block&);

private:
    double rate = 48000;
    int quiet = 0;                  // samples since something was heard
    int held = 0;                   // notes
    bool isAsleep = false;
    std::vector<NoteEvent> pieceEvents;

    Block piece (const Block&, int start, int count);
    void work (Processor&, Block, int needed);
};
}
