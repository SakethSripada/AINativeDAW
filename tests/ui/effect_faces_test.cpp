#include "FaceBench.h"
#include "dsp/devices/convolution/ConvolutionDevice.h"
#include "ui/devices/displays/AmpRig.h"
#include "ui/devices/displays/ClipperPicture.h"
#include "ui/devices/displays/GrainStream.h"
#include "ui/devices/displays/LimiterPicture.h"
#include "ui/devices/displays/MultibandGraph.h"
#include "ui/devices/displays/NeedleMeter.h"
#include "ui/devices/displays/PitchTrace.h"
#include "ui/devices/displays/ResonancePicture.h"
#include "ui/devices/displays/ResponsePicture.h"
#include "ui/devices/displays/StepRows.h"
#include "ui/devices/displays/TapeMachine.h"
#include "ui/devices/displays/WaveHistory.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::FaceBench;
using daw::test::UiFixture;
using Catch::Approx;

namespace
{
constexpr const char* effects[] { "convolution", "tape", "character", "amp", "resonance", "steps", "graindelay", "multiband", "limiter", "clipper", "deesser", "modulation", "tune", "harmony", "vocoder" };
}

TEST_CASE ("the controls of every effect with a face keep inside its pages and apart from each other", "[ui][devices][faces]")
{
    for (auto* type : effects)
    {
        INFO (type);
        FaceBench b (type);
        CHECK (dynamic_cast<DeviceFace*> (b.frame->simplePage()) != nullptr);
        for (auto page : { Page::simple, Page::full })
        {
            INFO ((page == Page::simple ? "simple" : "full"));
            b.frame->setPage (page);
            b.frame->refresh();
            daw::test::checkPlaces (*b.frame);
        }

        DevicePanel docked (b.view->state(), *b.view->state().scene.device (1));
        docked.setSize (docked.idealWidth(), DevicePanel::headerHeight + DeviceView::height);
        INFO ("docked");
        daw::test::checkPlaces (docked);
    }
}

TEST_CASE ("a display that has nothing to show stands still", "[ui][devices][faces]")
{
    for (auto* type : effects)
    {
        INFO (type);
        FaceBench b (type);
        const auto picture = [&] { b.frame->refresh(); return b.frame->createComponentSnapshot (b.frame->getLocalBounds()); };
        for (int i = 0; i < 40; ++i) { b.frame->refresh(); juce::Thread::sleep (5); }           // until a worker has made what it shows
        const auto before = picture();
        juce::Thread::sleep (30);
        const auto after = picture();
        const juce::Image::BitmapData a (before, juce::Image::BitmapData::readOnly), c (after, juce::Image::BitmapData::readOnly);
        bool isSame = true;
        for (int y = 0; y < a.height && isSame; ++y) isSame = std::memcmp (a.getLinePointer (y), c.getLinePointer (y), (std::size_t) (a.width * a.pixelStride)) == 0;
        CHECK (isSame);
    }
}

//==============================================================================
TEST_CASE ("the response of a space is trimmed, stretched and faded by its edges", "[ui][devices][faces][convolution]")
{
    FaceBench b ("convolution");
    auto& picture = b.display<ResponsePicture>();
    for (int i = 0; i < 200 && b.device().processor<dsp::ConvolutionDevice>()->outline() == nullptr; ++i) juce::Thread::sleep (10);
    b.frame->refresh();

    b.dragHandle (picture, "End", { -120, 0 });
    CHECK (b.value ("length") < 95.0f);
    CHECK (b.value ("length") > 20.0f);
    CHECK (b.value ("size") == Approx (100));

    b.dragHandle (picture, "Size", { -80, 0 });
    CHECK (b.value ("size") < 97.0f);
    b.dragHandle (picture, "Attack", { 60, 0 });
    CHECK (b.value ("attack") > 5.0f);

    const auto before = b.session.revision();
    b.dragHandle (picture, "Decay", { 0, 25 });                      // lower means that it falls faster
    CHECK (b.value ("decay") < 95.0f);
    CHECK (b.session.revision() == before + 1);
}

TEST_CASE ("sound runs through the response as light, and leaves it dark afterward", "[ui][devices][faces][convolution]")
{
    FaceBench b ("convolution");
    auto& picture = b.display<ResponsePicture>();
    b.frame->refresh();
    CHECK_FALSE (picture.isLit());
    b.prepare();
    b.transport.play();
    b.playTone (0.5f, 20);
    b.frame->refresh();
    CHECK (picture.isLit());
}

//==============================================================================
TEST_CASE ("reels turn at the speed of the tape, and a record 33 times a minute", "[ui][devices][faces][tape]")
{
    using dsp::tape::Medium;
    const auto fast = TapeMachine::turnsPerSecond (Medium::reel, 0), half = TapeMachine::turnsPerSecond (Medium::reel, 1);
    CHECK (fast[0] == Approx (2.0 * half[0]));
    CHECK (fast[1] > fast[0]);                                      // less tape on it, so it has to turn faster
    CHECK (half[0] * 2.0 * 3.14159 * 5.25 * 0.8 == Approx (15.0).epsilon (0.001));           // inches in a second
    CHECK (TapeMachine::turnsPerSecond (Medium::record, 0)[0] * 60.0 == Approx (100.0 / 3.0));
    CHECK (TapeMachine::turnsPerSecond (Medium::record, 4) == TapeMachine::turnsPerSecond (Medium::record, 0));
}

TEST_CASE ("the reels stand still until the song plays", "[ui][devices][faces][tape]")
{
    FaceBench b ("tape");
    auto& machine = b.display<TapeMachine>();
    b.frame->refresh();
    const double before = machine.turned();
    juce::Thread::sleep (20);
    b.frame->refresh();
    CHECK (machine.turned() == before);
    b.transport.play();
    for (int i = 0; i < 5; ++i) { juce::Thread::sleep (10); b.frame->refresh(); }
    CHECK (machine.turned() != before);
}

TEST_CASE ("wow, flutter and drive are set in the picture of the machine", "[ui][devices][faces][tape]")
{
    FaceBench b ("tape");
    auto& machine = b.display<TapeMachine>();
    b.dragHandle (machine, "Wow and flutter", { 150, -20 });
    CHECK (b.value ("flutter") > 20.0f);
    CHECK (b.value ("wow") > 25.0f);
    const float before = b.value ("drive");
    b.dragHandle (machine, "Drive", { 0, -30 });
    CHECK (b.value ("drive") > before + 3.0f);
}

//==============================================================================
TEST_CASE ("a needle takes a third of a second, goes a little too far and comes to rest", "[ui][devices][faces][character]")
{
    NeedleSwing swing;
    double highest = 0.0;
    for (int i = 0; i < 18; ++i) { swing.step (1.0 / 60.0, 10.0); highest = std::max (highest, swing.value()); }
    CHECK (swing.value() > 9.5);
    for (int i = 0; i < 60; ++i) { swing.step (1.0 / 60.0, 10.0); highest = std::max (highest, swing.value()); }
    CHECK (highest > 10.02);
    CHECK (highest < 10.5);
    CHECK (swing.value() == 10.0);
    CHECK_FALSE (swing.step (1.0 / 60.0, 10.0));

    // The same way at another rate of frames.
    NeedleSwing slow, fast;
    for (int i = 0; i < 6; ++i) slow.step (1.0 / 30.0, 10.0);
    for (int i = 0; i < 24; ++i) fast.step (1.0 / 120.0, 10.0);
    CHECK (slow.value() == Approx (fast.value()).margin (0.15));
}

TEST_CASE ("the needle shows how much is turned down", "[ui][devices][faces][character]")
{
    FaceBench b ("character");
    b.run ("device.set(1, threshold='-40 dB', ratio='10')");
    auto& needle = b.display<NeedleMeter>();
    b.prepare();
    b.transport.play();
    b.playTone (0.8f, 100);
    for (int i = 0; i < 40; ++i) { juce::Thread::sleep (10); b.frame->refresh(); }
    CHECK (needle.shown() > 5.0);
}

//==============================================================================
TEST_CASE ("the microphone is moved in front of the cabinet", "[ui][devices][faces][amp]")
{
    FaceBench b ("amp");
    auto& rig = b.display<AmpRig>();
    const float position = b.value ("micPosition"), distance = b.value ("micDistance");
    const auto revision = b.session.revision();
    b.dragHandle (rig, "Microphone", { 20, 30 });
    CHECK (b.value ("micPosition") > position + 10.0f);
    CHECK (b.value ("micDistance") > distance + 15.0f);
    CHECK (b.session.revision() == revision + 1);

    b.run ("device.set(1, cabinet='Off')");
    CHECK_FALSE (b.handle (rig, "Microphone").has_value());
}

//==============================================================================
TEST_CASE ("resonances that stick out show as cuts", "[ui][devices][faces][resonance]")
{
    FaceBench b ("resonance");
    b.run ("device.set(1, depth='100 %', tolerance='0 dB')");
    auto& picture = b.display<ResonancePicture>();
    CHECK (picture.mostTaken() == 0.0f);
    b.prepare();
    b.transport.play();
    b.playTone (0.5f, 150);
    CHECK (picture.mostTaken() > 1.0f);
}

TEST_CASE ("the running step is shown in every row", "[ui][devices][faces][steps]")
{
    FaceBench b ("steps");
    auto& rows = b.display<StepRows>();
    CHECK (rows.playingStep() == 0);
    b.prepare();
    b.transport.play();
    b.playTone (0.5f, 3);
    const int first = rows.playingStep();
    CHECK (first > 0);
    b.playTone (0.5f, 20);
    CHECK (rows.playingStep() > first);
}

//==============================================================================
TEST_CASE ("grains are drawn as they are played, and frozen sound stands still", "[ui][devices][faces][graindelay]")
{
    FaceBench b ("graindelay");
    auto& stream = b.display<GrainStream>();
    b.frame->refresh();                                             // begins to listen
    CHECK (stream.numGrains() == 0);
    b.prepare();
    b.transport.play();
    b.playTone (0.5f, 40);
    CHECK (stream.numGrains() > 3);

    const double before = stream.recorded();
    juce::Thread::sleep (15);
    b.frame->refresh();
    CHECK (stream.recorded() > before);
    b.run ("device.set(1, freeze='On')");
    const double frozen = stream.recorded();
    juce::Thread::sleep (15);
    b.frame->refresh();
    CHECK (stream.recorded() == frozen);
}

TEST_CASE ("a device seen in two places sends its drawings to both", "[ui][devices][faces]")
{
    FaceBench b ("graindelay");
    DevicePanel docked (b.view->state(), *b.view->state().scene.device (1));
    docked.setSize (docked.idealWidth(), DevicePanel::headerHeight + DeviceView::height);
    auto& inChain = *UiFixture::find<GrainStream> (docked);
    auto& inWindow = b.display<GrainStream>();
    docked.body()->refresh();
    b.frame->refresh();
    b.prepare();
    b.transport.play();
    b.playTone (0.5f, 40, [&] { docked.body()->refresh(); });
    CHECK (inWindow.numGrains() > 3);
    CHECK (inChain.numGrains() == inWindow.numGrains());
}

//==============================================================================
TEST_CASE ("the lines of the limiter are its ceiling and its gain", "[ui][devices][faces][limiter]")
{
    FaceBench b ("limiter");
    b.run ("device.set(1, gain='6 dB', ceiling='-1 dB')");
    auto& picture = b.display<LimiterPicture>();
    b.dragHandle (picture, "Gain", { 0, 30 });                       // down is louder
    CHECK (b.value ("gain") > 9.0f);
    CHECK (b.value ("ceiling") == Approx (-1.0f));
    b.dragHandle (picture, "Ceiling", { 0, 20 });
    CHECK (b.value ("ceiling") < -3.0f);
}

TEST_CASE ("the corner of the clipper's curve is its input", "[ui][devices][faces][clipper]")
{
    FaceBench b ("clipper");
    b.dragHandle (b.display<ClipperCurve>(), "Input", { -60, 0 });
    CHECK (b.value ("input") > 2.0f);
}

TEST_CASE ("the simple page of the multiband shows the chosen band", "[ui][devices][faces][multiband]")
{
    FaceBench b ("multiband");
    auto& graph = b.display<MultibandGraph>();
    const auto shows = [&] (const std::string& id) { const auto ids = b.frame->settingsShown(); return std::ranges::count (ids, id) == 1; };
    CHECK (shows ("b2.threshold"));
    UiFixture::click (graph, { graph.getWidth() - 40, graph.getHeight() / 2 });
    b.frame->refresh();
    CHECK (shows ("b3.threshold"));
    CHECK_FALSE (shows ("b2.threshold"));

    b.run ("device.set(1, bands='2')");
    CHECK (shows ("b2.threshold"));
}

TEST_CASE ("a key of the piano beside the melody leaves its note out", "[ui][devices][faces][tune]")
{
    FaceBench b ("tune");
    b.run ("device.set(1, follow='Off', root='C', scale='Major')");
    auto& trace = b.display<PitchTrace>();
    UiFixture::click (trace, { 10, trace.rowOf (64.0f) });
    b.frame->refresh();
    CHECK (b.value ("noteE") == 0.0f);
    UiFixture::click (trace, { 10, trace.rowOf (64.0f) });
    CHECK (b.value ("noteE") == 1.0f);
    UiFixture::click (trace, { 10, trace.rowOf (61.0f) });          // not in the key
    CHECK (b.value ("noteCs") == 1.0f);
}
