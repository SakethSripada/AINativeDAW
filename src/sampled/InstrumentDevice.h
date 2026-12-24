#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/core/Handoff.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/filter/Shelf.h"
#include "dsp/synth/HeldNotes.h"
#include "sampled/Engine.h"
#include "sampled/InstrumentParameters.h"
#include <mutex>

namespace daw::sampled
{
/** Plays recorded instruments from sound packs and from SFZ files.

    Everything runs in steps of Engine::blockSize that begin where playback began, so that blocks of
    any length give the same result. That makes the device late by one step, which it reports. */
class InstrumentDevice final : public dsp::Processor
{
public:
    enum Data : std::size_t { soundName, soundFile };

    static std::unique_ptr<dsp::Processor> create();

    InstrumentDevice();
    ~InstrumentDevice() override;

    /** What it plays, or null. Any thread but the audio thread. */
    std::shared_ptr<const SfzSound> sound() const;

    std::string_view id() const override                            { return "instrument"; }
    std::string_view name() const override                          { return "Recorded Instrument"; }
    bool isInstrument() const override                              { return true; }
    std::span<const dsp::ParameterInfo> parameters() const override { return instrument::parameterTable; }
    std::span<const dsp::DataInfo> data() const override;
    dsp::DataResult prepareData (std::size_t, std::string_view) const override;
    void setData (std::size_t, std::shared_ptr<const dsp::PreparedData>) override;
    void prepare (const dsp::Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override     { values[index] = value; }
    void process (dsp::Block&) override;
    double settleSeconds() const override                       { return 0; }
    int latencySamples() const override                             { return Engine::blockSize; }
    double tailSeconds() const override;

private:
    struct Prepared;

    struct Loaded
    {
        std::unique_ptr<Engine> engine;                             // only the audio thread uses it once it is published
    };

    using Sounds = dsp::Handoff<Loaded>;

    /** A key that is down. */
    struct Key
    {
        std::int32_t noteId = 0;
        Engine::Note note;
        double from = 0, to = 0;                                    // the slide, in semitones above the key
        std::int64_t slideStart = 0, slideLength = 0;
        float bend = 0;

        double slideAt (std::int64_t time) const;
    };

    std::array<float, instrument::numParameters> values;
    Sounds sounds;
    Sounds::Ref current, outgoing;                                  // the one that plays, and the one it replaced, fading
    int fadeLeft = 0;

    // Whoever loads and whoever prepares. The audio thread never takes it.
    mutable std::mutex loading;
    std::array<std::shared_ptr<const Prepared>, 2> chosen;
    std::shared_ptr<const Loaded> newest;
    std::shared_ptr<const SfzSound> playing;
    dsp::Setup setup;
    int numVoices = 64;
    std::atomic<float> soundTail { 0 };

    std::array<Key, 128> keys;
    std::size_t numKeys = 0;
    dsp::HeldNotes held;                                            // for mono and legato
    int nextId = 1;
    std::int64_t time = 0;                                          // of the start of the step, in samples since reset

    std::array<float, Engine::blockSize> left {}, right {}, fadingLeft {}, fadingRight {};
    int position = 0;                                               // within the step
    float bend = 0, smoothBend = 0, wheel = 0, sentWheel = 0;
    std::array<float, instrument::numControls> controls {};
    dsp::LinearSmoother leftGain, rightGain, brightness;
    std::array<dsp::Shelf, 2> toneFilters;
    dsp::Shelf::Settings toneSettings;
    std::array<dsp::DcBlocker<double>, 2> offsetFilters;            // some old recordings aren't centered

    instrument::Voicing voicing() const                             { return (instrument::Voicing) (int) std::lround (values[instrument::voicing]); }
    Engine* engine() const                                          { return current ? current->engine.get() : nullptr; }
    float cents (const Key& key, int at) const;
    Key* findKey (std::int32_t noteId);
    void removeKey (Key&);

    void setTargets();
    void takeNewSound();
    void renderStep();
    Engine::Shape shape();
    void sendControls (bool atOnce);
    void handle (const dsp::NoteEvent&, int at);
    void noteOn (const dsp::NoteEvent&, int at);
    void noteOff (std::int32_t noteId, int at);
    void strike (const dsp::NoteEvent&, int at, double slideFrom, float seconds);
    void slideTo (Key&, double semitones, float seconds, int at);
    void endAll (int at);
};
}
