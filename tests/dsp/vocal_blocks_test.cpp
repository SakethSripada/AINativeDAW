#include "EffectMeasurements.h"
#include "SungMeasurements.h"
#include "dsp/devices/harmony/HarmonyDevice.h"
#include "dsp/devices/tune/TuneDevice.h"
#include "dsp/devices/vocoder/VocoderDevice.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

/** The common check feeds noise, in which there is no pitch to follow, and only blocks that are whole ticks. */
TEST_CASE ("with a voice and played notes, the size of the blocks changes nothing", "[dsp][tune][harmony][vocoder]")
{
    const SungNote notes[] { { .start = 0.1, .length = 0.5, .pitch = 50.3, .glideFrom = -2, .vibratoCents = 40 },
                             { .start = 0.62, .length = 0.5, .pitch = 57.4, .glideFrom = 3, .vowel = vowelEe, .startsWithS = true },
                             { .start = 1.2, .length = 0.5, .pitch = 65.3, .vibratoCents = 60, .vowel = vowelOo } };
    const auto sung = Singer {}.sing (notes, 1.8);

    using Type = NoteEvent::Type;
    const NoteEvent keys[] { { .sampleOffset = 5003, .noteId = 1, .pitch = 60 }, { .sampleOffset = 20011, .noteId = 2, .pitch = 64 }, { .sampleOffset = 30007, .noteId = 3, .pitch = 67 },
                             { .type = Type::pitchBend, .sampleOffset = 35003, .bendSemitones = 0.5f }, { .type = Type::off, .sampleOffset = 40009, .noteId = 1 },
                             { .type = Type::off, .sampleOffset = 51001, .noteId = 3 }, { .sampleOffset = 51002, .noteId = 4, .pitch = 55.5f, .bendSemitones = 0.3f } };

    struct Case { std::string_view name; Factory create; };
    const Factory tune = [] { return std::make_unique<TuneDevice>(); }, harmony = [] { return std::make_unique<HarmonyDevice>(); }, vocoder = [] { return std::make_unique<VocoderDevice>(); };
    const Case cases[] { { "tune", withDefaults (tune, { { "retune", 0 }, { "transpose", 7 }, { "formant", -3 } }) }, { "tune live", withDefaults (tune, { { "engine", 1 }, { "transpose", -5 } }) },
                         { "harmony", withDefaults (harmony, { { "loosen", 100 } }) }, { "harmony played", withDefaults (harmony, { { "mode", 2 }, { "voice3.on", 1 } }) },
                         { "vocoder", withDefaults (vocoder, { { "noise", 20 } }) }, { "mouth", withDefaults (vocoder, { { "engine", 1 }, { "glide", 100 }, { "noise", 20 } }) } };

    for (auto& c : cases)
    {
        auto reference = sung.audio;
        run (*prepared (c.create), reference, 480, keys);

        for (int size : { 1, 65, 333 })
        {
            auto other = sung.audio;
            run (*prepared (c.create), other, size, keys);
            INFO (c.name << " in blocks of " << size);
            CHECK (differenceDb (reference, other) < -100);
        }
    }
}
