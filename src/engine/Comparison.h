#pragma once

#include "engine/Transport.h"

namespace daw
{
/** Lets the user switch between a project and another version of it while it plays. Both run at
    once, so switching is immediate, and only the sound changes: the project's own transport
    still says where playback is.

    What it can't do: it takes the processing power of both, and a version with other tempos can't
    be compared, because the same moment is a different bar in each. If the alternative's devices
    add delay it is heard that much later. A note that already sounds when the alternative joins
    is played from its beginning.

    Message thread only. Both projects and the transport must outlive it. */
class Comparison
{
public:
    /** Fails if the tempos differ. */
    static Result<std::unique_ptr<Comparison>> create (Transport& original, const Project& originalProject, const Project& alternative);
    ~Comparison();

    /** Keeps the alternative's transport like the original's. Call it several times a second. */
    void update();

    void listenToAlternative (bool);
    bool isListeningToAlternative() const       { return shared.wantsAlternative; }

    /** Turns the louder one down, because louder sounds better. */
    void setMatchesLoudness (bool);

    /** How much louder the alternative is, in LU, once there is enough to tell. */
    std::optional<float> loudnessDifference() const;

    /** Measures again, after the alternative has changed. */
    void restartMeasurement();

    /** For the meters while the alternative is heard. */
    Transport& alternativeTransport()           { return playback; }

private:
    Transport& original;
    Transport playback;
    SharedPlayback& shared;
    bool matchesLoudness = true;
    std::optional<Transport::Range> loop;       // that the alternative goes around too

    Comparison (Transport& original, const Project& alternative);
    void start();
    void follow();
};
}
