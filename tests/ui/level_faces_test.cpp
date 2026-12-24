#include "FaceBench.h"
#include "ui/devices/displays/HeatedWave.h"
#include "ui/devices/displays/LimiterPicture.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::FaceBench;
using Catch::Approx;

TEST_CASE ("the lines of the limiter are its ceiling and its gain", "[ui][devices][faces][limiter]")
{
    FaceBench b ("limiter");
    b.run ("device.set(d1, 'gain=6 dB; ceiling=-1 dB')");
    auto& picture = b.display<LimiterPicture>();

    // Without gain both lines lie in one place: from above it is the ceiling, and from below the gain.
    b.run ("device.set(d1, 'gain=0 dB')");
    CHECK (FaceBench::handle (picture, "Ceiling").has_value());
    b.dragHandle (picture, "Gain", { 0, 30 });
    CHECK (b.value ("gain") > 3.0f);
    b.run ("device.set(d1, 'gain=6 dB')");

    b.dragHandle (picture, "Gain", { 0, 30 });                      // down is louder
    CHECK (b.value ("gain") > 9.0f);
    CHECK (b.value ("ceiling") == Approx (-1.0f));
    b.dragHandle (picture, "Ceiling", { 0, 20 });
    CHECK (b.value ("ceiling") < -3.0f);

    // With the most gain the line lies below the picture, and still moves from where it really is.
    b.run ("device.set(d1, 'gain=30 dB; ceiling=-12 dB')");
    b.dragHandle (picture, "Gain", { 0, -12 });
    CHECK (b.value ("gain") < 30.0f);
    CHECK (b.value ("gain") > 24.0f);
}

TEST_CASE ("a wave without drive stays as it is, and drive presses it against the ceiling", "[ui][devices][faces][saturator]")
{
    FaceBench b ("saturator");
    auto& wave = b.display<HeatedWave>();
    b.run ("device.set(d1, 'curve=Clip; softness=0; drive=0; ceiling=0 dB')");
    CHECK (wave.peakAfter() == Approx (wave.peakBefore()).margin (0.02));

    b.run ("device.set(d1, 'drive=24; ceiling=-6 dB')");
    CHECK (wave.peakBefore() > 0.6f);
    CHECK (wave.peakAfter() == Approx (juce::Decibels::decibelsToGain (-6.0f)).margin (0.02));
}

TEST_CASE ("the saturator shows the sound while it plays, and a tone while it doesn't", "[ui][devices][faces][saturator]")
{
    FaceBench b ("saturator");
    auto& wave = b.display<HeatedWave>();
    const float tone = wave.peakBefore();
    CHECK (tone > 0.5f);
    b.prepare();
    b.frame->refresh();
    b.transport.play();
    b.playTone (0.2f, 12);
    CHECK (wave.peakBefore() == Approx (0.2f).margin (0.01));
    b.transport.stop();
    b.frame->refresh();
    CHECK (wave.peakBefore() == Approx (tone));
}

TEST_CASE ("noise is drawn as columns, and a tone as a line", "[ui][devices][faces][saturator]")
{
    FaceBench b ("saturator");
    auto& wave = b.display<HeatedWave>();
    CHECK_FALSE (wave.hasColumns());
    b.prepare();
    b.frame->refresh();
    b.transport.play();
    b.playTone (0.5f, 12, {}, 2.1f);                        // sixteen thousand times a second
    CHECK (wave.hasColumns());
    b.playTone (0.5f, 12);
    CHECK_FALSE (wave.hasColumns());
}

TEST_CASE ("ceiling and drive are set in the wave and at the curve", "[ui][devices][faces][saturator]")
{
    FaceBench b ("saturator");
    auto& wave = b.display<HeatedWave>();
    b.dragHandle (wave, "Ceiling", { 0, 30 });
    CHECK (b.value ("ceiling") < -2.0f);
    const float drive = b.value ("drive");
    b.dragHandle (wave, "Drive", { 0, -40 });
    CHECK (b.value ("drive") > drive + 10.0f);

    b.frame->setPage (Page::full);
    b.frame->refresh();
    auto& curve = b.display<SaturatorCurve>();
    const float driven = b.value ("drive"), ceiling = b.value ("ceiling");
    b.dragHandle (curve, "Drive", { 15, 0 });
    CHECK (b.value ("drive") < driven - 5.0f);
    b.dragHandle (curve, "Ceiling", { 0, 10 });
    CHECK (b.value ("ceiling") < ceiling);
}

TEST_CASE ("each curve of the saturator has a picture of its own", "[ui][devices][faces][saturator]")
{
    SaturatorModel model;
    std::vector<std::array<float, SaturatorModel::points>> curves;
    for (int c = 0; c < 8; ++c)
    {
        model.show (c, 12.0f);
        curves.push_back (model.curve());
        INFO (c);
        CHECK (curves.back()[SaturatorModel::points / 2] == Approx (0.0f).margin (0.15));         // tape and tube come through the middle a little beside it
        for (int other = 0; other < c; ++other)
        {
            float apart = 0.0f;
            for (std::size_t i = 0; i < curves.back().size(); ++i) apart = juce::jmax (apart, std::abs (curves[(std::size_t) other][i] - curves.back()[i]));
            CHECK (apart > 0.01f);
        }
    }
}
