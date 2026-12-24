#include "DrumLoop.h"
#include "StretchTests.h"
#include "SungMeasurements.h"
#include "SyntheticSinger.h"
#include "SyntheticSong.h"
#include "dsp/analysis/KeyDetector.h"
#include "dsp/analysis/MaterialDetector.h"
#include <catch2/generators/catch_generators.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

TEST_CASE ("a stretched voice keeps its pitch and its wave, and its vowels when the pitch moves", "[dsp][stretch]")
{
    const double longer = GENERATE (0.75, 1.0, 1.2, 1.8), semitones = GENERATE (-4.0, 0.0, 4.0);
    const double pitch = GENERATE (48.0, 57.0, 67.0);
    constexpr double rate = 48000;
    const SungNote note { .start = 0, .length = 3.9, .pitch = pitch, .vowel = vowelAh };
    const SungNote moved { .start = 0, .length = 3.9, .pitch = pitch + semitones, .vowel = vowelAh };
    const auto sung = Singer {}.sing (std::span (&note, 1), 4.0).audio.left, wanted = Singer {}.sing (std::span (&moved, 1), 4.0).audio.left;
    const auto result = stretched ({ sung }, rate, Material::voice, { longer, semitones })[0];
    const double hertz = pitchToHz (pitch + semitones);
    const auto from = result.size() / 4, count = result.size() / 2;
    const std::vector<float> steady (result.begin() + (long) from, result.begin() + (long) (from + count)), reference (wanted.begin() + 48000, wanted.begin() + 144000);

    const double heard = pitchToHz (meanOf (pitchesOf (steady, rate, 0.05, 0.45)));

    INFO (longer << " times as long, pitch " << pitch << ", moved by " << semitones);
    CHECK (std::abs (centsBetween (heard, hertz)) < 4.0);
    CHECK (std::abs (vowelShift (steady, reference, hertz, rate) - 1) < 0.06);
    CHECK (std::abs (levelDb (steady) - levelDb (reference)) < 1.5);
}

TEST_CASE ("drums, a voice and a song are told apart", "[dsp][stretch]")
{
    const auto expect = [] (const char* what, const SampleBuffer& audio, Material wanted)
    {
        const auto found = detectMaterial (audio, detectKey (audio).has_value());
        INFO (what << ": hits " << found.hits << ", single notes " << found.singleNotes);
        CHECK (found.material == wanted);
    };

    for (unsigned seed = 1; seed < 9; ++seed) expect ("drum loop", *DrumLoop::make (seed).buffer(), Material::drums);

    using Feel = SyntheticSong::Feel;
    for (auto feel : { Feel::straight, Feel::swung, Feel::halfTime, Feel::fourOnTheFloor })
    {
        expect ("song", *SyntheticSong::make ({ .tempo = 97, .feel = feel, .root = 5, .isMinor = true }).buffer(), Material::song);
        expect ("tune", *SyntheticSong::make ({ .tempo = 128, .feel = feel, .hasDrums = false }).buffer(), Material::song);
        expect ("beat", *SyntheticSong::make ({ .tempo = 128, .feel = feel, .hasMusic = false }).buffer(), Material::drums);
    }

    for (double pitch : { 45.0, 57.0, 69.0 })
    {
        const std::array<SungNote, 3> notes { { { .start = 0.2, .length = 1.2, .pitch = pitch, .vibratoCents = 40, .startsWithS = true },
                                                { .start = 1.8, .length = 0.7, .pitch = pitch + 3, .glideFrom = -2, .vowel = vowelEe },
                                                { .start = 2.8, .length = 1.5, .pitch = pitch - 2, .vibratoCents = 60, .vowel = vowelOo, .startsWithS = true } } };
        const auto voice = Singer { .breathDb = -35 }.sing (notes, 5.0).audio.left;
        expect ("voice", *SampleBuffer::create (voice, {}, 48000), Material::voice);
    }
}
