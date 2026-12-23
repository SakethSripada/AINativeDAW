#include "SampleTests.h"
#include "dsp/control/Envelope.h"
#include "dsp/control/Glide.h"
#include "dsp/core/Handoff.h"
#include "dsp/sample/SampleReader.h"
#include "dsp/synth/SampleVoice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <thread>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

TEST_CASE ("a handoff keeps objects alive until the audio thread lets go", "[dsp][handoff]")
{
    Handoff<int> handoff;
    auto first = std::make_shared<const int> (1);
    std::weak_ptr<const int> watch = first;
    handoff.publish (std::move (first));
    CHECK (handoff.latest().get() == nullptr);
    CHECK (handoff.update());
    CHECK (! handoff.update());

    auto voice = handoff.latest();
    handoff.publish (std::make_shared<const int> (2));
    handoff.update();
    handoff.collect();
    CHECK (*voice == 1);
    CHECK (*handoff.latest() == 2);
    CHECK (! watch.expired());

    voice.reset();
    CHECK (! watch.expired());          // retired, but only the message thread may free it
    handoff.collect();
    CHECK (watch.expired());
}

TEST_CASE ("a handoff survives two busy threads", "[dsp][handoff]")
{
    struct Tracked
    {
        explicit Tracked (std::atomic<int>& c) : count (c)      { ++count; }
        ~Tracked()                                              { --count; value = -1; }
        std::atomic<int>& count;
        int value = 7;
    };

    std::atomic<int> alive { 0 };
    std::atomic<bool> done { false };
    bool intact = true;
    {
        Handoff<Tracked> handoff;
        std::thread audio ([&]
        {
            std::array<Handoff<Tracked>::Ref, 8> voices;

            for (std::size_t i = 0; ! done; ++i)
            {
                handoff.update();
                voices[i % voices.size()] = handoff.latest();

                for (auto& v : voices)
                    intact = intact && (! v || v->value == 7);
            }
        });

        for (int i = 0; i < 20000; ++i)
            handoff.publish (std::make_shared<const Tracked> (alive));

        done = true;
        audio.join();
    }
    CHECK (intact);
    CHECK (alive == 0);
}

TEST_CASE ("sinc reading keeps spurs below -100 dB", "[dsp][sample]")
{
    // A 10 kHz tone up to an octave either way, and the harder 15 kHz tone of the specification.
    struct Case { double hz, speed; };

    for (auto [hz, speed] : { Case { 10000, 0.5 }, { 10000, 0.63 }, { 10000, 0.9439 }, { 10000, 1.0595 }, { 10000, 1.337 }, { 10000, 1.9 },
                              { 5000, 0.63 }, { 5000, 1.337 }, { 5000, 3.7 }, { 15000, 0.63 }, { 1000, 14.3 } })
    {
        const auto sample = makeSineSample (hz, 44100, 24.0);
        const SampleReader reader (*sample);
        const auto readSpeed = SampleReader::Speed::from (speed);
        std::vector<float> output (65536);

        for (std::size_t i = 0; i < output.size(); ++i)
            output[i] = reader.readSource (1000.0 + (double) i * speed, readSpeed).left;

        const double expected[] { hz * speed };
        INFO (hz << " Hz at speed " << speed << ": " << worstSpurDb (output, 44100, expected) << " dB");
        CHECK (worstSpurDb (output, 44100, expected) < -100.0);
    }
}

TEST_CASE ("reading fast removes what would fold back", "[dsp][sample]")
{
    // 19 kHz read at double speed would alias to 6.1 kHz.
    for (double speed : { 1.7, 2.0, 3.0, 7.9 })
    {
        const auto sample = makeSineSample (19500, 44100, 12.0);
        const SampleReader reader (*sample);
        double energy = 0;

        for (int i = 0; i < 40000; ++i)
        {
            const double x = reader.readSource (500.0 + i * speed, SampleReader::Speed::from (speed)).left;
            energy += x * x;
        }

        const double level = 10.0 * std::log10 (energy / 40000 / 0.125 + 1.0e-20);
        INFO ("speed " << speed << ": " << level << " dB");
        CHECK (level < -90.0);
    }
}

TEST_CASE ("envelope stages take the time they say", "[dsp]")
{
    const auto c = Envelope::Coefficients::from ({ .attack = 0.01f, .hold = 0.02f, .decay = 0.1f, .release = 0.05f, .sustain = 0.5f }, 48000);
    Envelope envelope;
    envelope.start();
    int n = 0;

    const auto runUntil = [&] (Envelope::Stage stage)
    {
        const int start = n;
        for (; envelope.currentStage() != stage; ++n)
            envelope.next (c);
        return n - start;
    };

    CHECK (runUntil (Envelope::Stage::hold) == Approx (480).margin (1));
    CHECK (envelope.value() == 1.0);
    CHECK (runUntil (Envelope::Stage::decay) == Approx (960).margin (1));

    const int decaySamples = runUntil (Envelope::Stage::sustain);
    CHECK (decaySamples > 4000);
    CHECK (decaySamples <= 4801);
    CHECK (envelope.value() == 0.5);

    envelope.release();
    const int releaseSamples = runUntil (Envelope::Stage::idle);
    CHECK (releaseSamples > 2000);
    CHECK (releaseSamples <= 2401);
}

TEST_CASE ("a glide lands on its target on the exact sample", "[dsp]")
{
    for (float curve : { -1.0f, 0.0f, 1.0f })
    {
        Glide glide;
        glide.jumpTo (40);
        glide.glideTo (52, 0.1, 48000, curve);
        glide.advance (4799);
        CHECK (glide.value() < 52.0);
        glide.advance (1);
        CHECK (glide.value() == 52.0);
    }
}

TEST_CASE ("a voice filter that is off adds up to the input", "[dsp]")
{
    VoiceFilter filter;
    filter.start (VoiceFilter::Type::lowPass24);
    filter.update (VoiceFilter::Type::lowPass24, 500, 0.8, 16, 48000);
    const auto input = noise (0.5f, 4800);
    float worstStep = 0;

    for (std::size_t i = 0; i < input.size(); ++i)
    {
        if (i % 16 == 0)
            filter.update (i < 2400 ? VoiceFilter::Type::lowPass24 : VoiceFilter::Type::off, 500, 0.8, 16, 48000);

        float left = input.left[i], right = input.right[i];

        if (filter.isRunning())
            filter.process (left, right);

        if (i > 4700)
            worstStep = std::max (worstStep, std::abs (left - input.left[i]));
    }

    CHECK (worstStep == 0.0f);
    CHECK (! filter.isRunning());
}
