#include "FaceBench.h"
#include "InstrumentShots.h"
#include "devices/SampleLoader.h"
#include "devices/TableFile.h"
#include "dsp/synth/TableSource.h"
#include "sampled/Packs.h"
#include "ui/devices/faces/Bass808Face.h"
#include "ui/devices/faces/DrumFace.h"
#include "ui/devices/faces/InstrumentFace.h"
#include "ui/devices/faces/SamplerFace.h"
#include <catch2/catch_approx.hpp>

/** The faces of the 808, the drum synth, the sampler and the recorded instrument. */
using namespace daw;
using namespace daw::ui;
using Catch::Approx;
using test::FaceBench;
using test::UiFixture;

TEST_CASE ("length and punch of the 808 are dragged in the drawing of a note", "[ui][devices][faces][bass808]")
{
    FaceBench b ("bass808");
    b.run ("device.set(d1, 'decay=1000 ms; hold=0 ms; punch=20; punchTime=20 ms; drop=6; dropTime=300 ms')");
    auto& hit = b.display<BassHit>();
    const auto revision = b.session.revision();

    const int at = juce::roundToInt (hit.xOf (1.0));
    const int by = juce::roundToInt (hit.xOf (0.5)) - at;
    UiFixture::drag (hit, { at, hit.getHeight() / 2 }, { at + by, hit.getHeight() / 2 });
    b.frame->refresh();
    CHECK (b.value ("decay") == Approx (500).epsilon (0.03));
    CHECK (b.session.revision() == revision + 1);

    b.dragHandle (hit, "Punch", { 0, 30 });
    CHECK (b.value ("punch") < 17.0f);
    CHECK (b.value ("drop") == Approx (6));
    b.dragHandle (hit, "Punch time", { 30, 0 });
    CHECK (b.value ("punchTime") > 25.0f);
    b.dragHandle (hit, "Drop", { 0, -20 });
    CHECK (b.value ("drop") > 8.0f);
}

TEST_CASE ("the time in the drawing of an 808 goes both ways", "[ui][devices][faces][bass808]")
{
    FaceBench b ("bass808");
    auto& hit = b.display<BassHit>();
    for (double seconds : { 0.001, 0.02, 0.3, 1.5 }) CHECK (hit.timeAt (hit.xOf (seconds)) == Approx (seconds).epsilon (0.01));
    CHECK (hit.xOf (0.05) > 0.1f * (float) hit.getWidth());             // the start has the most room
}

//==============================================================================
TEST_CASE ("the picture of a drum shows what its three knobs do", "[ui][devices][faces][drum]")
{
    FaceBench b ("drum");
    b.run ("device.set(d1, 'model=Snare; snap=50; body=50; noise=50')");
    auto& hit = b.display<DrumHit>();
    for (auto [id, layer] : { std::pair ("snap", DrumHit::snap), std::pair ("body", DrumHit::body), std::pair ("noise", DrumHit::noise) })
    {
        INFO (id);
        CHECK (hit.peakOf (layer) > 0.02f);
        b.run ("d1." + std::string (id) + " = 0");
        CHECK (hit.peakOf (layer) < 0.02f);
        REQUIRE (b.session.undo());
        b.frame->refresh();
    }
}

TEST_CASE ("the pad of a drum is hit harder toward its middle", "[ui][devices][faces][drum]")
{
    FaceBench b ("drum");
    auto& pad = b.display<HitPad>();
    const auto middle = pad.getLocalBounds().toFloat().getCentre();
    CHECK (pad.velocityAt (middle) == 127);
    CHECK (pad.velocityAt (middle.translated (30.0f, 0.0f)) < 110);
    CHECK (pad.velocityAt (middle.translated (30.0f, 0.0f)) > pad.velocityAt (middle.translated (50.0f, 0.0f)));
    CHECK (pad.velocityAt ({ 1.0f, 1.0f }) == 0);
}

TEST_CASE ("a drum is chosen by its picture", "[ui][devices][faces][drum]")
{
    FaceBench b ("drum");
    auto* models = UiFixture::find<ChoiceGrid> (*b.frame);
    REQUIRE (models != nullptr);
    for (int i = 8; i >= 0; --i)
    {
        UiFixture::click (*models, models->areaOf (i).getCentre());
        CHECK (juce::roundToInt (b.value ("model")) == i);
    }
}

//==============================================================================
TEST_CASE ("the three ways to play a sample are combinations of settings", "[ui][devices][faces][sampler]")
{
    FaceBench b ("sampler");
    auto* ways = UiFixture::find<PlayTiles> (*b.frame);
    REQUIRE (ways != nullptr);
    CHECK (ways->current() == PlayTiles::oneShot);

    const auto revision = b.session.revision();
    UiFixture::click (*ways, ways->areaOf (PlayTiles::loop).getCentre());
    b.frame->refresh();
    CHECK (ways->current() == PlayTiles::loop);
    CHECK (b.value ("mode") == 1.0f);
    CHECK (b.value ("loopMode") == 1.0f);
    CHECK (b.session.revision() == revision + 1);

    UiFixture::click (*ways, ways->areaOf (PlayTiles::keys).getCentre());
    b.frame->refresh();
    CHECK (ways->current() == PlayTiles::keys);
    CHECK (b.value ("loopMode") == 0.0f);

    b.run ("d1.mode = 'Toggle'");
    CHECK (ways->current() == -1);
}

TEST_CASE ("start and loop of a sample are dragged in its drawing", "[ui][devices][faces][sampler]")
{
    const juce::TemporaryFile file (".wav");
    REQUIRE (devices::writeTableFile (*dsp::tableFromFormula ("partials 7: 1/h^(1+x)").table, file.getFile()));
    FaceBench b ("sampler");
    auto& face = dynamic_cast<SamplerFace&> (b.face());
    CHECK_FALSE (face.findRootButton().isEnabled());
    CHECK (face.wave().isInterestedInFileDrag ({ file.getFile().getFullPathName() }));
    face.wave().filesDropped ({ file.getFile().getFullPathName() }, 5, 5);
    devices::waitForSamples (b.session.project().edit());
    b.run ("device.set(d1, 'loopMode=Forward; loopStart=30; loopEnd=70')");
    CHECK (face.findRootButton().isEnabled());
    CHECK (face.wave().facts().contains ("mono"));

    const int tenth = face.wave().getWidth() / 10;
    b.dragHandle (face.wave(), "Start", { tenth, 0 });
    CHECK (b.value ("start") == Approx (10).margin (1));
    b.dragHandle (face.wave(), "Loop start", { tenth, 0 });
    CHECK (b.value ("loopStart") == Approx (40).margin (1));
    b.dragHandle (face.wave(), "Loop end", { -tenth, 0 });
    CHECK (b.value ("loopEnd") == Approx (60).margin (1));
}

//==============================================================================
TEST_CASE ("a recorded instrument is drawn as its family", "[ui][devices][faces][instrument]")
{
    using Family = StageDisplay::Family;
    CHECK (StageDisplay::familyOf ("keys") == Family::piano);
    CHECK (StageDisplay::familyOf ("guitar") == Family::guitar);
    CHECK (StageDisplay::familyOf ("bass") == Family::bass);
    CHECK (StageDisplay::familyOf ("strings") == Family::bowed);
    CHECK (StageDisplay::familyOf ("winds") == Family::other);
}

TEST_CASE ("the controls that a recorded sound doesn't have are gray", "[ui][devices][faces][instrument]")
{
    FaceBench b ("instrument");
    b.frame->setPage (Page::full);
    b.frame->refresh();
    int seen = 0;
    for (auto* child : b.face().getChildren())
        if (auto* knob = dynamic_cast<ParameterKnob*> (child); knob != nullptr && knob->isVisible() && knob->id.size() == 2 && knob->id[0] == 'c')
        {
            CHECK_FALSE (knob->isEnabled());
            ++seen;
        }
    CHECK (seen == 8);
}

TEST_CASE ("the strings of a recorded guitar light up where they are played", "[ui][devices][faces][instrument]")
{
    const juce::TemporaryFile packs ("packs");
    const auto folder = packs.getFile().getChildFile ("mine");
    REQUIRE (folder.createDirectory());
    REQUIRE (devices::writeTableFile (*dsp::tableFromFormula ("partials 7: 1/h^(1+x)").table, folder.getChildFile ("a.wav")));
    REQUIRE (folder.getChildFile ("Guitar.sfz").replaceWithText ("<region> sample=a.wav lokey=40 hikey=88 pitch_keycenter=60\n"));
    REQUIRE (folder.getChildFile ("pack.json").replaceWithText (R"({ "name": "Mine", "version": "1", "sounds": [ { "name": "Guitar", "file": "Guitar.sfz", "category": "guitar" } ] })"));
    const auto before = sampled::packFolder();
    sampled::setPackFolder (packs.getFile().getFullPathName().toStdString());

    {
        FaceBench b ("instrument");
        b.run ("d1.sound = 'mine/Guitar'");
        devices::waitForSamples (b.session.project().edit());
        b.frame->refresh();
        auto& stage = b.display<StageDisplay>();
        CHECK (dynamic_cast<InstrumentFace&> (b.face()).sounds().keyRange() == "E2 to E6");
        CHECK (stage.litStrings().empty());

        test::playNotes (b.device(), { 40, 57 });                       // the open lowest string, and the third from above at a fret
        b.frame->refresh();
        juce::Thread::sleep (20);
        b.frame->refresh();
        REQUIRE (stage.litStrings().size() == 2);
        CHECK (stage.litStrings()[0].string == 0);
        CHECK (stage.litStrings()[0].from == 0.0f);
        CHECK (stage.litStrings()[1].string == 3);
        CHECK (stage.litStrings()[1].from > 0.1f);
    }

    sampled::setPackFolder (before);
    packs.getFile().deleteRecursively();
}
