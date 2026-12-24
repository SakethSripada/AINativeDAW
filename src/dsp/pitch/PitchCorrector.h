#pragma once

#include "dsp/Processor.h"
#include "dsp/synth/HeldNotes.h"
#include <optional>

namespace daw::dsp
{
/** Decides which note a voice means, and by how much to move it towards that note. */
class PitchCorrector
{
public:
    enum class Played { ignored, anyOctave, exact };    // what held notes do to the choice

    struct Settings
    {
        std::uint16_t notes = 0xfff;                    // bit n: the note n semitones above C may be sung
        double reference = 0;                           // semitones by which all notes lie above 440 Hz tuning
        double retuneSeconds = 0.02;                    // 0 jumps to the note at once
        double amount = 1;                              // 0 to 1
        double humanize = 0;                            // 0 to 1: held notes are corrected more slowly
        double flexCents = 0;                           // pitches this near to their note are left alone
        double vibratoCents = 0, vibratoHz = 5.5, vibratoDelay = 0.3;
        Played played = Played::anyOctave;
    };

    /** The voice rests, or there is no pitch in it. The next note starts as it is sung. */
    void rest();

    /** The shift in semitones for a sung pitch, a time after the last one. */
    double follow (double pitch, double seconds, const Settings&, const HeldNotes&);

    /** The note that was chosen last, on the scale of the reference tuning. */
    std::optional<double> note() const                  { return chosen; }

private:
    double choose (double pitch, const Settings&, const HeldNotes&) const;

    std::optional<double> chosen;
    double correction = 0, age = 0, vibratoTurns = 0;
};
}
