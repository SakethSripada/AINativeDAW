#include "DemoSong.h"
#include "FaceShots.h"
#include "InstrumentFaceShots.h"
#include "LookPage.h"
#include "MixerShots.h"
#include "PaintMarks.h"
#include "PanelShots.h"
#include "PartsPage.h"
#include "TimelineBench.h"
#include "UiFixture.h"
#include "commands/ClipCommands.h"
#include "commands/PresetAudition.h"
#include "commands/PatternCommands.h"
#include "devices/DevicePlugin.h"
#include "engine/Export.h"
#include "engine/ProjectFile.h"
#include "library/PresetFacts.h"
#include "library/Presets.h"
#include "library/SoundKinds.h"
#include "platform/MessageThread.h"
#include "sampled/Packs.h"
#include "dsp/devices/wavetable/Parameters.h"
#include "ui/devices/displays/CompressorHistory.h"
#include "ui/devices/frame/DeviceFrame.h"
#include "ui/devices/wavetable/WavetableView.h"
#include <iostream>
#include <numeric>

/** daw_ui_bench shots <folder>     draws the views of a small song at twice the size
    daw_ui_bench song <folder>      draws the song view while something is done in it, at three sizes
    daw_ui_bench sizes <folder>     draws the window with each view at the sizes that views are checked at
    daw_ui_bench                    times painting of a large project at 1600 x 1000, in both pixel densities
    daw_ui_bench hand [words]       times scrolling, zooming and dragging in that project, a frame at a time, or only what has these words
    daw_ui_bench kit                times the shapes of Surface.h that views draw by the hundred
    daw_ui_bench faces <folder> [ids]   draws the faces of all or some devices, still and playing
    daw_ui_bench devices [ids]      times painting the view of each built-in device
    daw_ui_bench chords <folder> [device]   draws the faces of the instruments, quiet and while a chord plays
    daw_ui_bench chords              times each frame of those faces while a chord plays
    daw_ui_bench areas              times painting each editor, the arrangement and the window by themselves
    daw_ui_bench mixer              times the mixer with 100 strips whose meters move, and with a folder draws it
    daw_ui_bench autosave           times what an autosave and starting an export cost with 100 tracks and 2000 clips

    Everything is drawn by JUCE's software renderer into an image, as on Linux. Times on a
    screen also have the copying of that image, which isn't measured here. */
#include "RollShots.h"
#include "OpenShots.h"
#include "ShellShots.h"
#include "SizeShots.h"
#include "SongShots.h"
#include "SoundShots.h"

namespace daw::test
{
namespace
{
struct Painter
{
    Painter (juce::Component& c, float pixels)
        : component (c), scale (pixels), image (juce::Image::ARGB, juce::roundToInt ((float) c.getWidth() * scale), juce::roundToInt ((float) c.getHeight() * scale), true, juce::SoftwareImageType()) {}

    /** Paints one area, as a window does with what was marked for repainting. */
    void paint (const juce::RectangleList<int>& area)
    {
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (scale));
        g.reduceClipRegion (area);
        component.paintEntireComponent (g, true);
    }

    juce::Component& component;
    float scale;
    juce::Image image;
};

struct Times
{
    std::string name;
    std::vector<double> values;

    void print()
    {
        std::sort (values.begin(), values.end());
        const auto at = [&] (double part) { return values[(std::size_t) (part * (double) (values.size() - 1))]; };
        std::cout << juce::String (name).paddedRight (' ', 44) << juce::String (at (0.5), 2).paddedLeft (' ', 9) << juce::String (at (0.95), 2).paddedLeft (' ', 9)
                  << juce::String (values.back(), 2).paddedLeft (' ', 9) << "   " << values.size() << " runs\n";
    }
};

template <class Work>
double milliseconds (Work&& work)
{
    const auto start = juce::Time::getHighResolutionTicks();
    work();
    return juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start) * 1000.0;
}

/** Times what `prepare` causes: its own work is measured apart from the painting. What `before` does isn't measured. */
template <class Prepare>
void measure (const char* name, int runs, Painter& painter, std::function<juce::RectangleList<int>()> area, Prepare&& prepare, const std::function<void()>& before = {})
{
    Times update { std::string (name) + ", update", {} }, paint { std::string (name) + ", paint", {} };

    for (int i = 0; i < runs; ++i)
    {
        if (before) before();
        update.values.push_back (milliseconds ([&] { prepare (i); }));
        paint.values.push_back (milliseconds ([&] { painter.paint (area()); }));
    }

    update.print();
    paint.print();
}

std::string largeSong (int trackCount, int clipCount)
{
    juce::String script;
    const int patternsPerTrack = 5, clipsPerTrack = clipCount / trackCount;

    for (int t = 0; t < trackCount; ++t)
    {
        const auto n = juce::String (t);
        script << "t" << n << "x = track.add('Track " << n << "')\n";

        for (int p = 0; p < patternsPerTrack; ++p)
        {
            juce::String notes;
            for (int bar = 0; bar < 4; ++bar)
            {
                if (bar > 0) notes << " | ";
                for (int i = 0; i < 8; ++i) notes << "ABCDEFGA"[(i + p + t) % 8] << "4@" << juce::String (1.0 + i * 0.5) << ":.4 ";
            }

            script << "p" << n << "y" << p << " = pattern.add(t" << n << "x, len=4bar, notes='" << notes << "')\n";
        }

        for (int c = 0; c < clipsPerTrack; ++c)
            script << "clip.place(p" << n << "y" << (c % patternsPerTrack) << ", at=" << (1 + c * 4) << ", len=4bar)\n";
    }

    return script.toStdString();
}

//==============================================================================
bool measureAll (UiFixture& ui, float scale)
{
    auto& view = *ui.view;
    view.setSize (1600, 1000);
    view.views().open (ui::View::steps);
    auto& song = view.song();
    auto& canvas = song.timeline();
    auto& state = song.viewState();
    Painter painter (view, scale);
    const auto all = [&] { return view.getLocalBounds(); };
    const auto inView = [&] (juce::Component& c) { return view.getLocalArea (&c, c.getLocalBounds()); };
    std::cout << "\nat " << scale << "x, clips: " << view.state().scene.clipList().size() << ", " << canvas.getWidth() << " x " << canvas.getHeight() << " timeline, milliseconds\n"
              << juce::String().paddedRight (' ', 44) << "   median      95%      max\n";

    const auto setZoom = [&] (double ticks) { state.axis = { ticks, 0.0 }; song.refresh(); };

    for (auto [name, ticks] : { std::pair ("4 bars", 200.0), std::pair ("64 bars", 800.0), std::pair ("200 bars", 2300.0) })
    {
        setZoom (ticks);
        painter.paint (all());
        measure ((std::string ("whole window, ") + name).c_str(), 10, painter, all, [] (int) {});
        measure ((std::string ("timeline only, ") + name).c_str(), 10, painter, [&] { return inView (canvas); }, [] (int) {});
        measure ((std::string ("scroll, ") + name).c_str(), 30, painter, [&] { return inView (song); }, [&] (int i) { state.axis.scrollBy (i < 15 ? 37 : -37); state.scrollY += i % 2 == 0 ? 11 : -7; song.refresh(); });
    }

    setZoom (800.0);
    measure ("zoom", 30, painter, [&] { return inView (song); }, [&] (int i) { state.axis.zoomAround (600, i < 15 ? 0.93 : 1.0 / 0.93, 4, 60000); song.refresh(); });

    setZoom (800.0);
    int playhead = 100;
    measure ("playhead moves one pixel", 60, painter, [&] { return inView (canvas).withX (inView (canvas).getX() + playhead - 4).withWidth (8); },
             [&] (int) { ++playhead; ui.transport.setPosition ((notation::Ticks) (playhead * 800)); view.frameClock().tick (playhead / 60.0); });

    measure ("frame with nothing moving", 60, painter, [] { return juce::Rectangle<int> (0, 0, 1, 1); }, [&] (int i) { view.frameClock().tick (100.0 + i / 60.0); });

    // One clip, then many, dragged through the command layer.
    for (int count : { 1, 50 })
    {
        std::vector<ClipRef> clips;
        for (auto& c : view.state().scene.clipList()) if ((int) clips.size() < count) clips.push_back ({ c.number });
        if (! ui.session.beginGesture ("Move")) return false;
        measure ((std::string ("drag of ") + std::to_string (count) + " clips").c_str(), 20, painter, [&] { return inView (canvas); },
                 [&] (int i) { (void) ui.session.updateGesture<commands::ClipMove> ({ clips, ui.session.project().toPosition ((i + 1) * 960) }); });
        ui.session.cancelGesture();
    }

    if (! ui.session.beginGesture ("Level")) return false;
    measure ("fader drag", 30, painter, [&] { return inView (song.trackList()); },
             [&] (int i) { (void) ui.session.updateGesture ({ { { Kind::track, 1 }, "vol", std::to_string (-i) } }); });
    ui.session.cancelGesture();

    measure ("switch between Steps and Notes", 10, painter, all, [&] (int i) { view.views().open (i % 2 == 0 ? ui::View::notes : ui::View::steps); });
    return true;
}

int runBenchmark()
{
    std::unique_ptr<UiFixture> ui;
    std::cout << "project of 100 tracks and 5000 clips: " << milliseconds ([&] { ui = std::make_unique<UiFixture> (largeSong (100, 5000)); }) / 1000.0 << " s to build with its views\n";
    if (! ui->problem.empty()) { std::cerr << ui->problem << "\n"; return 1; }

    return measureAll (*ui, 1.0f) && measureAll (*ui, 2.0f) ? 0 : 1;
}

/** Tracks full of recordings, whose waves take the longest to draw. */
std::string recordings (const juce::File& file)
{
    juce::Random random (1);
    std::vector<float> samples (44100 * 8);
    for (std::size_t i = 0; i < samples.size(); ++i) samples[i] = (random.nextFloat() * 2.0f - 1.0f) * 0.8f * std::abs (std::sin ((float) i * 0.0002f));

    juce::AudioBuffer<float> audio (1, (int) samples.size());
    audio.copyFrom (0, 0, samples.data(), (int) samples.size());
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (1).withBitsPerSample (16)))
        writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());

    juce::String script;
    for (int t = 0; t < 12; ++t)
    {
        script << "r" << t << "x = track.add('Take " << t << "')\n";
        for (int c = 0; c < 40; ++c) script << "audio.add(r" << t << "x, '" << file.getFullPathName() << "', at=" << (1 + c * 4) << ")\n";
    }
    return script.toStdString();
}

int measureByHand (const juce::String& only)
{
    const juce::TemporaryFile file (".wav");

    for (const bool isAudio : { false, true })
    {
        UiFixture ui { isAudio ? recordings (file.getFile()) : largeSong (100, 5000) };
        if (! ui.problem.empty()) { std::cerr << ui.problem << "\n"; return 1; }
        ui.view->setSize (1600, 1000);
        TimelineBench bench (ui, only);
        if (isAudio) bench.recordings(); else bench.run();
    }

    return 0;
}

/** An empty view of the usual size to draw on. */
int measureKit()
{
    juce::Component view;
    view.setSize (1600, 1000);
    const auto& colors = ui::TrackColors::of (ui::trackPalette()[0].color);

    for (const float scale : { 1.0f, 2.0f })
    {
        Painter painter (view, scale);
        juce::Graphics g (painter.image);
        g.addTransform (juce::AffineTransform::scale (scale));
        std::cout << "\nat " << scale << "x, milliseconds" << juce::String().paddedRight (' ', 21) << "   median      95%      max\n";

        const auto measureShapes = [&] (const char* name, int count, juce::Rectangle<int> size, auto&& draw)
        {
            Times times { name, {} };
            const int columns = 1600 / (size.getWidth() + 2);
            for (int run = 0; run < 30; ++run)
                times.values.push_back (milliseconds ([&] { for (int i = 0; i < count; ++i) draw (size.translated (i % columns * (size.getWidth() + 2), i / columns * (size.getHeight() + 2)).toFloat(), i); }));
            times.print();
        };

        measureShapes ("200 clips", 200, { 125, 44 }, [&] (auto area, int) { ui::drawClip (g, area, colors.base, colors.body, ui::clipBandHeight); });
        measureShapes ("600 steps", 600, { 24, 22 }, [&] (auto area, int i) { ui::drawStep (g, area, { colors.base, i % 3 == 0 ? 40 + i % 80 : 0, 1, i / 4 % 2 == 0 }); });
        measureShapes ("600 notes", 600, { 40, 13 }, [&] (auto area, int i) { ui::drawNote (g, area, colors.forVelocity (i % 127)); });
        measureShapes ("200 small knobs", 200, { 22, 22 }, [&] (auto area, int i) { ui::drawKnob (g, area, i / 200.0, 0.0, colors.base, false); });
        measureShapes ("200 buttons", 200, { 60, 22 }, [&] (auto area, int) { ui::drawRaised (g, area, ui::shade::face, ui::size::radiusControl); });
        measureShapes ("200 fields", 200, { 60, 22 }, [&] (auto area, int) { ui::drawSunk (g, area, ui::size::radiusControl); });
        measureShapes ("200 marks", 200, { 3, 40 }, [&] (auto area, int) { ui::drawPill (g, area, colors.base); });
        measureShapes ("20 rows, drawn directly", 20, { 280, 46 }, [&] (auto area, int) { ui::drawRaised (g, area, ui::shade::row, ui::size::radiusControl); });
    }

    return 0;
}

int measureAutosave()
{
    UiFixture ui { largeSong (100, 2000) };
    if (! ui.problem.empty()) { std::cerr << ui.problem << "\n"; return 1; }

    const juce::TemporaryFile file (projectfile::extension);
    Times copying { "taking the copy, message thread", {} }, writing { "writing it, worker thread", {} };

    for (int i = 0; i < 30; ++i)
    {
        projectfile::Snapshot snapshot;
        copying.values.push_back (milliseconds ([&] { snapshot = projectfile::capture (ui.session.project()); }));
        writing.values.push_back (milliseconds ([&] { (void) projectfile::write (snapshot, file.getFile(), projectfile::Paths::absolute); }));
    }

    copying.print();
    writing.print();

    ExportOptions options;
    options.file = file.getFile().withFileExtension (".wav");
    Times exporting { "starting an export, message thread", {} };
    for (int i = 0; i < 5; ++i) exporting.values.push_back (milliseconds ([&] { (void) Export::create (ui.session.project(), options); }));
    exporting.print();

    if (const auto p = ui.proposals.create ("## Quieter\nt1.vol = -4\n## Quieter too\nt2.vol = -4", "Quieter", "agent"); ! p) { std::cerr << p.error().message << "\n"; return 1; }
    auto& review = *ui.view->currentReview();
    Times opening { "opening the review, message thread", {} }, ticking { "ticking a part, message thread", {} }, listening { "starting to listen, message thread", {} };

    for (int i = 0; i < 5; ++i)
    {
        opening.values.push_back (milliseconds ([&] { review.setOpen (true); }));
        ticking.values.push_back (milliseconds ([&] { review.setChosen ("Quieter", i % 2 != 0); }));
        listening.values.push_back (milliseconds ([&] { review.listenToProposed (true); }));
        review.setOpen (false);
    }

    opening.print();
    ticking.print();
    listening.print();
    std::cout << "file of " << file.getFile().getSize() / 1024 << " KB\n";
    return 0;
}

//==============================================================================
/** Something to see: what a user might have set. */
/** Two beats of decaying hits, made here so that the pictures need no files. */
juce::File drumLoop()
{
    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-bench-loop.wav");
    juce::AudioBuffer<float> audio (2, 96000);
    juce::Random random (5);

    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        const int since = i % 12000, hit = i / 12000;
        const float level = (hit % 2 == 0 ? 0.9f : 0.4f) * std::exp (-(float) since / (hit % 2 == 0 ? 3000.0f : 900.0f));
        const float sound = hit % 4 == 0 ? std::sin (0.0065f * (float) since) : random.nextFloat() * 2.0f - 1.0f;
        for (int channel : { 0, 1 }) audio.setSample (channel, i, level * sound);
    }

    file.deleteFile();
    juce::WavAudioFormat format;
    if (std::unique_ptr<juce::OutputStream> stream = file.createOutputStream())
        if (const auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (16)))
            writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    return file;
}

std::string settingsFor (const std::string& device)
{
    if (device == "eq") return "d.b1.on = on\nd.b1.type = 'Low cut'\nd.b1.freq = 60\nd.b2.on = on\nd.b2.freq = 240\nd.b2.gain = -4\nd.b3.on = on\nd.b3.freq = 1100\nd.b3.gain = 1.5\nd.b4.on = on\n"
                               "d.b4.freq = 3400\nd.b4.gain = -4.8\nd.b4.q = 3.2\nd.b5.on = on\nd.b5.type = 'High shelf'\nd.b5.freq = 9500\nd.b5.gain = 3\n";
    if (device == "compressor") return "d.threshold = -24\nd.ratio = 4\n";
    if (device == "wavetable") return "d.osc1.formula = 'wave: tanh((1+9*x)*sine(p))'\nd.osc1.position = 60\nd.osc1.unison = 5\nd.sample.on = on\nd.sample.mode = 'Loop'\nd.sample.sound = 'Choir'\nd.sample.start = 10\nd.grain.on = on\nd.grain.sound = 'Talking voice'\nd.filter1.on = on\nd.filter1.cutoff = 1200\nd.filter1.resonance = 45\nd.env2.sustain = -18\n"
                                      "device.connect(d, 'Envelope 2', 'filter1.cutoff', 4oct)\ndevice.connect(d, 'LFO 1', 'osc1.position', 30%, via='Macro 1')\ndevice.connect(d, 'Envelope 3', 'env2.decay', x.5, curve=-40)\n"
                                      "d.macroNames = 'Tone, Movement, Shape, Space'\nd.lfo1.shape = 'Curve'\nd.lfo1.curve = '0=-1 .25=1~.5 .5=.2_ .75=-.4 1=-1'\n";
    if (device == "fm") return "device.algorithm(d, 'Fork into one')\nd.op1.feedback = 20\nd.op2.ratio = 2\nd.op3.ratio = 5\nd.op4.ratio = 1.41\nd.op1.decay = .3\nd.op1.break = -12\nd.op1.slope = 3\nd.op1.sustain = -60\nd.op1.keyAbove = -4\n";
    if (device == "organ") return "d.drawbar1 = 8\nd.drawbar2 = 6\nd.drawbar4 = 5\nd.drawbar6 = 3\nd.drawbar9 = 7\nd.vibrato = 'Chorus 3'\n";
    if (device == "mallet") return "d.model = 'Vibraphone'\nd.motorDepth = 40\n";
    if (device == "sampler" || device == "slicer") return "d.sample = '" + drumLoop().getFullPathName().toStdString() + "'\n";
    if (device == "arp") return "d.octaves = 2\nd.pattern = 'x x c x*3 1v x _ - x!60 x^?50'\n";
    if (device == "chord") return "d.type = 'Minor Seventh'\nd.inKey = on\nd.strum = 120\nd.tilt = 40\n";
    if (device == "noteecho") return "d.pitch = 3\nd.repeats = 6\n";
    if (device == "instrument")
        if (const auto packs = sampled::installedPacks(); ! packs.empty()) return "d.sound = '" + packs.front().sounds.front().id + "'\n";
    if (device == "graindelay") return "d.scatter = 220\nd.pitch = 7\nd.pitchSpread = 5\nd.backward = 30\n";
    if (device == "steps") return "d.volume = '100 60 0 80 100 0 60 80 100 60 0 80 100 40 20 0'\nd.filter = '-70 -50 -30 -10 . 20 40 60'\nd.pan = '-60 60 0 30 -30 0'\nd.pitch = '. . . . 12 . . . . . . . -5 . 7 .'\nd.repeat = '. . . 4 . . . . . . . 2 . . . 8'\nd.reverse = '. . . . . . 1 . . . . . . 1 . .'\n";
    if (device == "timegate") return "d.pattern = 24\n";
    if (device == "multiband") return "d.b1.ratio = 4\nd.b2.threshold = -36\nd.b2.lowRatio = 3\nd.b3.ratio = 6\n";
    if (device == "gate") return "d.threshold = -18\n";
    if (device == "transient") return "d.attackAmount = 60\nd.sustainAmount = -50\n";
    if (device == "clipper") return "d.input = 6\nd.ceiling = -3\n";
    if (device == "modulation") return "d.type = 'Phaser'\nd.feedback = 50\nd.range = 3\n";
    if (device == "crush") return "d.rate = 3000\nd.bits = 4\n";
    if (device == "convolution") return "d.predelay = 60\nd.space = 'Drum Room'\n";
    if (device == "character") return "d.model = 'FET'\nd.threshold = -26\n";
    if (device == "resonance") return "d.depth = 90\nd.tolerance = 1\nd.focus = 40\n";
    if (device == "amp") return "d.model = 'Crunch'\nd.cabinet = '4x12 Closed'\nd.treble = 65\n";
    if (device == "tape") return "d.medium = 'Cassette'\nd.speed = '1.875 ips'\nd.wow = 50\nd.flutter = 40\nd.dropouts = 70\nd.bump = 80\nd.hiss = 40\n";
    if (device == "shifter") return "d.shift = 180\nd.feedback = 40\n";
    if (device == "tune") return "d.follow = off\nd.root = 'A'\nd.scale = 'Minor'\nd.retune = 5\nd.vibrato = 20\n";
    if (device == "harmony") return "d.voice3.on = on\nd.voice3.pan = 80\nd.voice3.level = -16\n";
    if (device == "saturator") return "d.drive = 14\nd.curve = 'Tube'\n";
    return {};
}

void save (juce::Component& c, const juce::File& file, float scale = 2.0f)
{
    Painter painter (c, scale);
    painter.paint (c.getLocalBounds());
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (painter.image, out);
    std::cout << file.getFullPathName() << "\n";
}

/** A buzz that sings half-second notes a little beside their pitch, with vibrato. */
float singAt (int position, double& phase)
{
    constexpr double notes[] { 57.35, 60.3, 61.75, 64.4, 62.2, 59.7 };
    const double seconds = position / 48000.0, note = notes[(int) (seconds * 2.0) % 6] + 0.35 * std::sin (34.0 * seconds);
    phase += 440.0 * std::exp2 ((note - 69.0) / 12.0) / 48000.0;
    const double cycle = phase - std::floor (phase);
    return std::fmod (seconds, 0.5) > 0.45 ? 0.0f : (float) (0.5 * std::exp (-6.0 * cycle) * std::sin (6.2832 * 5.0 * cycle) + 0.1 * (1.0 - 2.0 * cycle));
}

/** Sends drums through an effect, or a voice, so that its drawings have something to show. */
void playThrough (const ui::ShownDevice& shown, juce::Random& random, int position)
{
    auto& processor = *shown.processor<dsp::Processor>();
    if (processor.isInstrument()) return;

    if (position == 0)
    {
        // Nothing has prepared the device, because no sound card is running.
        for (int i = 0; i < shown.numParameters(); ++i) processor.setParameter ((std::size_t) i, shown.value (i));
        processor.prepare ({ 48000.0, 1200 });
        processor.reset();
    }

    static double phase = 0;
    const bool isForVoices = devices::findType (processor.id())->category == "Vocal";
    std::array<float, 1200> left {};
    for (int i = 0; i < (int) left.size(); ++i)
    {
        if (isForVoices)
        {
            left[(std::size_t) i] = singAt (position + i, phase);
            continue;
        }

        const int since = (position + i) % 12000;
        const bool isKick = (position + i) / 12000 % 2 == 0;
        left[(std::size_t) i] = std::exp (-(float) since / 2500.0f) * (isKick ? 0.9f * std::sin (0.009f * (float) since) : 0.7f * random.nextFloat() - 0.35f);
    }

    auto right = left;
    dsp::Block block { .left = left.data(), .right = right.data(), .numSamples = (int) left.size(), .transport = { .beatsPerMinute = 120.0, .beatPosition = position / 24000.0, .isPlaying = true } };
    processor.process (block);
}

/** Every built-in device on a track of its own, in its usual place. */
int saveDeviceShots (UiFixture& ui, const juce::File& folder)
{
    auto& view = *ui.view;
    auto& w = view.state();
    view.views().open (ui::View::sound);

    for (auto& type : devices::catalog())
    {
        const auto id = std::string (type.id);
        const auto made = ui.session.run ("t = track.add('" + id + "')\nd = device.add(t, '" + id + "')\n" + settingsFor (id), {});
        if (! made) { std::cerr << id << ": " << made.error().message << "\n"; return 1; }
        const int track = made->bindings.at ("t").number;
        w.selectTrack (track);
        w.selection.setDevice (made->bindings.at ("d").number);
        devices::waitForSamples (ui.session.project().edit());

        // Views that aren't on a screen are never told to refresh.
        auto* panel = dynamic_cast<ui::DevicesView&> (*view.views().pane (ui::View::sound)).panel (made->bindings.at ("d").number);
        ui::ShownDevice shown (w, made->bindings.at ("d").number);
        ui::DeviceFrame frame (w, *w.scene.device (made->bindings.at ("d").number));
        juce::Random random (3);
        w.transport.play();
        for (int i = 0; i < 120; ++i)
        {
            playThrough (shown, random, i * 1200);
            panel->refresh();
            frame.refresh();
            juce::Thread::sleep (2);
            handlePendingMessages();
        }
        save (*view.layoutHost().groupOf (ui::View::sound), folder.getChildFile ("device-" + id + ".png"));
        save (*view.layoutHost().groupOf (ui::View::sound), folder.getChildFile ("device-" + id + "-small.png"), 1.0f);
        save (*panel, folder.getChildFile ("face-" + id + "-docked.png"));
        for (auto page : { ui::Page::simple, ui::Page::full })
        {
            const auto name = "face-" + id + (page == ui::Page::simple ? "-simple" : "-full");
            frame.setPage (page);
            frame.refresh();
            save (frame, folder.getChildFile (name + ".png"));
            save (frame, folder.getChildFile (name + "-75.png"), 0.75f);
        }
        w.transport.stop();

        if (auto* synth = dynamic_cast<ui::WavetableView*> (panel->body()))
            for (auto [name, page] : { std::pair ("sample", 3), std::pair ("grains", 4), std::pair ("sub", 5) })
            {
                synth->showSound (page);
                for (int i = 0; i < 100; ++i) { panel->refresh(); juce::Thread::sleep (10); }        // built-in sounds are made meanwhile
                save (*panel, folder.getChildFile ("synth-" + juce::String (name) + "-200.png"), 2.0f);
            }

        // The pages of the synth's modulation, which take turns in one place.
        if (auto* synth = dynamic_cast<ui::WavetableView*> (panel->body()))
            for (auto [name, source] : { std::pair ("curve", dsp::wavetable::source::lfo), std::pair ("macros", dsp::wavetable::source::macro), std::pair ("list", dsp::wavetable::source::velocity) })
            {
                synth->chip (source)->onChoose();
                panel->refresh();
                for (float scale : { 1.0f, 2.0f }) save (*panel, folder.getChildFile ("synth-" + juce::String (name) + juce::String (scale == 1.0f ? "" : "-200") + ".png"), scale);
            }
    }

    return 0;
}

int saveFaces (const juce::File& folder, const juce::StringArray& ids)
{
    folder.createDirectory();
    return FaceShots { settingsFor, playThrough, [&] (juce::Component& c, const juce::String& name, float scale) { save (c, folder.getChildFile (name + ".png"), scale); }, handlePendingMessages }.saveAll (ids);
}

/** While they play, which is when their drawings move. */
int measureDevices (const juce::StringArray& ids)
{
    UiFixture ui { "track.add('Main')" };
    auto& view = *ui.view;
    view.setSize (1600, 1000);
    view.views().open (ui::View::sound);
    std::cout << juce::String().paddedRight (' ', 44) << "   median      95%      max\n";

    for (auto& type : devices::catalog())
    {
        const auto id = std::string (type.id);
        if (! ids.isEmpty() && ! ids.contains (juce::String (id))) continue;
        const auto made = ui.session.run ("t = track.add('" + id + "')\nd = device.add(t, '" + id + "')\n" + settingsFor (id), {});
        if (! made) { std::cerr << id << ": " << made.error().message << "\n"; return 1; }
        const int device = made->bindings.at ("d").number;
        view.state().selectTrack (made->bindings.at ("t").number);
        devices::waitForSamples (ui.session.project().edit());

        auto& panel = *dynamic_cast<ui::DevicesView&> (*view.views().pane (ui::View::sound)).panel (device);
        ui::ShownDevice shown (view.state(), device);
        juce::Random random (3);
        int position = 0;
        const auto play = [&] { playThrough (shown, random, position); position += 1200; };
        view.state().transport.play();
        panel.refresh();
        Painter painter (panel, 2.0f);
        painter.paint (panel.getLocalBounds());
        measure (id.c_str(), 60, painter, [&] { return panel.getLocalBounds(); }, [&] (int) { panel.refresh(); }, play);

        ui::DeviceFrame frame (view.state(), *view.state().scene.device (device));

        // What kept pictures save, in the display that moves most.
        if (auto* history = UiFixture::find<ui::CompressorHistory> (frame))
        {
            Painter moving (*history, 2.0f);
            const auto all = [&] { return history->getLocalBounds(); };
            measure ("history of the compressor", 60, moving, all, [] (int) {});
            measure ("history of the compressor, nothing kept", 60, moving, all, [&] (int) { history->resized(); });
        }

        for (auto page : { ui::Page::simple, ui::Page::full })
        {
            frame.setPage (page);
            frame.refresh();
            Painter window (frame, 2.0f);
            window.paint (frame.getLocalBounds());
            measure ((id + (page == ui::Page::simple ? ", simple page" : ", full page")).c_str(), 60, window, [&] { return frame.getLocalBounds(); }, [&] (int) { frame.refresh(); }, play);

            // What a frame costs while the song plays: only what the frame has marked is painted.
            PaintMarks marks (frame);
            measure ((id + (page == ui::Page::simple ? ", simple, one frame" : ", full, one frame")).c_str(), 60, window, [&] { return marks.take(); }, [&] (int) { frame.refresh(); }, [&] { juce::Thread::sleep (8); play(); });
        }
        view.state().transport.stop();
    }

    return 0;
}

/** Each part of the window by itself, painted whole. */
int measureAreas()
{
    UiFixture ui { demoSong };
    if (! ui.problem.empty()) { std::cerr << ui.problem << "\n"; return 1; }
    auto& view = *ui.view;
    view.setSize (1600, 1000);
    view.state().selectTrack (9);

    for (const float scale : { 1.0f, 2.0f })
    {
        std::cout << "\nat " << scale << "x\n" << juce::String().paddedRight (' ', 44) << "   median      95%      max\n";
        const auto time = [&] (const char* name, juce::Component& c)
        {
            Painter painter (c, scale);
            painter.paint (c.getLocalBounds());
            measure (name, 80, painter, [&] { return c.getLocalBounds(); }, [] (int) {});
        };

        for (const auto& [name, editor] : { std::pair { "steps", ui::View::steps }, std::pair { "notes", ui::View::notes }, std::pair { "mixer", ui::View::mixer } })
        {
            view.views().open (editor);
            time (name, *view.views().pane (editor));
        }

        time ("track list and timeline", view.song());
        time ("whole window", view);

        Painter window (view, scale);
        const auto all = [&] { return view.getLocalBounds(); };
        measure ("edge above the editors dragged", 80, window, all, [&] (int i)
        {
            view.views().change ([&] (auto& l) { l.group (ui::View::mixer)->size = 380 + i; });
            view.frameClock().tick (1.0);
        });
        measure ("another tab in front", 80, window, all, [&] (int i) { view.views().open (i % 2 == 0 ? ui::View::steps : ui::View::notes); });
    }

    return 0;
}

/** The time from choosing a preset until enough of it is made to be heard, for all of them, and for some whose
    example was made before the program started. */
int measureAuditions()
{
    std::vector<std::pair<double, std::string>> times;

    for (auto& p : presets::all())
    {
        if (! presets::missingSound (p).empty()) continue;
        const auto start = juce::Time::getMillisecondCounterHiRes();
        std::size_t made = 0;
        const auto status = commands::auditionPreset (p, [&] (auto left, auto) { made += left.size(); return made < 2400; });
        if (! status) { std::cerr << p.name << ": " << status.error().message << "\n"; return 1; }
        times.emplace_back (juce::Time::getMillisecondCounterHiRes() - start, p.device + "/" + p.name);
    }

    const auto folder = juce::File::createTempFile ("examples");
    double slowest = 0;
    int numMade = 0;
    for (auto& kind : library::soundKinds())
    {
        auto sounds = library::Catalog::get().search ({}, kind.id);
        if (sounds.size() > 3) sounds.resize (3);
        for (auto& e : sounds)
            if (const auto preset = library::Catalog::get().presetOf (e.id))
            {
                const ui::MadePhrases::Wanted wanted { e.id, *preset, {} };
                { ui::MadePhrases phrases (folder); (void) phrases.make (wanted); }
                ui::MadePhrases phrases (folder);
                const auto start = juce::Time::getMillisecondCounterHiRes();
                if (phrases.load (wanted) == nullptr) continue;
                slowest = std::max (slowest, juce::Time::getMillisecondCounterHiRes() - start);
                ++numMade;
            }
    }
    folder.deleteRecursively();
    std::cout << numMade << " examples made ahead, read again within " << slowest << " ms\n";
    std::ranges::sort (times, std::greater());
    std::cout << times.size() << " presets, half of them within " << times[times.size() / 2].first << " ms, " << std::ranges::count_if (times, [] (auto& t) { return t.first > 250; }) << " over 250 ms. The slowest:\n";
    for (std::size_t i = 0; i < std::min<std::size_t> (8, times.size()); ++i) std::cout << "  " << times[i].first << " ms  " << times[i].second << "\n";
    return 0;
}

int saveMixerShots (const juce::File& folder)
{
    folder.createDirectory();
    MixerShots::saveAll ([&] (juce::Component& c, const juce::String& name, float scale) { save (c, folder.getChildFile (name + ".png"), scale); });
    return 0;
}

/** Only what each frame marks is painted, as a window does. */
int measureMixer()
{
    juce::String script;
    for (int t = 1; t <= 100; ++t)
        script << "t" << t << "x = track.add('Track " << t << "')\ndevice.add(t" << t << "x, 'compressor')\ndevice.add(t" << t << "x, 'eq')\n";
    script << "r = track.add('Reverb')\ndevice.add(r, 'reverb')\n";
    for (int t = 1; t <= 100; t += 2) script << "send.add(t" << t << "x, to=r, level=-12dB)\n";
    UiFixture ui { script.toStdString() };
    if (! ui.problem.empty()) { std::cerr << ui.problem << "\n"; return 1; }
    auto& view = *ui.view;
    auto& levels = view.state().levels;
    view.setSize (1600, 1000);
    view.views().open (ui::View::mixer);
    view.views().maximize (ui::View::mixer, true);
    auto& mixer = dynamic_cast<ui::MixerView&> (*view.views().pane (ui::View::mixer));

    for (const float scale : { 1.0f, 2.0f })
        for (const auto width : { ui::StripWidth::narrow, ui::StripWidth::normal })
        {
            ui::MixerChoices choices;
            choices.width = width;
            mixer.setChoices (choices);
            std::cout << "\nat " << scale << "x, strips of " << (int) width << "\n" << juce::String().paddedRight (' ', 44) << "   median      95%      max\n";
            Painter painter (mixer, scale);
            painter.paint (mixer.getLocalBounds());
            PaintMarks marks (mixer);
            Times update { "frame with every meter moving, update", {} }, paint { "frame with every meter moving, paint", {} };

            for (int i = 0; i < 120; ++i)
            {
                const double now = 10.0 + i / 60.0;
                for (int t = 1; t <= 101; ++t)
                {
                    const float level = -14.0f + 11.0f * (float) std::sin (i * 0.31 + t);
                    levels.hear (t, { level, level - 1.5f }, now);
                }
                update.values.push_back (milliseconds ([&] { for (auto& t : view.state().scene.trackList()) if (auto* s = mixer.strip (t.number)) s->showLevels(); }));

                // One pass for all that was marked, clipped to it.
                const auto marked = marks.take();
                paint.values.push_back (milliseconds ([&]
                {
                    // In the pixels of the screen, as a window gets it.
                    auto pixels = marked;
                    pixels.transformAll (juce::AffineTransform::scale (scale));
                    juce::Graphics g (painter.image);
                    g.reduceClipRegion (pixels);
                    g.addTransform (juce::AffineTransform::scale (scale));
                    mixer.paintEntireComponent (g, true);
                }));
            }

            update.print();
            paint.print();
            measure ("whole mixer", 40, painter, [&] { return mixer.getLocalBounds(); }, [] (int) {});
            if (! ui.session.beginGesture ("Level")) return 1;
            measure ("fader drag", 30, painter, [&] { return mixer.strip (1)->getBounds(); }, [&] (int i) { (void) ui.session.updateGesture ({ { { Kind::track, 1 }, "vol", std::to_string (-i) } }); });
            ui.session.cancelGesture();
        }

    return 0;
}

int saveSoundShots (const juce::File& folder)
{
    folder.createDirectory();
    SoundShots::saveAll ([&] (juce::Component& c, const juce::String& name, float scale) { save (c, folder.getChildFile (name + ".png"), scale); });
    return 0;
}

int saveSongShots (const juce::File& folder)
{
    folder.createDirectory();
    SongShots ([&] (juce::Component& c, const juce::String& name) { save (c, folder.getChildFile (name + ".png"), 1.0f); }).saveAll();
    return 0;
}

int saveSizeShots (const juce::File& folder)
{
    folder.createDirectory();
    SizeShots::saveAll ([&] (juce::Component& c, const juce::String& name, float scale) { save (c, folder.getChildFile (name + ".png"), scale); });
    return 0;
}

int saveShots (const juce::File& folder)
{
    folder.createDirectory();
    UiFixture ui { demoSong };
    if (! ui.problem.empty()) { std::cerr << ui.problem << "\n"; return 1; }

    {
        PartsPage parts;
        for (const float scale : { 1.0f, 1.25f, 1.5f, 2.0f }) save (parts, folder.getChildFile ("parts-" + juce::String (juce::roundToInt (scale * 100.0f)) + ".png"), scale);
        LookPage look;
        for (const float scale : { 1.0f, 1.25f, 1.75f, 2.0f }) save (look, folder.getChildFile ("look-" + juce::String (juce::roundToInt (scale * 100.0f)) + ".png"), scale);
    }

    auto& view = *ui.view;
    auto& w = view.state();
    view.setSize (1600, 1000);
    view.song().viewState().axis = { 57.0 * 15360 / view.song().timeline().getWidth(), 0.0 };
    view.song().viewState().folded[8] = true;
    view.song().refresh();
    ui.transport.setPosition (15360 * 26 + 3840 * 2);
    view.frameClock().tick (1.0);
    const auto* beat = w.scene.clipAt (1, 15360 * 25);
    w.selection.selectClip (beat->number, 8, 1);
    save (view, folder.getChildFile ("main.png"));

    view.song().viewState().folded.clear();
    view.song().refresh();
    save (view, folder.getChildFile ("group-open.png"));

    if (const auto done = ui.session.run (R"(automation.set(t9.vol, '1=-60dB 5=-9.8dB 29=-9.8dB~.6 33=-24dB_ 34=-9.8dB 53=-9.8dB~-.4 57=-60dB')
f = device.add(t9, 'filter')
automation.set(f.cutoff, '1=300Hz~.4 9=6kHz_ 17=900Hz 25=9kHz~-.7 33=1.2kHz 57=4kHz')
automation.set(master.vol, '1=0dB 53=0dB~.3 57=-60dB'))", {}); ! done) { std::cerr << done.error().message << "\n"; return 1; }
    view.song().viewState().folded[8] = true;
    view.song().toggleAutomation (9);
    view.song().showAutomation ({ ui::trackRef (9), "pan" });
    view.song().toggleAutomation (ui::masterChannel);
    save (view, folder.getChildFile ("automation.png"));
    view.song().toggleAutomation (9);
    view.song().toggleAutomation (ui::masterChannel);
    view.song().viewState().folded.clear();
    view.song().refresh();

    w.selectTrack (9);
    view.views().open (ui::View::notes);
    save (view, folder.getChildFile ("notes-docked.png"));
    view.views().maximize (ui::View::notes, true);
    std::vector<ui::NoteKey> chord;
    for (auto& n : w.scene.pattern (w.selection.pattern())->notes.at (9)) if (n.start == 15360 * 2) chord.push_back ({ w.selection.pattern(), 9, n.start, n.pitch });
    w.selection.setNotes (chord);
    save (view, folder.getChildFile ("notes.png"));
    view.views().maximize (ui::View::notes, false);
    view.views().open (ui::View::mixer);
    save (view, folder.getChildFile ("mixer-docked.png"));
    view.views().maximize (ui::View::mixer, true);
    save (view, folder.getChildFile ("mixer.png"));
    view.views().maximize (ui::View::mixer, false);

    if (const auto p = ui.proposals.create ("## Hat rolls\nclip.unique('c" + std::to_string (beat->number) + "')\nnotes.add('c" + std::to_string (beat->number) + "', 'Hat closed: 4.75')\n"
                                            "## Louder beat\nt8.vol = -4", "Build tension into the second hook", "agent"); ! p) { std::cerr << p.error().message << "\n"; return 1; }
    w.selection.selectClip (beat->number, 8, 1);
    view.views().open (ui::View::steps);
    view.perform (ui::Action::showReview);
    view.proposals()->changes().step (1);
    save (view, folder.getChildFile ("review.png"));

    // What was done, with the script of one step.
    if (const auto done = ui.session.run ("## Hats\nt4.vol = -2dB\n## 808\nt8.vol = -1.5dB; t8.pan = 5", { "Balance the low end", "claude" }); ! done) std::cout << done.error().message << "\n";
    if (const auto done = ui.session.run ("t9.vol = -8dB", { "Rhodes up", "claude" }); ! done) std::cout << done.error().message << "\n";
    if (const auto done = ui.session.run ("t9.pan = -12", { "Pan" }); ! done) std::cout << done.error().message << "\n";
    juce::ignoreUnused (ui.session.undo());
    view.perform (ui::Action::showHistory);
    test::UiFixture::click (view.history()->steps(), { 60, 90 });
    save (view, folder.getChildFile ("history.png"));
    for (auto v : { ui::View::proposals, ui::View::history }) view.views().close (v);
    ShellShots::saveAll (drumLoop(), [&] (juce::Component& c, const juce::String& name, float scale) { save (c, folder.getChildFile (name + ".png"), scale); });
    OpenShots::saveAll ([&] (juce::Component& c, const juce::String& name, float scale) { save (c, folder.getChildFile (name + ".png"), scale); });
    saveSoundShots (folder);
    if (const int failed = saveDeviceShots (ui, folder); failed != 0) return failed;

    PanelShots panels (drumLoop(), [&] (juce::Component& c, const juce::String& name) { save (c, folder.getChildFile (name + ".png")); }, []
    {
        for (int i = 0; i < 20; ++i)
        {
            juce::Thread::sleep (5);
            handlePendingMessages();
        }
    });
    return panels.saveAll() ? 0 : 1;
}
}
}

int main (int argc, char** argv)
{
    daw::MessageThread messageThread;
    if (argc == 3 && juce::String (argv[1]) == "shots") return daw::test::saveShots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    if (argc == 3 && juce::String (argv[1]) == "roll") { daw::test::RollShots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2])).saveAll(); return 0; }
    if (argc == 3 && juce::String (argv[1]) == "sizes") return daw::test::saveSizeShots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    if ((argc == 2 || argc == 3) && juce::String (argv[1]) == "hand") return daw::test::measureByHand (argc == 3 ? argv[2] : "");
    if (argc == 3 && juce::String (argv[1]) == "sound") return daw::test::saveSoundShots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    if (argc == 3 && juce::String (argv[1]) == "song") return daw::test::saveSongShots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    if (argc == 2 && juce::String (argv[1]) == "auditions") return daw::test::measureAuditions();
    if (argc == 2 && juce::String (argv[1]) == "kit") return daw::test::measureKit();
    if (argc >= 3 && juce::String (argv[1]) == "faces") return daw::test::saveFaces (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]), juce::StringArray (argv + 3, argc - 3));
    if (argc >= 2 && juce::String (argv[1]) == "devices") return daw::test::measureDevices (juce::StringArray (argv + 2, argc - 2));
    if (argc >= 3 && juce::String (argv[1]) == "chords") return daw::test::saveInstrumentFaces (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]), argc > 3 ? argv[3] : "", daw::test::settingsFor);
    if (argc == 2 && juce::String (argv[1]) == "chords") return daw::test::measureFaces (daw::test::settingsFor);
    if (argc == 2 && juce::String (argv[1]) == "areas") return daw::test::measureAreas();
    if (argc == 2 && juce::String (argv[1]) == "mixer") return daw::test::measureMixer();
    if (argc == 3 && juce::String (argv[1]) == "mixer") return daw::test::saveMixerShots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    if (argc == 2 && juce::String (argv[1]) == "autosave") return daw::test::measureAutosave();
    return daw::test::runBenchmark();
}
