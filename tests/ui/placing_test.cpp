#include "LibraryFixture.h"
#include "audio/FileAnalysis.h"

using namespace daw;
using namespace daw::test;
using placing::Place;
using Where = Place::Where;
using Shape = placing::Plan::Shape;

namespace
{
/** Drums with a kick and a snare, a bass with notes, an audio track and an empty one. */
const std::string song = "k = track.add('Kick')\ndevice.add(k, 'drum', preset='Clean Kick')\n"
                         "s = track.add('Snare')\ndevice.add(s, 'drum', preset='Crack Snare')\nd = track.group('Drums', [k, s])\n"
                         "b = track.add('Bass')\ndevice.add(b, 'bass808', preset='Clean 808')\nclip.add(b, at=1, len=1bar, notes='C2@1')\n"
                         "a = track.add('Vocals')\ntrack.add('Empty')\n";

struct Song : LibraryFixture
{
    LibraryItem synth = sound ("Glass Bell"), drum = sound ("Crack Snare"), reverb = sound ("reverb"), loop, notes;
    int drums = 0, kick = 0, bass = 0, vocals = 0, empty = 0;

    Song() : LibraryFixture (song)
    {
        for (auto& t : w().scene.trackList())
        {
            if (t.name == "Drums") drums = t.number;
            if (t.name == "Kick") kick = t.number;
            if (t.name == "Bass") bass = t.number;
            if (t.name == "Vocals") vocals = t.number;
            if (t.name == "Empty") empty = t.number;
        }
        run ("audio.add(t" + std::to_string (vocals) + ", '" + folder.getChildFile ("Snares/snare_tight.wav").getFullPathName().toStdString() + "', at=9)");
        loop = LibraryItem::of (folder.getChildFile ("Loops/keys_loop_120_Fm.wav"));
        loop.seconds = 2;
    }

    placing::Plan at (const LibraryItem& item, Where where, int track, int below = 0)     { return placing::plan (w(), { item }, { where, track, 0, 0, 0, below }); }
};
}

TEST_CASE_METHOD (Song, "each place says what happens to each thing that is dropped there", "[ui][library][placing]")
{
    // Between the rows
    CHECK (at (synth, Where::below, bass).words == "New track: Glass Bell");
    CHECK (at (drum, Where::below, bass).words == "New track: Crack Snare");
    CHECK (at (loop, Where::below, bass).shape == Shape::clip);
    CHECK_FALSE (at (reverb, Where::below, bass).isPossible());
    CHECK (at (reverb, Where::below, bass).words.startsWith ("Not here"));

    // On a header
    CHECK (at (synth, Where::header, bass).words == "Glass Bell replaces Clean 808, notes stay");
    CHECK (at (reverb, Where::header, bass).words == "Adds Reverb to Bass");
    CHECK (at (reverb, Where::header, drums).words == "Adds Reverb to all of Drums");
    CHECK (at (drum, Where::header, drums).words == "Adds Crack Snare to Drums");
    CHECK (at (drum, Where::header, kick).words == "Crack Snare replaces Clean Kick, hits stay");
    CHECK (at (synth, Where::header, drums).words == "New track: Glass Bell");
    CHECK (at (synth, Where::header, empty).words == "Glass Bell on Empty");

    // On a lane: sounds never replace anything there, and audio only joins audio.
    CHECK (at (synth, Where::lane, bass).words == "New track: Glass Bell");
    CHECK (at (loop, Where::lane, vocals).words == "keys_loop_120_Fm on Vocals");
    CHECK (at (loop, Where::lane, bass).words == "New track: keys_loop_120_Fm");
    CHECK (at (drum, Where::lane, kick).words == "Adds Crack Snare to Drums");

    // In Steps
    CHECK (at (drum, Where::steps, kick, drums).words == "Crack Snare replaces Clean Kick, hits stay");
    CHECK (at (drum, Where::steps, 0, drums).words == "Adds Crack Snare to Drums");
    CHECK_FALSE (at (synth, Where::steps, 0, drums).isPossible());

    // On the master only effects
    CHECK (at (reverb, Where::chain, masterChannel).words == "Adds Reverb to Master");
    CHECK_FALSE (at (synth, Where::chain, masterChannel).isPossible());
}

TEST_CASE_METHOD (Song, "every plan does what it says in one step that can be undone", "[ui][library][placing]")
{
    const auto before = content();
    for (auto* item : { &synth, &drum, &reverb, &loop })
        for (auto where : { Where::below, Where::header, Where::lane, Where::steps, Where::chain })
            for (int track : { drums, kick, bass, vocals, empty })
            {
                const auto plan = at (*item, where, track, drums);
                INFO (item->name << " " << (int) where << " t" << track << ": " << plan.words << "\n" << plan.script);
                CHECK (plan.words.isNotEmpty());
                if (! plan.isPossible()) { CHECK (plan.words.startsWith ("Not here: ")); continue; }

                const int tracks = numTracks();
                const auto clips = w().scene.clipList().size();
                REQUIRE (w().run (plan.label, plan.script));
                const bool isNewTrack = plan.words.startsWith ("New ") || plan.words == "Adds Crack Snare to Drums";
                CHECK (numTracks() == tracks + (isNewTrack ? 1 : 0));
                CHECK (w().scene.clipList().size() == clips + (plan.shape == Shape::clip ? 1u : 0u));
                if (plan.shape == Shape::clip)
                {
                    const auto& clip = *std::ranges::max_element (w().scene.clipList(), {}, &ClipItem::number);
                    CHECK (clip.start == plan.start);
                    CHECK (clip.end() - clip.start == plan.length);
                }

                REQUIRE (session.undo());
                CHECK (content() == before);
            }
}

TEST_CASE_METHOD (Song, "the clip that is shown while dragging is the one that lands", "[ui][library][placing]")
{
    auto& lanes = in<ArrangementCanvas>();
    const auto* row = lanes.layout.rowOf (vocals);
    REQUIRE (row != nullptr);
    REQUIRE (audio::analyze (loop.file));                       // as it is once it was heard
    for (const double tempo : { 60.0, 97.0, 120.0, 140.0 })
    {
        INFO (tempo);
        run ("song.tempo = " + std::to_string (tempo));
        for (bool isSynced : { false, true })
        {
            loop.isSynced = isSynced;
            const juce::Point<int> p { 40, row->y + 10 };
            const auto shown = lanes.dropAt (p, { loop });
            REQUIRE (shown);
            const auto done = w().run (shown->label, shown->script);
            REQUIRE (done);
            const auto* clip = w().scene.clip (done->bindings.at ("clip1").number);
            REQUIRE (clip != nullptr);
            CHECK (std::abs (shown->area.getX() - view->song().viewState().axis.toX (clip->start)) <= 1);
            CHECK (std::abs (shown->area.getWidth() - view->song().viewState().axis.pixels (clip->end() - clip->start)) <= 1);
            REQUIRE (session.undo());
        }
    }
}

TEST_CASE ("a loop dropped on the timeline comes in the song's tempo, and in its key with Sync", "[ui][library][placing]")
{
    LibraryFixture f;
    f.run ("song.tempo = 60");
    auto& lanes = f.in<ArrangementCanvas>();
    const auto loop = f.item ("keys_loop");

    SECTION ("on a track")
    {
        f.dropOn (lanes, { 4, 20 }, { loop });
        CHECK (f.clipsOn (1) == 1);
        CHECK (f.get ("c1.follow") == "on");
        CHECK (f.get ("c1.len") == "4");            // two seconds at 120

        // Another one on its second half cuts it, in the same step.
        auto& state = f.view->song().viewState();
        state.grid = notation::ticksPerBeat;
        f.dropOn (lanes, { state.axis.pixelAt (2 * notation::ticksPerBeat) + 1, 20 }, { loop });
        CHECK (f.clipsOn (1) == 2);
        CHECK (f.get ("c1.len") == "2");
        REQUIRE (f.session.undo());
        CHECK (f.get ("c1.len") == "4");
    }

    SECTION ("in the empty space")
    {
        const auto before = f.numTracks();
        f.dropOn (lanes, { 4, lanes.newTrackStrip().getCentreY() }, { loop });
        CHECK (f.numTracks() == before + 1);
        CHECK (f.clipsOn (3) == 1);
        CHECK (f.w().selection.track() == 3);
        REQUIRE (f.session.undo());
        CHECK (f.numTracks() == before);
    }

    SECTION ("and in its key")
    {
        f.run ("song.key = 'Am'");
        auto synced = loop;
        synced.isSynced = true;
        f.dropOn (lanes, { 4, 20 }, { synced });
        CHECK (f.get ("c1.follow") == "on");
        CHECK (f.get ("c1.len") == "2");             // 120 is 60 in double time, so it needn't be stretched
        CHECK (f.get ("c1.pitch") == "4st");           // its name says F minor
        REQUIRE (f.session.undo());
        CHECK (f.clipsOn (1) == 0);
    }

    SECTION ("only the part that was chosen")
    {
        auto half = loop;
        half.seconds = 2;
        half.part = { 1.0, 2.0 };
        f.dropOn (lanes, { 4, 20 }, { half });
        CHECK (f.get ("c1.offset") == "1s");
        CHECK (f.get ("c1.len") == "2");
    }
}

TEST_CASE ("whole bars land on a bar, unless the view is close enough to aim at a beat", "[ui][library][placing]")
{
    LibraryFixture f;
    f.run ("song.tempo = 120");
    auto& lanes = f.in<ArrangementCanvas>();
    auto& state = f.view->song().viewState();
    auto loop = f.item ("keys_loop");               // one bar
    const auto bar = f.w().scene.bar();

    const auto dropAtBeat = [&] (double pixelsPerBar, int beat)
    {
        state.axis.ticksPerPixel = (double) bar / pixelsPerBar;
        f.dropOn (lanes, { state.axis.pixelAt (bar + beat * notation::ticksPerBeat) + 1, 20 }, { loop });
        return std::ranges::max_element (f.w().scene.clipList(), {}, &ClipItem::number)->start;
    };

    CHECK (dropAtBeat (60, 1) == bar);
    REQUIRE (f.session.undo());
    CHECK (dropAtBeat (60, 3) == 2 * bar);
    REQUIRE (f.session.undo());
    CHECK (dropAtBeat (240, 1) == bar + notation::ticksPerBeat);
    REQUIRE (f.session.undo());

    // One that comes in the song's time, too.
    loop.isSynced = true;
    CHECK (dropAtBeat (60, 1) == bar);
    REQUIRE (f.session.undo());
    loop.isSynced = false;

    state.grid = notation::ticksPerBeat;
    CHECK (dropAtBeat (60, 1) == bar + notation::ticksPerBeat);
}

TEST_CASE ("a file dropped on a row of Steps replaces what it plays, and below the rows it becomes one", "[ui][library][placing]")
{
    LibraryFixture f ("k = track.add('Kick')\ndevice.add(k, 'drum', preset='Clean Kick')\ndevice.add(k, 'eq')\nd = track.group('Beat', [k])\nclip.add(d, at=1, len=1bar, notes='Kick: 1 2 3 4')\n");
    const int group = std::ranges::find (f.w().scene.trackList(), juce::String ("Beat"), &TrackItem::name)->number;
    const auto kick = std::ranges::find (f.w().scene.trackList(), juce::String ("Kick"), &TrackItem::name)->number;
    REQUIRE (group > 0);
    f.view->views().open (View::steps);
    f.w().selection.selectClip (1, group, 0);
    auto& steps = f.in<StepsCanvas>();
    const auto hits = f.get ("p1");

    CHECK (f.dropOn (steps, { 40, steps.rowHeight() / 2 }, { f.item ("kick_dusty_01") }).contains ("hits stay"));
    CHECK (f.instruments (kick) == std::vector<std::string> { "sampler" });
    CHECK (f.session.project().devicesOn (trackRef (kick)).size() >= 2);        // the equalizer stayed
    CHECK (f.get ("p1") == hits);

    // Another one goes into the same sampler.
    auto* sampler = f.session.project().devicesOn (trackRef (kick)).front();
    f.dropOn (steps, { 40, steps.rowHeight() / 2 }, { f.item ("snare_tight") });
    CHECK (f.session.project().devicesOn (trackRef (kick)).front() == sampler);
    CHECK (f.get ("d" + std::to_string (Project::numberOf (sampler->state)) + ".sample").find ("snare_tight.wav") != std::string::npos);

    const auto before = f.numTracks();
    CHECK (f.dropOn (steps, { 40, steps.rowHeight() + 4 }, { f.item ("snare_tight") }) == "Adds snare_tight to Beat");
    CHECK (f.numTracks() == before + 1);
    CHECK (f.w().scene.trackList().back().parent == group);
    REQUIRE (f.session.undo());
    CHECK (f.numTracks() == before);
}

TEST_CASE ("a sound added by hand is the same as one that a script adds", "[ui][library][sounds]")
{
    LibraryFixture byHand, byScript;
    auto& picker = byHand.pick ({ .what = PickerRequest::What::sound });
    picker.searchFor ("Glass Bell");
    REQUIRE (picker.sounds().chooseFirst (false));
    REQUIRE (picker.sounds().chosen()->name == "Glass Bell");
    const auto id = picker.sounds().chosen()->id();
    picker.addChosen (false);
    byScript.run ("sound.add('" + id + "')");
    CHECK (byHand.content() == byScript.content());
}

TEST_CASE ("what is dropped is selected and in view", "[ui][library]")
{
    std::string many;
    for (int i = 1; i <= 40; ++i) many += "track.add('T" + std::to_string (i) + "')\n";
    LibraryFixture f (many);
    auto& headers = f.in<TrackList>();
    f.dropOn (headers, { 60, headers.newTrackStrip().getCentreY() }, { f.item ("kick_dusty_01") });
    const int made = f.w().scene.trackList().back().number;
    CHECK (f.w().scene.trackList().size() == 41);
    CHECK (f.w().selection.track() == made);
    const auto* row = f.view->song().timeline().layout.rowOf (made);
    REQUIRE (row != nullptr);
    const int top = f.view->song().viewState().top();
    CHECK (row->y >= top);
    CHECK (row->bottom() <= top + headers.getHeight());
}
