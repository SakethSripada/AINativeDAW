#include "FaceBench.h"
#include "dsp/devices/convolution/ConvolutionDevice.h"
#include "ui/devices/displays/AmpRig.h"
#include "ui/devices/displays/DeesserCurve.h"
#include "ui/devices/displays/CharacterCurve.h"
#include "ui/devices/displays/GrainStream.h"
#include "ui/devices/displays/LevelTrail.h"
#include "ui/devices/displays/NeedleMeter.h"
#include "ui/devices/displays/ResonancePicture.h"
#include "ui/devices/displays/ResponsePicture.h"
#include "ui/devices/displays/Ring.h"
#include "ui/devices/displays/StepRows.h"
#include "ui/devices/displays/TapeMachine.h"
#include "ui/devices/displays/TapeTone.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <set>
#include <string>

using namespace daw;
using namespace daw::ui;
using daw::test::FaceBench;
using daw::test::UiFixture;
using Catch::Approx;

namespace
{
constexpr const char* effects[] { "convolution", "tape", "character", "amp", "resonance", "steps", "graindelay", "deesser" };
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

    // Once the sound is over, for as long as the response is, nothing is left of it.
    b.transport.stop();
    const auto end = juce::Time::getMillisecondCounter() + 20000;
    while (picture.isLit() && juce::Time::getMillisecondCounter() < end) { juce::Thread::sleep (20); b.frame->refresh(); }
    CHECK_FALSE (picture.isLit());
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
    b.run ("device.set(d1, 'threshold=-40 dB; ratio=10')");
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

    b.run ("device.set(d1, 'cabinet=Off')");
    CHECK_FALSE (b.handle (rig, "Microphone").has_value());
}

//==============================================================================
TEST_CASE ("resonances that stick out show as cuts", "[ui][devices][faces][resonance]")
{
    FaceBench b ("resonance");
    b.run ("device.set(d1, 'depth=100 %; tolerance=0 dB')");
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
    b.run ("device.set(d1, 'freeze=On')");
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

TEST_CASE ("the spectral de-esser shows the tones that it takes out", "[ui][devices][faces][deesser]")
{
    FaceBench b ("deesser");
    b.run ("device.set(d1, 'mode=Spectral; threshold=-24 dB; range=12 dB; low=4 kHz')");
    auto& curve = b.display<DeesserCurve>();
    CHECK (curve.mostOfTones() == 0.0f);
    b.prepare();
    b.transport.play();
    b.playTone (0.5f, 100, {}, 0.9f);                                // almost 7 kHz
    CHECK (curve.mostOfTones() > 2.0f);
}

TEST_CASE ("a history keeps its newest part when its size changes", "[ui][devices][faces]")
{
    std::vector<int> ring { 4, 5, 1, 2, 3 };
    std::size_t next = 2;                                           // the oldest is 1
    keepNewest (ring, next, 3);
    CHECK (ring == std::vector<int> { 3, 4, 5 });
    keepNewest (ring, next, 5);
    CHECK (ring == std::vector<int> { 0, 0, 3, 4, 5 });
    CHECK (next == 0);
}

TEST_CASE ("a level is found again by how long ago it was, whatever the rate of frames", "[ui][devices][faces]")
{
    for (const double rate : { 30.0, 60.0, 144.0 })
    {
        INFO (rate);
        LevelTrail trail;
        for (int i = 0; i < (int) (12.0 * rate); ++i) { const double now = 100.0 + i / rate; trail.add (now, now < 102.0 ? 0.8f : 0.1f); }
        CHECK (trail.at (9.5) == 0.1f);
        CHECK (trail.at (10.5) == 0.8f);
        CHECK (trail.at (1000.0) == 0.0f);
    }
}

//==============================================================================
TEST_CASE ("a drag moves only what it is dragged along, also where a handle is held off an edge", "[ui][devices][faces]")
{
    FaceBench b ("graindelay");
    b.run ("device.set(d1, 'sync=Off; time=400ms; pitchSpread=0; scatter=60ms')");
    auto& stream = b.display<GrainStream>();
    b.dragHandle (stream, "Scatter and spread of pitch", { 60, 0 });
    CHECK (b.value ("pitchSpread") == Approx (0.0f).margin (0.01));
    CHECK (b.value ("scatter") > 80.0f);
    const float scatter = b.value ("scatter");
    b.dragHandle (stream, "Scatter and spread of pitch", { 0, 30 });
    CHECK (b.value ("scatter") == Approx (scatter).margin (0.5));
    CHECK (b.value ("pitchSpread") > 1.0f);
    b.dragHandle (stream, "Time and pitch", { 0, -30 });
    CHECK (b.value ("time") == Approx (400.0f).margin (0.5));
    CHECK (b.value ("pitch") > 1.0f);

    // Off its edge by a few pixels, and no farther than that.
    FaceBench t ("tape");
    t.frame->setPage (Page::full);
    auto& tone = t.display<TapeTone>();
    const FrequencyAxis axis { (float) tone.getWidth() };
    t.dragHandle (tone, "High cut", { -30, 0 });
    CHECK (t.value ("highCut") == Approx (axis.frequencyAt ((float) tone.getWidth() - 30.0f)).epsilon (0.02));

    FaceBench c ("convolution");
    auto& picture = c.display<ResponsePicture>();
    c.dragHandle (picture, "Predelay", { 40, 0 });
    const float first = c.value ("predelay");
    c.run ("d1.predelay = 0ms");
    c.dragHandle (picture, "Predelay", { 80, 0 });
    CHECK (c.value ("predelay") == Approx (2.0f * first).epsilon (0.05));
}

TEST_CASE ("the edges of what a device works on follow the pointer", "[ui][devices][faces]")
{
    FaceBench r ("resonance");
    auto& picture = r.display<ResonancePicture>();
    const FrequencyAxis axis { (float) picture.getWidth() };
    r.dragHandle (picture, "From", { 100, 0 });
    CHECK (r.value ("lowEdge") == Approx (axis.frequencyAt (axis.xOf (120.0) + 100.0f)).epsilon (0.02));
    r.dragHandle (picture, "Focus", { 0, -40 });
    CHECK (r.value ("focus") > 20.0f);
    CHECK (r.value ("focusFreq") == Approx (3500.0f).epsilon (0.01));

    FaceBench d ("deesser");
    auto& curve = d.display<DeesserCurve>();
    d.dragHandle (curve, "Threshold", { 0, 30 });
    CHECK (d.value ("threshold") < -13.0f);
    d.dragHandle (curve, "Range", { 0, 30 });
    CHECK (d.value ("range") > 9.0f);

    FaceBench c ("character");
    c.frame->setPage (Page::full);
    c.dragHandle (c.display<CharacterCurve>(), "Threshold", { -30, 0 });
    CHECK (c.value ("threshold") < -25.0f);
}

TEST_CASE ("every semitone can be drawn, and Shift draws finely", "[ui][devices][faces][steps]")
{
    FaceBench b ("steps");
    auto& rows = b.display<StepRows>();
    const auto pitchOf = [&] { return b.device().builtIn()->dataText (3); };
    std::set<std::string> drawn;
    const auto cell = rows.cell (3, 0);
    for (int y = cell.getCentreY() - 5; y <= cell.getCentreY() + 5; ++y)
    {
        UiFixture::click (rows, { cell.getCentreX(), y });
        b.frame->refresh();
        const auto text = pitchOf();
        drawn.insert (text.substr (0, text.find (' ')));
    }
    CHECK (drawn.contains ("1"));
    CHECK (drawn.contains ("-1"));

    const auto volumeOf = [&] { const auto text = b.device().builtIn()->dataText (0); return std::stoi (text.substr (0, text.find (' '))); };
    const auto volume = rows.cell (0, 0);
    const juce::Point<int> from { volume.getCentreX(), volume.getCentreY() };
    UiFixture::click (rows, from);
    const int start = volumeOf();
    UiFixture::drag (rows, from, from.translated (0, 10), juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
    CHECK (volumeOf() < start);
    CHECK (volumeOf() > start - 8);
}

TEST_CASE ("a tape whose song stands still doesn't draw its motor", "[ui][devices][faces][tape]")
{
    FaceBench b ("tape");
    b.run ("device.set(d1, 'wow=100; flutter=100')");
    auto& machine = b.display<TapeMachine>();
    b.frame->refresh();
    const auto strip = machine.getLocalBounds().withTrimmedRight (64).removeFromBottom (62);
    const auto before = machine.createComponentSnapshot (strip);
    b.prepare();
    b.playTone (0.0f, 200);
    const auto after = machine.createComponentSnapshot (strip);
    bool isSame = true;
    for (int x = 0; x < before.getWidth(); ++x) for (int y = 0; y < before.getHeight(); ++y) isSame = isSame && before.getPixelAt (x, y) == after.getPixelAt (x, y);
    CHECK (isSame);
}

TEST_CASE ("a drawing goes on after undo has put another device in its place", "[ui][devices][faces]")
{
    FaceBench b ("graindelay");
    auto& stream = b.display<GrainStream>();
    b.frame->refresh();
    REQUIRE (b.session.run ("device.delete(d1)", {}));
    b.frame->refresh();
    REQUIRE (b.session.undo());
    b.frame->refresh();
    b.prepare();
    b.transport.play();
    b.playTone (0.5f, 40);
    CHECK (stream.numGrains() > 3);
}
