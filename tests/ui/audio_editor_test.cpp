#include "EngineFixture.h"
#include "UiFixture.h"
#include "audio/FileAnalysis.h"
#include "commands/Query.h"
#include "ui/audio/AudioView.h"
#include "ui/audio/MashupPanel.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using Catch::Approx;
using Zone = AudioCanvas::Zone;

namespace
{
constexpr Ticks beat = notation::ticksPerBeat, bar = 4 * beat;

/** Clicks on every half second for eight seconds, which are the beats at 120 bpm. The clip begins in bar 3. */
struct Song : test::UiFixture
{
    juce::TemporaryFile file { ".wav" };
    std::unique_ptr<AudioView> audio;

    Song()
    {
        std::vector<float> samples (8 * 44100);
        for (std::size_t start = 0; start < samples.size(); start += 22050)
            for (std::size_t i = 0; i < 2000; ++i) samples[start + i] = 0.5f * std::exp (-(float) i / 300.0f) * std::sin ((float) i * 0.3f);
        test::writeAudio (file.getFile(), samples);
        REQUIRE (audio::analyze (file.getFile()));
        run ("song.tempo = 120; t = track.add('Loop'); c = audio.add(t, '" + file.getFile().getFullPathName().toStdString() + "', at=3, tempo=120); c.loop = off");
        view->state().selection.selectClip (1, 1, 0);
        audio = std::make_unique<AudioView> (view->state());
        audio->setSize (1040, 400);
        wave().timeline.view.set (0.0, 60.0, 0.0);
        wave().repaint();
    }

    void run (const std::string& script)        { const auto done = session.run (script, {}); if (! done) FAIL (done.error().message); }
    std::string get (const char* query)         { const auto text = *commands::read (session, query); return text.substr (text.find ('\n') + 1); }
    std::string valueOf (const char* property)  { const auto text = get (property); return text.substr (text.find ('=') + 1); }
    AudioCanvas& wave()                         { return audio->wave; }
    AudioState& state()                         { return audio->viewState(); }
    int x (double seconds)                      { return juce::roundToInt (state().xOf (seconds)); }
    const ClipItem& clip()                      { return *view->state().scene.clip (1); }
    juce::Point<int> inStrip (double seconds)   { return { x (seconds), 8 }; }
    juce::Point<int> inWave (double seconds)    { return { x (seconds), wave().waveArea().getCentreY() + 40 }; }
    static constexpr int beatWidth = beat / 60;
};
}

TEST_CASE_METHOD (Song, "the whole file lies along the bars of the song", "[ui][audio]")
{
    CHECK (state().base == bar);                            // one bar before the file begins
    CHECK (state().placeOf (0) == Approx (bar));
    CHECK (state().secondsAt (bar + 2 * beat) == Approx (1.0));
    CHECK (state().attacks().size() == 15);

    // A file that begins before the song does is there as well.
    run ("clip.trim(c1, start=4); clip.move(c1, to=1)");
    CHECK (state().base == -2 * bar);
    CHECK (state().placeOf (0) == Approx (bar));
    CHECK (state().part().first == Approx (2.0));
}

TEST_CASE_METHOD (Song, "an attack is dragged onto another beat and becomes a pin", "[ui][audio][gesture]")
{
    const auto revision = session.revision();
    CHECK (wave().hitTest (inStrip (2.0)).zone == Zone::attack);
    drag (wave(), inStrip (2.0), inStrip (2.0).translated (beatWidth / 2 + 3, 0));
    CHECK (session.revision() == revision + 1);
    CHECK (state().placeOf (2.0) == Approx (bar + 4.5 * beat));
    CHECK (state().placeOf (0) == Approx (bar));
    CHECK (state().placeOf (8.0 - 1.0e-6) == Approx (bar + 16 * beat).margin (2));
    CHECK (wave().hitTest (inStrip (2.0)).zone == Zone::pin);

    // The pin again, without the grid; its neighbors stay.
    drag (wave(), inStrip (2.0), inStrip (2.0).translated (-7, 0), juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier);
    CHECK (state().placeOf (2.0) == Approx (bar + 4.5 * beat - 7 * 60).margin (30));

    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (valueOf ("c1.warp") == "\"\"");
}

TEST_CASE_METHOD (Song, "a pin goes to another attack with Shift, and away with a double click", "[ui][audio][gesture]")
{
    wave().mouseDoubleClick (event (wave(), inStrip (2.0), inStrip (2.0)));
    REQUIRE (state().reading.markers.size() == 3);
    drag (wave(), inStrip (2.0), inStrip (2.0).translated (beatWidth - 4, 0), juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
    CHECK (state().reading.markers[1].seconds == Approx (2.5).margin (0.002));
    CHECK (state().reading.markers[1].beat == Approx (5.0).margin (0.01));

    const double at = state().reading.markers[1].seconds;
    wave().mouseDoubleClick (event (wave(), inStrip (at), inStrip (at)));
    CHECK (state().reading.markers.size() == 2);
}

TEST_CASE_METHOD (Song, "a drag that is given up changes nothing", "[ui][audio][gesture]")
{
    const auto before = get ("c1");
    drag (wave(), inStrip (2.0), inStrip (2.0).translated (40, 0), juce::ModifierKeys::leftButtonModifier, false);
    wave().frame (1.0);
    CHECK (get ("c1") != before);
    CHECK (wave().getWantsKeyboardFocus());
    CHECK (wave().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK (get ("c1") == before);
    CHECK_FALSE (wave().keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
}

TEST_CASE_METHOD (Song, "the clip is trimmed on its waveform, to the grid or an attack", "[ui][audio][gesture]")
{
    drag (wave(), inWave (0.0).translated (2, 0), inWave (0.0).translated (2 * beatWidth + 5, 0));
    CHECK (clip().start == 2 * bar + 2 * beat);
    CHECK (clip().audio->offset == Approx (1.0));
    CHECK (state().placeOf (0) == Approx (bar));            // the view stays

    drag (wave(), inWave (8.0).translated (-2, 0), inWave (6.0).translated (3, 0));
    CHECK (clip().end() == 2 * bar + 12 * beat);
}

TEST_CASE_METHOD (Song, "the part that loops is chosen on the waveform", "[ui][audio][gesture]")
{
    run ("c1.loop = on; c1.len = 8bar");
    drag (wave(), inWave (8.0).translated (-2, 0), inWave (4.0).translated (2, 0));
    CHECK (valueOf ("c1.loopTo") == "4s");
    drag (wave(), inWave (0.0).translated (2, 0), inWave (2.0).translated (3, 0));
    CHECK (valueOf ("c1.loopFrom") == "2s");
    CHECK (state().part().first == Approx (2.0));
    CHECK (state().reading.offset == Approx (2.0));
    CHECK (clip().start == 2 * bar);
    CHECK (clip().length == 8 * bar);
}

TEST_CASE_METHOD (Song, "fades, their curves and the gain are dragged on the waveform", "[ui][audio][gesture]")
{
    const juce::Point<int> corner { x (0.0), wave().waveArea().getY() + 7 };
    drag (wave(), corner, corner.translated (beatWidth, 0));
    CHECK (valueOf ("c1.fadeIn") == "500ms");

    const auto middle = wave().curveHandle (false).toInt();
    CHECK (wave().hitTest (middle).zone == Zone::fadeInCurve);
    drag (wave(), middle, middle.translated (0, -30));
    CHECK (valueOf ("c1.fadeInCurve") == "round");

    const juce::Point<int> line { x (4.2), wave().yOfGain (0) };
    CHECK (wave().hitTest (line).zone == Zone::gain);
    drag (wave(), line, line.translated (0, 24));
    CHECK (valueOf ("c1.gain") == "-6dB");
}

TEST_CASE_METHOD (Song, "the cutting tool cuts at an attack, and a click plays from there", "[ui][audio][gesture]")
{
    view->state().setTool (Tool::slice);
    click (wave(), inWave (3.0).translated (4, 0));
    REQUIRE (view->state().scene.clipList().size() == 2);
    CHECK (clip().end() == 2 * bar + 6 * beat);
    view->state().setTool (Tool::pointer);
    click (wave(), inWave (1.0));
    CHECK (transport.position() == Approx (2 * bar + 2 * beat).margin (60));
}

TEST_CASE_METHOD (Song, "a file whose tempo nobody has said shows and follows the one that was found", "[ui][audio]")
{
    run ("song.tempo = 90; clip.delete(c1); c = audio.add(t1, '" + file.getFile().getFullPathName().toStdString() + "', at=3)");
    view->state().selection.selectClip (2, 1, 0);
    auto& header = audio->fileHeader();
    CHECK (header.tempoField().text() == "120.00 BPM");
    CHECK (header.lengthText() == "4 bars");
    const auto length = view->state().scene.clip (2)->length;

    audio->toggle ("follow").onClick();
    CHECK (valueOf ("c2.follow") == "on");
    CHECK (header.tempoField().text() == "120.00 BPM");
    CHECK (view->state().scene.clip (2)->length == Approx (length * 120.0 / 90.0).margin (2));      // all of it, now as long as its beats
    REQUIRE (session.undo());

    header.halfButton().onClick();
    CHECK (header.tempoField().text() == "60.00 BPM");
    REQUIRE (session.undo());

    // One that was said counts, whatever was found.
    run ("c2.tempo = 100bpm");
    CHECK (header.tempoField().text() == "100.00 BPM");
    audio->toggle ("follow").onClick();
    CHECK (valueOf ("c2.tempo") == "100bpm");
    CHECK (valueOf ("c2.follow") == "on");
}

TEST_CASE_METHOD (Song, "the header tells what the file is and counts it anew", "[ui][audio]")
{
    auto& header = audio->fileHeader();
    CHECK (header.tempoField().text() == "120.00 BPM");
    CHECK (header.lengthText() == "4 bars");
    header.halfButton().onClick();
    CHECK (header.tempoField().text() == "60.00 BPM");
    CHECK (header.lengthText() == "2 bars");
    header.doubleButton().onClick();
    CHECK (valueOf ("c1.tempo") == "120bpm");

    CHECK (audio->stretchChoice().shownText().startsWith ("Automatic"));
    audio->stretchChoice().onChange (3);
    CHECK (valueOf ("c1.stretch") == "voice");
    audio->normalizeButton().onClick();
    CHECK (valueOf ("c1.gain") != "0dB");
    audio->toggle ("reverse").onClick();
    CHECK (valueOf ("c1.reverse") == "on");
    CHECK (state().attacks().size() == 15);
    CHECK (state().attacks().front() == Approx (0.5).margin (0.01));
}

TEST_CASE_METHOD (Song, "the wheel scrolls and zooms the file as it does everywhere", "[ui][audio]")
{
    const auto scale = state().axis.ticksPerPixel;
    const double under = state().secondsAtX (300);
    wave().mouseWheelMove (event (wave(), { 300, 200 }, { 300, 200 }, juce::ModifierKeys::commandModifier), { 0.0f, 0.5f, false, false, false });
    for (int i = 0; i < 60; ++i) wave().frame (i / 60.0);
    CHECK (state().axis.ticksPerPixel < scale);
    CHECK (state().secondsAtX (300) == Approx (under).margin (0.01));
}

TEST_CASE_METHOD (Song, "everything in the editor fits at the widths it is used at", "[ui][audio]")
{
    for (int width : { 760, 1040, 1500 })
        for (int height : { 150, 260, 420 })
        {
            audio->setSize (width, height);
            for (auto* child : audio->getChildren())
                if (child->isVisible() && child != &wave())
                {
                    INFO (width << " x " << height << ": " << child->getName() << " " << child->getBounds().toString());
                    CHECK (audio->getLocalBounds().contains (child->getBounds()));
                    for (auto* other : audio->getChildren())
                        if (other != child && other->isVisible()) CHECK_FALSE (other->getBounds().intersects (child->getBounds()));
                }
            CHECK (wave().getHeight() >= 40);
        }
}

TEST_CASE_METHOD (Song, "songs are chosen and mixed in a panel that says what will change", "[ui][audio][mashup]")
{
    juce::TemporaryFile other ("Other 100bpm.wav");
    std::vector<float> samples (12 * 44100);
    for (std::size_t start = 0; start < samples.size(); start += 26460)
        for (std::size_t i = 0; i < 2000; ++i) samples[start + i] = 0.5f * std::exp (-(float) i / 300.0f) * std::sin ((float) i * 0.3f);
    test::writeAudio (other.getFile(), samples);
    REQUIRE (audio::analyze (other.getFile()));

    MashupPanel panel (view->state(), { file.getFile() });
    CHECK_FALSE (panel.makeButton().isEnabled());
    panel.add (other.getFile());
    panel.add (other.getFile());
    REQUIRE (panel.rows().size() == 2);
    CHECK (panel.result().startsWith ("The song stays at 120.0 BPM"));
    CHECK (panel.rows()[0].change == "Plays as it is");
    CHECK (panel.rows()[1].change == "Plays 20% faster");

    REQUIRE (panel.makeButton().isEnabled());
    bool isClosed = false;
    panel.onClose = [&] { isClosed = true; };
    panel.makeButton().onClick();
    CHECK (isClosed);
    CHECK (view->state().scene.clipList().size() == 3);
    REQUIRE (session.undo());
    CHECK (view->state().scene.clipList().size() == 1);

    panel.remove (0);
    CHECK_FALSE (panel.makeButton().isEnabled());
}

TEST_CASE_METHOD (Song, "a file is listened to once it is shown, and again when it is another", "[ui][audio]")
{
    juce::TemporaryFile other { ".wav" };
    std::vector<float> samples (6 * 44100);
    for (std::size_t start = 0; start < samples.size(); start += 26460)
        for (std::size_t i = 0; i < 2000; ++i) samples[start + i] = 0.5f * std::exp (-(float) i / 300.0f) * std::sin ((float) i * 0.3f);
    test::writeAudio (other.getFile(), samples);

    run ("c1.file = '" + other.getFile().getFullPathName().toStdString() + "'");
    CHECK (state().analysis == nullptr);
    for (int i = 0; i < 200 && state().analysis == nullptr; ++i) { wave().frame (1.0 + i); juce::Thread::sleep (20); }
    REQUIRE (state().analysis != nullptr);
    CHECK (state().analysis->tempo == Approx (100).margin (0.5));
}

TEST_CASE_METHOD (Song, "a file that can't be listened to says why", "[ui][audio]")
{
    juce::TemporaryFile other { ".wav" };
    test::writeAudio (other.getFile(), std::vector<float> (21 * 60 * 44100));
    run ("c1.file = '" + other.getFile().getFullPathName().toStdString() + "'");
    for (int i = 0; i < 200 && state().problem.isEmpty(); ++i) { wave().frame (1.0 + i); juce::Thread::sleep (20); }
    CHECK (state().problem.contains ("too long"));
}

TEST_CASE_METHOD (Song, "a fade starts with the clip, wherever that is in its loop", "[ui][audio]")
{
    run ("c1.loop = on; c1.len = 8bar; clip.split(c1, at=4)");
    view->state().selection.selectClip (2, 1, 0);
    CHECK (state().part().first == 0);
    CHECK (wave().silentPlace (false) == wave().fadePlace (false));
    CHECK (wave().silentPlace (false) == Approx (state().placeOf (state().reading.offset)));
}

TEST_CASE_METHOD (Song, "a pin stops where the tempo beside it would be impossible", "[ui][audio][gesture]")
{
    run ("c1.warp = '0s=1 2s=5 4s=9 8s=17'");
    drag (wave(), inStrip (2.0), inStrip (4.0).translated (3 * beatWidth, 0), juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::altModifier);
    const auto& pins = state().reading.markers;
    REQUIRE (pins.size() == 4);
    CHECK (pins[1].beat > 8.5);
    CHECK (pins[1].beat < 9);
}

TEST_CASE_METHOD (Song, "Escape takes back the turn of a knob", "[ui][audio]")
{
    auto& pitch = audio->knob ("pitch");
    pitch.onBegin();
    pitch.onChange (5.0);
    CHECK (valueOf ("c1.pitch") == "5st");
    CHECK (audio->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    CHECK (valueOf ("c1.pitch") == "0st");
    pitch.onChange (7.0);
    pitch.onEnd (true);
    CHECK (valueOf ("c1.pitch") == "0st");
    CHECK_FALSE (audio->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
}

TEST_CASE_METHOD (Song, "an attack goes onto a beat also before the clip follows", "[ui][audio][gesture]")
{
    run ("song.tempo = 140; clip.delete(c1); c = audio.add(t1, '" + file.getFile().getFullPathName().toStdString() + "', at=3)");
    view->state().selection.selectClip (2, 1, 0);
    wave().timeline.view.set (0.0, 60.0, 0.0);
    drag (wave(), inStrip (2.0), inStrip (2.0).translated (6, 0));
    const auto& r = state().reading;
    CHECK (r.followsTempo);
    CHECK (r.fileTempo == Approx (120).margin (6));
    const double place = state().placeOf (2.0) / beat;
    CHECK (place == Approx (std::round (place * 4) / 4).margin (0.01));
}

TEST_CASE_METHOD (Song, "Loop goes around the part that plays, in whole bars if the clip follows", "[ui][audio]")
{
    run ("clip.trim(c1, start=3.3, end=4.1)");              // two beats from the second second on
    audio->toggle ("loop").onClick();
    CHECK (state().part().first == Approx (1.0).margin (0.001));
    CHECK (state().part().second == Approx (2.0).margin (0.001));
    REQUIRE (session.undo());

    run ("c1.follow = off; clip.trim(c1, start=3.3, end=4.2+100t)");
    audio->toggle ("loop").onClick();
    CHECK (state().part().second == Approx (2.5 + 100.0 / beat / 2).margin (0.002));
}

TEST_CASE_METHOD (Song, "a clip that is moved elsewhere stays in view", "[ui][audio]")
{
    const double before = state().xOf (2.0);
    run ("clip.move(c1, to=30)");
    CHECK (state().xOf (2.0) == Approx (before).margin (1));
}

TEST_CASE_METHOD (Song, "the header says when a clip plays between two keys", "[ui][audio]")
{
    run ("c1.pitch = 1.4");
    if (state().analysis->key) CHECK (audio->fileHeader().keyText().contains ("between two keys"));
    run ("c1.pitch = 2");
    CHECK_FALSE (audio->fileHeader().keyText().contains ("between two keys"));
}
