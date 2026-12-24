#include "UiFixture.h"
#include "ui/theme/DeviceLook.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;
using Catch::Approx;

namespace
{
struct Mix : UiFixture
{
    Mix() : UiFixture (R"(a = track.add('Drums')
b = track.add('Bass')
c = track.add('Room')
g = track.group('Beat', [a, b])
device.add(a, 'eq')
device.add(a, 'compressor')
device.add(b, 'saturator')
b.vol = -6)")
    {
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->views().open (View::mixer);
    }

    MixerView& mixer()                      { return dynamic_cast<MixerView&> (*view->views().pane (View::mixer)); }
    MixerStrip& strip (int channel)         { return *mixer().strip (channel); }
    Scene& scene()                          { return view->state().scene; }
    double level (int track)                { return scene().track (track)->volume; }

    std::vector<int> chain (int track)
    {
        std::vector<int> numbers;
        for (auto& d : scene().devicesOn (track)) numbers.push_back (d.number);
        return numbers;
    }

    juce::Point<int> slot (int channel, int row)    { return strip (channel).layout().slot (row).getCentre(); }
    juce::Point<int> send (int channel, int row)    { return strip (channel).layout().send (row).getCentre(); }

    juce::Point<int> mute (int channel)
    {
        return strip (channel).layout().toggles.getCentre();        // between record and solo
    }

    static constexpr int left = juce::ModifierKeys::leftButtonModifier;
};
}

TEST_CASE_METHOD (Mix, "a fader moves its track as one undo step", "[ui][mixer]")
{
    auto& fader = *find<Fader> (strip (1));
    const auto from = juce::Point<int> (fader.getWidth() / 2, fader.getHeight() / 2);
    const auto revision = session.revision();

    drag (fader, from, from.translated (0, 40));
    CHECK (level (1) < -3.0);
    CHECK (level (2) == Approx (-6.0));
    CHECK (session.revision() == revision + 1);

    REQUIRE (session.undo());
    CHECK (level (1) == Approx (0.0).margin (0.001));
}

TEST_CASE_METHOD (Mix, "selected faders move by the same amount", "[ui][mixer]")
{
    view->state().selection.setTracks ({ 1, 2 }, 1);
    auto& fader = *find<Fader> (strip (1));
    drag (fader, { 10, 60 }, { 10, 100 });
    CHECK (level (1) < -1.0);
    CHECK (level (2) == Approx (level (1) - 6.0).margin (0.06));
    REQUIRE (session.undo());
    CHECK (level (2) == Approx (-6.0));
}

TEST_CASE_METHOD (Mix, "an abandoned fader drag changes nothing", "[ui][mixer][gesture]")
{
    const auto revision = session.revision();
    drag (*find<Fader> (strip (1)), { 10, 60 }, { 10, 100 }, left, false);
    CHECK (level (1) < -1.0);
    CHECK (view->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK (level (1) == Approx (0.0).margin (0.001));
    CHECK (session.revision() == revision);
}

TEST_CASE_METHOD (Mix, "mute on a strip mutes the track, and clicking a strip selects it everywhere", "[ui][mixer]")
{
    click (strip (2), mute (2));
    CHECK (scene().track (2)->mute);
    click (strip (2), mute (2));
    CHECK_FALSE (scene().track (2)->mute);

    click (strip (3), strip (3).layout().name.getCentre());
    CHECK (view->state().selection.track() == 3);
}

TEST_CASE_METHOD (Mix, "slots are reordered, copied and moved between strips by dragging", "[ui][mixer]")
{
    const auto before = chain (1);
    REQUIRE (before.size() == 2);
    drag (strip (1), slot (1, 0), slot (1, 1).translated (0, 8));
    CHECK (chain (1) == std::vector<int> { before[1], before[0] });

    drag (strip (1), slot (1, 0), strip (1).getLocalPoint (&strip (3), slot (3, 0)));
    CHECK (chain (1) == std::vector<int> { before[0] });
    CHECK (chain (3) == std::vector<int> { before[1] });

    drag (strip (3), slot (3, 0), strip (3).getLocalPoint (&strip (2), slot (2, 0)), left | juce::ModifierKeys::altModifier);
    CHECK (chain (3).size() == 1);
    CHECK (chain (2).size() == 2);
}

TEST_CASE_METHOD (Mix, "dragging in a send row makes the send and sets its level", "[ui][mixer][sends]")
{
    view->views().maximize (View::mixer, true);        // a low mixer leaves the sends out
    REQUIRE (session.run ("send.add(t1, to=t3, level=-12)", {}));
    REQUIRE (scene().track (1)->sends.size() == 1);
    const auto revision = session.revision();

    // The other strips show a row for the track that now receives.
    drag (strip (2), send (2, 0), send (2, 0).translated (20, 0));
    REQUIRE (scene().track (2)->sends.size() == 1);
    CHECK (scene().track (2)->sends[0].to == 3);
    CHECK (session.revision() == revision + 1);

    const double before = scene().track (1)->sends[0].level;
    drag (strip (1), send (1, 0), send (1, 0).translated (-20, 0));
    CHECK (scene().track (1)->sends[0].level < before);

    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (scene().track (2)->sends.empty());
}

TEST_CASE_METHOD (Mix, "inserts show the hue of their device, and its sign where a strip has the room", "[ui][mixer]")
{
    REQUIRE (session.run ("device.add(master, 'limiter')", {}));

    // How far to the right the color of the device before its name reaches, 0 if there is none.
    const auto reach = [&] (int channel, const char* device)
    {
        auto& s = strip (channel);
        const auto slot = s.layout().slot (0);
        const auto hue = DeviceLook::of (device).accent;
        juce::Image picture (juce::Image::ARGB, s.getWidth(), s.getHeight(), true, juce::SoftwareImageType());
        juce::Graphics g (picture);
        s.paintEntireComponent (g, true);
        int right = 0;
        for (int y = slot.getY(); y < slot.getBottom(); ++y)
            for (int x = slot.getX(); x < slot.getX() + 18; ++x)
            {
                const auto c = picture.getPixelAt (x, y);
                if (std::abs (c.getHue() - hue.getHue()) < 0.03f && c.getSaturation() > 0.6f * hue.getSaturation() && c.getBrightness() > 0.5f * hue.getBrightness()) right = juce::jmax (right, x + 1 - slot.getX());
            }
        return right;
    };

    view->state().selectTrack (3);
    CHECK (reach (masterChannel, "limiter") > 8);
    CHECK (reach (1, "eq") > 0);
    CHECK (reach (1, "eq") <= 4);           // a line, because the name needs the rest
    for (auto* s : { &strip (1), &strip (2) }) { s->setSize ((int) StripWidth::wide, s->getHeight()); s->setWidthMode (StripWidth::wide); }
    CHECK (reach (1, "eq") > 8);
    CHECK (reach (2, "saturator") > 8);
}

TEST_CASE ("the mixer copes with no tracks and with very little room", "[ui][mixer]")
{
    UiFixture empty;
    empty.view->setSize (1100, 700);
    empty.view->views().open (View::mixer);
    auto& mixer = dynamic_cast<MixerView&> (*empty.view->views().pane (View::mixer));
    CHECK (mixer.strip (masterChannel) != nullptr);
    CHECK (mixer.strip (1) == nullptr);

    for (int height : { 40, 120, 200, 300, 600 })
        for (auto width : { StripWidth::narrow, StripWidth::normal, StripWidth::wide })
        {
            INFO (height);
            const StripLayout layout ({ 0, 0, (int) width, height }, width);
            CHECK (layout.fader.getHeight() > 0);
            CHECK (layout.slots.getHeight() >= layout.visibleSlots * StripLayout::slotStep);
            if (height >= 200) CHECK (layout.output.getBottom() <= height);

            // Names have as much room as a strip can give, and nothing leaves its plate.
            CHECK (layout.name.getWidth() >= (int) width - 10);
            for (auto row : { layout.color, layout.name, layout.slots, layout.sends, layout.pan, layout.toggles, layout.fader, layout.level, layout.peak, layout.output })
                if (! row.isEmpty()) CHECK ((row.getX() >= layout.plate.getX() && row.getRight() <= layout.plate.getRight()));
        }
}

TEST_CASE ("the master's loudness and true peak are those of the output", "[ui][mixer]")
{
    OutputLoudness meter;
    meter.prepare (48000.0);
    std::vector<float> tone (48000 * 4);
    for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * std::sin ((float) juce::MathConstants<double>::twoPi * (float) (i % 48) / 48.0f);

    for (std::size_t start = 0; start + 480 <= tone.size(); start += 480) meter.process (tone.data() + start, tone.data() + start, 480);
    CHECK (std::abs (meter.shortTerm() + 6.0f) < 0.3f);         // 1 kHz in both sides measures as its peak
    CHECK (std::abs (meter.integrated() + 6.0f) < 0.3f);
    CHECK (std::abs (meter.truePeak() + 6.0f) < 0.2f);

    const std::vector<float> silence (480);
    meter.restart();
    meter.process (silence.data(), silence.data(), 480);
    CHECK (meter.truePeak() < -60.0f);
}

TEST_CASE_METHOD (Mix, "effects from the library go between the slots of a strip, instruments to its track", "[ui][mixer][library]")
{
    const auto reverb = LibraryItem::of (*library::Catalog::get().find ("reverb"));
    const auto second = strip (1).layout().slot (1);
    const auto between = strip (1).dropAt ({ second.getCentreX(), second.getY() + 1 }, { reverb });
    REQUIRE (between);
    CHECK (between->hint == "Adds Reverb to Drums");
    REQUIRE (session.run (between->script.toStdString(), {}));
    CHECK (scene().devicesOn (1)[1].type == "reverb");
    CHECK (scene().devicesOn (1)[2].type == "compressor");

    const auto onFader = strip (1).dropAt ({ 20, strip (1).getHeight() - 60 }, { reverb });
    REQUIRE (onFader);
    REQUIRE (session.run (onFader->script.toStdString(), {}));
    CHECK (scene().devicesOn (1).back().type == "reverb");

    const auto synth = LibraryItem::of (*library::Catalog::get().find ("wavetable/Glass Bell"));
    const auto onMaster = strip (masterChannel).dropAt ({ 20, 100 }, { synth });
    REQUIRE (onMaster);
    CHECK (onMaster->script.isEmpty());
    const auto instrument = strip (2).dropAt ({ 20, 10 }, { synth });
    REQUIRE (instrument);
    REQUIRE (session.run (instrument->script.toStdString(), {}));
    CHECK (scene().devicesOn (2)[0].type == "wavetable");
}

TEST_CASE_METHOD (Mix, "the first switch of a strip gets its track ready to record", "[ui][mixer]")
{
    REQUIRE (session.run ("device.add(t1, 'drum')", {}));
    const auto toggles = strip (1).layout().toggles;
    const juce::Point<int> arm { toggles.getX() + 4, toggles.getCentreY() };
    const auto revision = session.revision();
    click (strip (1), arm);
    CHECK (view->state().recording.isArmed (1));
    CHECK (session.revision() == revision);             // not part of the song
    click (strip (1), arm);
    CHECK_FALSE (view->state().recording.isArmed (1));
}

TEST_CASE_METHOD (Mix, "a low strip shows nothing of its hidden sends", "[ui][mixer]")
{
    view->views().change ([] (auto& l) { l.group (View::mixer)->size = 290; });
    auto& low = strip (1);
    REQUIRE (low.layout().sends.isEmpty());
    REQUIRE (view->state().selection.track() != 1);

    const auto image = low.createComponentSnapshot (low.getLocalBounds());
    for (int y = 8; y < 26; ++y)
        for (int x = 2; x < 7; ++x)
            CHECK (image.getPixelAt (x, y) == image.getPixelAt (4, 24));       // left of the name there is only the plate
}

TEST_CASE_METHOD (Mix, "text fits if it does when condensed", "[ui][mixer]")
{
    const juce::String name { "Rhodes Dust" };
    const int whole = (int) std::ceil (textWidth (name, TextStyle::strong));
    CHECK (textFits (name, TextStyle::strong, whole));
    CHECK (textFits (name, TextStyle::strong, whole - 2));
    CHECK_FALSE (textFits (name, TextStyle::strong, whole / 2));
}
