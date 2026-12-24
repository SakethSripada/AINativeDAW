#pragma once

#include "sampled/SfzText.h"
#include <memory>

namespace sfz { class Sfizz; }

namespace daw::sampled
{
/** Plays one SfzSound. The library behind it gives slightly different results for blocks of different
    lengths, so it always gets blocks of this length, and whoever uses it is late by as much. */
class Engine
{
public:
    static constexpr int blockSize = 64;

    struct Note
    {
        int id = 1;                                     // more than 0
        int key = 60;
        float cents = 0;                                // away from the key
        float velocity = 0.8f, pan = 0, gain = 1;
        float skipSeconds = 0;                          // of the start of the recording
    };

    /** For all notes. */
    struct Shape
    {
        float attackSeconds = 0, releaseScale = 1;      // from the next note on
        float vibratoCents = 0, vibratoHertz = 5.5f;
        float cents = 0;
    };

    /** Reads the beginning of every sample. Any thread. */
    static Result<std::unique_ptr<Engine>> load (std::shared_ptr<const SfzSound>);
    ~Engine();

    const SfzSound& sound() const                       { return *source; }
    int numSamples() const;

    /** While nothing else uses it. Offline, it waits for the disk rather than leaving a note out. */
    void prepare (double sampleRate, bool isOffline, int voices);

    /** All that follows is for the audio thread. Nothing of what came before is left after this. */
    void restart (float cents);

    /** Times are in samples from the start of the next block. */
    void start (const Note&, int time);
    void end (const Note&, int time);
    void slide (int id, float cents, float seconds, int time);
    void cut (int id, int time);                        // within a few milliseconds
    void cutAll (int time)                              { cut (0, time); }
    void setController (int number, float value, int time);
    void setPressure (float value, int time);
    void setKeyPressure (int key, float value, int time);
    void setShape (const Shape&);

    /** Replaces what is in the buffers with the next blockSize samples. A sound whose samples or settings are damaged
        can give something that isn't sound. Then there is silence, everything is as after restart(), and it returns false. */
    bool render (float* left, float* right);

    int numVoices() const;

private:
    explicit Engine (std::shared_ptr<const SfzSound>);

    std::shared_ptr<const SfzSound> source;
    std::unique_ptr<sfz::Sfizz> player;
    float lastCents = 0;
    unsigned numCalls = 0;

    void seed();
};
}
