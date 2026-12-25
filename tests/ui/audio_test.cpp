#include "EngineFixture.h"
#include "UiFixture.h"
#include "commands/AudioCommands.h"
#include "commands/Query.h"
#include "dsp/SyntheticSong.h"
#include "ui/audio/AudioView.h"
#include "ui/notes/NotesView.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;

namespace
{
constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat;

juce::File writeFile (const juce::File& folder, const juce::String& name, double seconds)
{
    // Silent in the first half, loud in the second.
    juce::AudioBuffer<float> audio (1, juce::roundToInt (seconds * 44100.0));
    for (int i = 0; i < audio.getNumSamples(); ++i) audio.setSample (0, i, i < audio.getNumSamples() / 2 ? 0.0f : (i / 20) % 2 == 0 ? 0.8f : -0.6f);
    const auto file = folder.getChildFile (name);
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    const auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (1).withBitsPerSample (24));
    REQUIRE (writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()));
    return file;
}

struct Folder
{
    juce::File path = juce::File::createTempFile ("audio");
    Folder()    { path.createDirectory(); }
    ~Folder()   { path.deleteRecursively(); }
};

/** Two tracks at 120 bpm. A clip of a two second file is in the second bar of the first. */
struct Song : Folder, test::UiFixture
{
    juce::File file = writeFile (path, "Break.wav", 2.0);

    Song()
    {
        REQUIRE (session.run ("song.tempo = 120; a = track.add('Loop'); b = track.add('Other'); audio.add(a, '" + file.getFullPathName().toStdString() + "', at=2)", {}));
        view->setSize (1600, 1000);
        view->song().viewState().axis = { 96.0, 0.0 };       // a beat is 40 pixels
        view->song().viewState().heights = { { 1, 60 }, { 2, 60 } };
        view->song().viewState().grid = beat;
        view->song().refresh();
    }

    ArrangementCanvas& canvas()                 { return view->song().timeline(); }
    const ClipItem& clip (int n = 1)            { const auto* c = view->state().scene.clip (n); REQUIRE (c != nullptr); return *c; }
    int x (Ticks t)                             { return juce::roundToInt (view->song().viewState().axis.toX (t)); }
    juce::Point<int> body (Ticks t, int track = 1)      { return { x (t), canvas().layout.rowOf (track)->y + 35 }; }
};
}

TEST_CASE ("a waveform has the levels of the file at every zoom", "[ui][audio]")
{
    Folder folder;
    const auto waveform = Waveform::read (writeFile (folder.path, "a.wav", 4.0));
    REQUIRE (waveform != nullptr);
    CHECK (waveform->seconds() == Approx (4.0));

    for (double width : { 0.002, 0.02, 0.2, 1.0 })
    {
        const auto quiet = waveform->between (0.5, 0.5 + width), loud = waveform->between (2.5, 2.5 + width);
        CHECK ((int) quiet.high == 0);
        CHECK ((int) quiet.low == 0);
        CHECK ((int) loud.high == 102);
        CHECK ((int) loud.low == -76);
    }

    CHECK (Waveform::read (folder.path.getChildFile ("none.wav")) == nullptr);
    CHECK (Waveform::read (folder.path.getChildFile ("a.wav"), [] { return true; }) == nullptr);
}

TEST_CASE ("waveforms load in the background and missing files are known", "[ui][audio]")
{
    Folder folder;
    Waveforms waveforms;
    const auto file = writeFile (folder.path, "a.wav", 1.0), none = folder.path.getChildFile ("none.wav");
    CHECK (waveforms.get (file).state == Waveforms::State::loading);
    CHECK (waveforms.get (none).state == Waveforms::State::loading);
    waveforms.waitUntilLoaded();
    CHECK (waveforms.get (file).state == Waveforms::State::ready);
    CHECK (waveforms.get (none).state == Waveforms::State::unreadable);
}

TEST_CASE_METHOD (Song, "audio clips are dragged like note clips, and to other tracks", "[ui][audio][gesture]")
{
    CHECK (clip().start == bar);
    drag (canvas(), body (bar + beat), body (2 * bar + beat));
    CHECK (clip().start == 2 * bar);

    const auto revision = session.revision();
    drag (canvas(), body (2 * bar + beat), body (2 * bar + beat, 2));
    CHECK (clip().owner == 2);
    CHECK (clip().start == 2 * bar);
    CHECK (session.revision() == revision + 1);
    REQUIRE (session.undo());
    CHECK (clip().owner == 1);

    drag (canvas(), body (2 * bar + beat), body (3 * bar + beat), juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
    CHECK (view->state().scene.clipList().size() == 2);
}

TEST_CASE_METHOD (Song, "a wave is as high as it is loud, on every kind of screen", "[ui][audio][paint]")
{
    canvas().clipPainter().waveforms.get (clip().audio->file);
    canvas().clipPainter().waveforms.waitUntilLoaded();

    const auto heightAt = [&] (float scale, juce::Point<int> p)
    {
        juce::Image image (juce::Image::RGB, juce::roundToInt ((float) canvas().getWidth() * scale), juce::roundToInt ((float) canvas().getHeight() * scale), true, juce::SoftwareImageType());
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (scale));
        canvas().paint (g);
        const auto body = TrackColors::of (view->state().scene.track (1)->color).body;
        const auto* row = canvas().layout.rowOf (1);
        int count = 0;
        for (int y = juce::roundToInt ((float) (row->y + 2 + clipBandHeight + 3) * scale); y < juce::roundToInt ((float) (row->bottom() - 6) * scale); ++y)
            if (image.getPixelAt (juce::roundToInt ((float) p.x * scale), y) != body) ++count;
        return (float) count / scale;
    };

    const auto place = body (bar + 3 * beat);          // in the loud half
    const auto content = (float) (canvas().layout.rowOf (1)->height - 2 - 3 - clipBandHeight - 6);

    for (const float scale : { 1.0f, 1.5f, 2.0f })
    {
        INFO ("scale " << scale);
        REQUIRE (session.run ("c1.gain = 0", {}));
        const float loud = heightAt (scale, place);
        CHECK (loud > 2.0f);
        CHECK (loud <= content + 1.0f);
        REQUIRE (session.run ("c1.gain = -12", {}));
        CHECK (heightAt (scale, place) < loud * 0.6f);
    }
}

TEST_CASE_METHOD (Song, "edges, fades and gain are dragged on the clip", "[ui][audio][gesture]")
{
    const int top = canvas().layout.rowOf (1)->y;
    drag (canvas(), body (bar).translated (2, 0), body (bar).translated (42, 0));
    CHECK (clip().start == bar + beat);
    CHECK (clip().audio->offset == Approx (0.5));
    drag (canvas(), body (2 * bar).translated (-2, 0), body (2 * bar).translated (400, 0));
    CHECK (clip().end() == 2 * bar);                    // there is no more in the file

    // The fade handle starts in the corner and then follows the end of the fade.
    const juce::Point<int> corner { x (bar + beat) + 11, top + 6 };
    drag (canvas(), corner, corner.translated (40, 0));
    CHECK (clip().audio->fadeIn == Approx ((double) beat).margin (10));
    const juce::Point<int> moved { x (bar + 2 * beat), top + 6 };
    drag (canvas(), moved, moved.translated (-200, 0));
    CHECK (clip().audio->fadeIn == 0);

    const juce::Point<int> edge { x (bar + 2 * beat) + 20, top + 2 };
    drag (canvas(), edge, edge.translated (0, 30));
    CHECK (clip().audio->gain == Approx (juce::Decibels::decibelsToGain (-6.0f)).margin (0.01));
}

TEST_CASE_METHOD (Song, "copied audio clips keep their settings when pasted", "[ui][audio]")
{
    REQUIRE (session.run ("clip.trim(c1, start=2.2); c1.gain = -3dB; c1.pitch = 5; c1.reverse = on; c1.name = \"It's mine\"", {}));
    const auto before = clip();
    view->state().selection.selectClip (1, 1, 0);
    CHECK_FALSE (view->song().canPerform (Action::makeUnique));
    view->song().performAction (Action::copy);
    transport.setPosition (5 * bar);
    view->song().performAction (Action::paste);
    REQUIRE (view->state().scene.clipList().size() == 2);
    const auto& copy = clip (view->state().selection.clips().at (0));
    CHECK (copy.start == 5 * bar);
    CHECK (copy.length == before.length);
    CHECK (copy.audio->offset == Approx (before.audio->offset));
    CHECK (copy.audio->gain == Approx (before.audio->gain));
    CHECK (copy.audio->reversed);
    CHECK (copy.audio->name == "It's mine");
}

TEST_CASE_METHOD (Song, "a pasted audio clip has every setting of the copied one", "[ui][audio]")
{
    REQUIRE (session.run ("c1.warp = '0.1s=1 0.6s=2 1.2s=3'; c1.follow = on; c1.stretch = drums; c1.loop = on; c1.loopFrom = 0.2s; c1.loopTo = 1.5s; "
                          "c1.fadeIn = 100ms; c1.fadeOut = 200ms; c1.fadeInCurve = round; c1.fadeOutCurve = hollow; c1.len = 3bar", {}));
    REQUIRE (session.run ("b = audio.add(t1, '" + file.getFullPathName().toStdString() + "', at=9); b.warp = '0.1s=1 0.6s=2'; b.follow = off; b.keepPitch = off; b.speed = 150%", {}));

    for (int original : { 1, 2 })
    {
        view->state().selection.selectClip (original, 1, 0);
        view->song().performAction (Action::copy);
        transport.setPosition (20 * bar);
        view->song().performAction (Action::paste);
        const int copy = view->state().selection.clips().at (0);
        REQUIRE (copy != original);

        for (auto& property : commands::audioClipProperties())
        {
            INFO (original << " " << property.name);
            CHECK (property.get (session.project(), { Kind::clip, copy }) == property.get (session.project(), { Kind::clip, original }));
        }

        CHECK (clip (copy).length == clip (original).length);
        REQUIRE (session.undo());
    }
}

TEST_CASE_METHOD (Song, "keys zoom the audio editor and Escape takes its drag back", "[ui][audio]")
{
    view->views().open (View::notes);
    canvas().mouseDoubleClick (event (canvas(), body (bar + beat), body (bar + beat), juce::ModifierKeys::leftButtonModifier, 2));
    click (canvas(), body (bar + beat));
    auto& notes = dynamic_cast<NotesView&> (*view->views().pane (View::notes));
    auto& audio = notes.audioView();
    REQUIRE (audio.isVisible());
    CHECK_FALSE (notes.canPerform (Action::foldToScale));

    const double before = audio.viewState().axis.ticksPerPixel;
    notes.performAction (Action::zoomIn);
    for (int i = 0; i < 30; ++i) frame();
    CHECK (audio.viewState().axis.ticksPerPixel < before);
    notes.performAction (Action::zoomToFit);
    for (int i = 0; i < 30; ++i) frame();
    CHECK (audio.viewState().placeOf (audio.viewState().total) < audio.viewState().axis.origin + audio.wave.getWidth() * audio.viewState().axis.ticksPerPixel);

    const auto grid = audio.viewState().step();
    notes.performAction (Action::coarserGrid);
    CHECK (audio.viewState().step() == 2 * grid);

    const auto start = clip().start;
    const juce::Point<int> edge { juce::roundToInt (audio.viewState().xOf (audio.viewState().part().first)), audio.wave.waveArea().getCentreY() + 40 };
    audio.wave.mouseDown (event (audio.wave, edge, edge));
    audio.wave.mouseDrag (event (audio.wave, edge.translated (120, 0), edge));
    for (int i = 0; i < 30; ++i) frame();
    REQUIRE (clip().start != start);
    CHECK (notes.stepBack());
    CHECK (clip().start == start);
    CHECK_FALSE (notes.stepBack());
}

TEST_CASE_METHOD (Song, "a recording opens in place of the notes", "[ui][audio]")
{
    view->views().open (View::notes);
    auto& notes = dynamic_cast<NotesView&> (*view->views().pane (View::notes));
    view->state().selectTrack (2);
    CHECK_FALSE (notes.audioView().isVisible());
    canvas().mouseDoubleClick (event (canvas(), body (bar + beat), body (bar + beat), juce::ModifierKeys::leftButtonModifier, 2));
    click (canvas(), body (bar + beat));
    REQUIRE (notes.audioView().isVisible());

    auto& audio = notes.audioView();
    CHECK (audio.knob ("speed").isVisible());
    audio.toggle ("follow").onClick();
    CHECK (clip().audio->lines.front().perTick * beat == Approx (0.5));
    CHECK (audio.toggle ("follow").getToggleState());
    CHECK_FALSE (audio.knob ("speed").isVisible());

    const auto revision = session.revision();
    auto& pitch = audio.knob ("pitch");
    drag (pitch, { 10, 10 }, { 10, -40 });
    CHECK (session.revision() == revision + 1);
    CHECK (pitch.getValue() > 0.5);
    CHECK (audio.knob ("gain").text() == "0.0 dB");
    CHECK (audio.knob ("fadeIn").text() == "0 ms");
    auto& gain = audio.knob ("gain");
    drag (gain, { 10, 10 }, { 10, 40 });
    CHECK (gain.getValue() < -0.5);
    CHECK (juce::Decibels::gainToDecibels (clip().audio->gain) == Approx (gain.getValue()).margin (0.06));

    click (canvas(), body (5 * bar));
    CHECK (audio.isVisible());                          // it is still the clip that its track plays
    view->state().selectTrack (2);
    CHECK_FALSE (audio.isVisible());
}

TEST_CASE ("a clip of audio is split and cut into pads from its menu in the song", "[ui][audio]")
{
    Folder folder;
    const auto file = folder.path.getChildFile ("song.wav");
    test::writeAudio (file, dsp::test::SyntheticSong::make ({ .tempo = 120, .root = 9, .isMinor = true, .bars = 2 }).audio);
    test::UiFixture f ("song.tempo = 120; a = track.add('Song'); audio.add(a, '" + file.getFullPathName().toStdString() + "', at=1); b = track.add('Bass'); clip.add(b, at=1, notes='C2@1')");
    REQUIRE (f.problem.empty());
    const auto choose = [&] (int clip, const char* text)
    {
        auto menu = f.view->song().clipMenu (clip, 0);
        for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
            if (i.getItem().text == text) { i.getItem().action(); return true; }
        return false;
    };

    const auto tracks = [&] { return f.view->state().scene.trackList().size(); };
    REQUIRE (choose (1, "Split into tones and hits"));
    CHECK (tracks() == 4);
    REQUIRE (f.session.undo());
    REQUIRE (choose (1, "Cut into pads"));
    CHECK (tracks() == 3);
    CHECK_FALSE (choose (2, "Cut into pads"));          // it has notes

    // Alone there is nothing to fade into.
    REQUIRE (f.session.undo());
    CHECK_FALSE (choose (1, "Crossfade with its neighbors"));
    REQUIRE (f.session.run ("clip.split(c1, at=2)", {}));
    REQUIRE (choose (1, "Crossfade with its neighbors"));
    const auto& scene = f.view->state().scene;
    CHECK (scene.clip (1)->end() > 4 * notation::ticksPerBeat);
    CHECK (scene.clip (1)->audio->fadeOut > 0);

    // They lie in one line at full height, and both edges in what they have in common can be held.
    const auto& layout = f.view->song().timeline().layout;
    const auto* row = layout.rowOf (1);
    const auto& blocks = layout.blocks (layout.indexOf (*row));
    REQUIRE (blocks.size() == 2);
    CHECK (blocks[0].slots == 1.0f);
    CHECK (blocks[1].fadesFrom == blocks[0].clip);
    const TimeAxis axis { 24.0, 0.0 };
    const auto over = [&] (double x) { return layout.hitTest ({ (int) x, row->y + row->height / 2 }, axis); };
    CHECK (over (axis.toX (blocks[0].end) - 2).block->clip == blocks[0].clip);
    CHECK (over (axis.toX (blocks[0].end) - 2).zone == ArrangementLayout::Zone::end);
    CHECK (over (axis.toX (blocks[1].start) + 2).block->clip == blocks[1].clip);
    CHECK (over (axis.toX (blocks[1].start) + 2).zone == ArrangementLayout::Zone::start);
}

TEST_CASE ("a song is matched, leads and is chopped with one click each", "[ui][audio]")
{
    Folder folder;
    const auto file = folder.path.getChildFile ("song.wav");
    test::writeAudio (file, dsp::test::SyntheticSong::make ({ .tempo = 100, .root = 9, .isMinor = true, .bars = 12 }).audio);
    test::UiFixture f ("song.tempo = 120; song.key = 'Cm'; a = track.add('Song'); audio.add(a, '" + file.getFullPathName().toStdString() + "', at=1)");
    f.view->setSize (1600, 1000);
    f.view->state().selection.selectClip (1, 1, 0);
    AudioView audio (f.view->state());
    audio.setSize (1000, 260);
    const auto get = [&] (const char* query) { return *commands::read (f.session, query); };

    audio.matchButton().onClick();
    CHECK (get ("c1.follow").find ("on") != std::string::npos);
    CHECK (get ("c1.pitch").find ("3st") != std::string::npos);

    audio.leadButton().onClick();
    CHECK (get ("song.key").find ("Am") != std::string::npos);
    CHECK (std::abs (juce::String (get ("song.tempo")).fromLastOccurrenceOf ("=", false, false).getDoubleValue() - 100.0) < 0.1);

    // Whole songs have more hits than there are keys.
    REQUIRE (f.session.run ("c1.len = 4bar", {}));
    audio.chopButton().onClick();
    CHECK (f.view->state().scene.track (2) != nullptr);
    for (int i = 0; i < 4; ++i) REQUIRE (f.session.undo());
    CHECK (get ("song.tempo").find ("120") != std::string::npos);
}
