#include "EngineFixture.h"
#include "UiFixture.h"
#include "commands/Query.h"
#include "devices/DevicePlugin.h"
#include "sampled/Packs.h"
#include "ui/browser/Placing.h"
#include "ui/support/Actions.h"

using namespace daw;
using namespace daw::ui;

namespace
{
/** The window with a browser that has a folder of sounds. */
struct BrowserFixture : test::UiFixture
{
    juce::File root = juce::File::createTempFile ("browser"), folder = root.getChildFile ("Pack");
    BrowserView::State state;
    juce::String said;
    library::SoundLibrary sounds { root.getChildFile ("cache") };
    SoundPlayer player { engine->getDeviceManager().deviceManager };

    explicit BrowserFixture (const std::string& script = "track.add('Kick')\ntrack.add('Bass')\n") : UiFixture (script)
    {
        INFO (problem);
        REQUIRE (problem.empty());
        for (auto* name : { "Kicks/kick_dusty_01.wav", "Kicks/kick_dusty_02.wav", "Snares/snare_tight.wav", "Loops/keys_loop_120_Fm.wav" }) addSound (name);
        sounds.setFolders ({ { folder } });
        sounds.waitUntilRead();
        makeView();
    }

    ~BrowserFixture()
    {
        view.reset();
        root.deleteRecursively();
    }

    void makeView()
    {
        view.reset();
        MainView::Host host;
        host.browser.emplace (BrowserView::Host { sounds, player, state, {}, {} });
        view = std::make_unique<MainView> (session, transport, std::move (host));
        view->setVisible (true);        // only what is visible can be dropped on
        view->state().onProblem = [this] (juce::String text) { said = text; };
    }

    juce::File addSound (const juce::String& name)
    {
        const auto file = folder.getChildFile (name);
        REQUIRE (file.getParentDirectory().createDirectory());
        test::writeConstant (file, 0.5f, 88200);        // two seconds
        return file;
    }

    BrowserView& browser()      { return *view->library(); }

    int rowOf (const juce::String& text)
    {
        const auto& rows = browser().contents().rows();
        const auto found = std::find_if (rows.begin(), rows.end(), [&] (auto& r) { return r.text == text; });
        INFO (text);
        REQUIRE (found != rows.end());
        return (int) (found - rows.begin());
    }

    bool lists (const juce::String& text)
    {
        const auto& rows = browser().contents().rows();
        return std::any_of (rows.begin(), rows.end(), [&] (auto& r) { return r.text == text; });
    }

    void open (const juce::String& branch)      { browser().contents().toggle (browser().contents().rows()[(std::size_t) rowOf (branch)]); browser().rows().updateContent(); }

    BrowserItem item (const juce::String& search)
    {
        browser().searchFor (search);
        const auto found = browser().contents().itemAt (0);
        REQUIRE (found);
        return *found;
    }

    /** Lets go of items over a point of a view. */
    void dropOn (juce::Component& c, juce::Point<int> p, BrowserItems items)
    {
        const juce::var dragged (new DraggedItems (std::move (items)));
        juce::DragAndDropTarget::SourceDetails details (dragged, &browser(), view->getLocalPoint (&c, p));
        REQUIRE (view->isInterestedInDragSource (details));
        view->itemDragMove (details);
        view->itemDropped (details);
        INFO (said);
        CHECK (said.isEmpty());
    }

    std::vector<std::string> instruments (int track)
    {
        std::vector<std::string> found;
        for (auto* plugin : session.project().devicesOn (trackRef (track)))
            if (auto* device = dynamic_cast<devices::DevicePlugin*> (plugin); device != nullptr && plugin->isSynth()) found.emplace_back (device->type()->id);
        return found;
    }

    int clipsOn (int track)
    {
        const auto& clips = view->state().scene.clipList();
        return (int) std::count_if (clips.begin(), clips.end(), [&] (auto& c) { return c.owner == track; });
    }

    template <typename View> View& find()
    {
        View* found = nullptr;
        const std::function<void (juce::Component&)> look = [&] (juce::Component& c)
        {
            if (auto* v = dynamic_cast<View*> (&c)) found = v;
            for (auto* child : c.getChildren()) if (found == nullptr) look (*child);
        };
        look (*view);
        REQUIRE (found != nullptr);
        return *found;
    }

    std::string get (const std::string& text)
    {
        const auto done = commands::read (session, text, {});
        return done ? done->substr (done->find ('=') + 1) : "error: " + done.error().message;
    }
};
}

TEST_CASE ("the browser lists sounds by type and by folder", "[ui][browser]")
{
    BrowserFixture f;
    CHECK (f.lists ("Kicks"));
    CHECK (f.lists ("Loops"));
    CHECK (f.lists ("Pack"));
    CHECK_FALSE (f.lists ("kick_dusty_01"));

    f.open ("Kicks");
    CHECK (f.lists ("kick_dusty_01"));
    CHECK_FALSE (f.lists ("snare_tight"));
    f.open ("Kicks");
    CHECK_FALSE (f.lists ("kick_dusty_01"));

    f.open ("Instruments");
    CHECK (f.lists ("Sampler"));
    f.open ("Effects");
    CHECK (f.lists ("Reverb"));

    // What the effects are for stands over them, and can't be selected.
    const auto& rows = f.browser().contents().rows();
    const int heading = f.rowOf ("Dynamics");
    REQUIRE (rows[(std::size_t) heading].type == BrowserRow::Type::heading);
    CHECK (rows[(std::size_t) heading + 1].text == "Compressor");
    f.browser().rows().selectRow (heading - 1);
    f.browser().rows().keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    CHECK (f.browser().rows().getSelectedRow() == heading + 1);

    SECTION ("branches stay open when another project is shown")
    {
        f.makeView();
        CHECK (f.lists ("Sampler"));
    }
}

TEST_CASE ("searching finds sounds, devices and presets, and Escape goes back", "[ui][browser]")
{
    BrowserFixture f;
    f.browser().searchFor ("kick");
    CHECK (f.lists ("kick_dusty_01"));
    CHECK_FALSE (f.lists ("snare_tight"));

    const auto& rows = f.browser().contents().rows();
    CHECK (std::any_of (rows.begin(), rows.end(), [] (auto& r) { return r.preset != nullptr; }));

    // An effect is found by what people call it
    f.browser().searchFor ("bitcrusher");
    CHECK (f.lists ("Crush"));

    f.browser().searchFor ("dusty kik");
    CHECK (f.browser().contents().searchedInstead() == "dusty kick");
    CHECK (f.lists ("kick_dusty_02"));

    f.browser().searchFor ("zzzzqqqq");
    CHECK (f.browser().contents().rows().empty());

    CHECK (f.browser().stepBack());
    CHECK (f.lists ("Sounds"));
    CHECK_FALSE (f.browser().stepBack());
}

TEST_CASE ("groups of the tree stand apart, and the arrow keys step over the space", "[ui][browser]")
{
    BrowserFixture f;
    auto& list = f.browser().rows();
    const int first = f.rowOf ("Instruments");
    REQUIRE (f.browser().contents().rows()[(std::size_t) first - 1].type == BrowserRow::Type::gap);

    list.selectRow (first - 2);
    list.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    CHECK (list.getSelectedRow() == first);
    list.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
    CHECK (list.getSelectedRow() == first - 2);

    // The space covers its row, which would be selected by a click otherwise.
    auto* model = list.getListBoxModel();
    const std::unique_ptr<juce::Component> cover (model->refreshComponentForRow (first - 1, false, nullptr));
    CHECK (cover != nullptr);
    CHECK (model->refreshComponentForRow (first, false, nullptr) == nullptr);
}

TEST_CASE ("chips narrow a search to sounds of one type, tempo or key", "[ui][browser]")
{
    BrowserFixture f;
    auto& tree = f.browser().contents();
    REQUIRE (! tree.suggestions().types.empty());
    CHECK (tree.suggestions().types.front() == "kick");

    tree.query.type = "kick";
    tree.rebuild();
    CHECK (tree.rows().size() == 2);
    CHECK (std::find (tree.suggestions().types.begin(), tree.suggestions().types.end(), "kick") == tree.suggestions().types.end());

    tree.query = {};
    tree.query.key = MusicalKey::parse ("Fm");
    tree.rebuild();
    REQUIRE (tree.rows().size() == 1);
    CHECK (tree.rows().front().text == "keys_loop_120_Fm");
}

TEST_CASE ("a sound dropped on a step row replaces what the row plays in one step", "[ui][browser]")
{
    BrowserFixture f ("k = track.add('Kick')\ndevice.add(k, 'drum')\ndevice.add(k, 'eq')\nclip.add(k, at=1, len=1bar)\n");
    const auto sound = f.item ("kick_dusty_01");
    auto& steps = f.find<StepsCanvas>();
    REQUIRE (f.instruments (1) == std::vector<std::string> { "drum" });

    f.dropOn (steps, { 40, StepLayout::lowRow / 2 }, { sound });
    CHECK (f.instruments (1) == std::vector<std::string> { "sampler" });
    CHECK (f.session.project().devicesOn (trackRef (1)).size() >= 2);        // the equalizer stayed

    auto* sampler = f.session.project().devicesOn (trackRef (1)).front();
    const auto device = "d" + std::to_string (Project::numberOf (sampler->state));
    CHECK (f.get (device + ".sample").find ("kick_dusty_01.wav") != std::string::npos);

    // Another one goes into the same sampler.
    f.dropOn (steps, { 40, StepLayout::lowRow / 2 }, { f.item ("snare_tight") });
    CHECK (f.session.project().devicesOn (trackRef (1)).front() == sampler);
    CHECK (f.get (device + ".sample").find ("snare_tight.wav") != std::string::npos);

    REQUIRE (f.session.undo());
    REQUIRE (f.session.undo());
    CHECK (f.instruments (1) == std::vector<std::string> { "drum" });
}

TEST_CASE ("sounds dropped below the step rows become rows", "[ui][browser]")
{
    BrowserFixture f ("k = track.add('Kick')\ng = track.group('Beat', [k])\nclip.add(g, at=1, len=1bar)\n");
    auto& steps = f.find<StepsCanvas>();
    const auto before = f.session.project().tracks().size();
    f.dropOn (steps, { 40, StepLayout::usualRow + 4 }, { f.item ("snare_tight"), f.item ("kick_dusty_02") });
    CHECK (f.session.project().tracks().size() == before + 2);
    REQUIRE (f.session.undo());
    CHECK (f.session.project().tracks().size() == before);
}

TEST_CASE ("a loop dropped on the timeline becomes a clip in the song's tempo", "[ui][browser]")
{
    BrowserFixture f;
    REQUIRE (f.session.run ("song.tempo = 60", {}));
    auto& lanes = f.find<ArrangementCanvas>();
    const auto loop = f.item ("keys_loop");

    SECTION ("on a track")
    {
        f.dropOn (lanes, { 4, 20 }, { loop });
        REQUIRE (f.view->library() != nullptr);
        CHECK (f.clipsOn (1) == 1);
        CHECK (f.get ("c1.follow") == "on");
        CHECK (f.get ("c1.len") == "4");            // two seconds at 120

        // Another one on its second half cuts it, in the same step.
        const auto& state = f.view->song().viewState();
        f.dropOn (lanes, { state.axis.pixelAt (2 * notation::ticksPerBeat) + 1, 20 }, { loop });
        CHECK (f.clipsOn (1) == 2);
        CHECK (f.get ("c1.len") == "2");
        REQUIRE (f.session.undo());
        CHECK (f.get ("c1.len") == "4");
    }

    SECTION ("in the empty space")
    {
        const auto before = f.session.project().tracks().size();
        f.dropOn (lanes, { 4, lanes.getHeight() - 10 }, { loop });
        CHECK (f.session.project().tracks().size() == before + 1);
        CHECK (f.clipsOn (3) == 1);
        REQUIRE (f.session.undo());
        CHECK (f.session.project().tracks().size() == before);
    }

    SECTION ("and in its key, when Sync is on")
    {
        REQUIRE (f.session.run ("song.key = 'Am'", {}));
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

TEST_CASE ("devices and presets go where they can be used", "[ui][browser]")
{
    BrowserFixture f ("k = track.add('Kick')\ndevice.add(k, 'drum')\ntrack.group('Beat', [k])\n");
    auto& headers = f.find<TrackList>();
    const auto groupRow = juce::Point<int> (20, 10), kickRow = juce::Point<int> (20, ArrangementState::trackHeight + 60);

    BrowserItem reverb { BrowserItem::Kind::device, "Reverb" };
    reverb.device = "reverb";
    BrowserItem synth { BrowserItem::Kind::device, "Synth" };
    synth.device = "wavetable";
    synth.isInstrument = true;

    CHECK (headers.dropAt (groupRow, { reverb }));

    const auto inGroup = headers.dropAt (groupRow, { synth });       // a group has no instrument, but its tracks do
    REQUIRE (inGroup);
    const auto before = f.session.project().tracks().size();
    REQUIRE (f.session.run (inGroup->script.toStdString(), {}));
    CHECK (f.session.project().tracks().size() == before + 1);
    REQUIRE (f.session.undo());

    const auto drop = headers.dropAt (kickRow, { synth });
    REQUIRE (drop);
    REQUIRE (f.session.run (drop->script.toStdString(), {}));
    CHECK (f.instruments (1) == std::vector<std::string> { "wavetable" });
}

TEST_CASE ("a sound added by hand is the same as one that a script adds", "[ui][browser][sounds]")
{
    BrowserItem bell { BrowserItem::Kind::preset, "Glass Bell" };
    bell.device = "wavetable";
    bell.isInstrument = true;

    BrowserFixture byHand, byScript;
    const auto script = placing::onNewTracks (byHand.view->state(), { bell });
    REQUIRE (script);
    REQUIRE (placing::run (byHand.view->state(), "Add Glass Bell", *script));
    REQUIRE (byScript.session.run ("sound.add('Glass Bell')", {}));

    const auto text = [] (BrowserFixture& f)
    {
        auto copy = f.session.project().edit().state.createCopy();
        copy.removeChild (copy.getChildWithName (ids::project), nullptr);
        copy.removeProperty (te::IDs::lastSignificantChange, nullptr);
        copy.removeProperty (te::IDs::projectID, nullptr);
        copy.removeProperty (te::IDs::creationTime, nullptr);
        return copy.toXmlString();
    };
    CHECK (text (byHand) == text (byScript));
}

TEST_CASE ("files from outside can be dropped, and folders join the browser", "[ui][browser]")
{
    BrowserFixture f;
    auto& lanes = f.find<ArrangementCanvas>();
    const auto file = f.folder.getChildFile ("Snares/snare_tight.wav").getFullPathName();
    const auto at = f.view->getLocalPoint (&lanes, juce::Point<int> (4, 20));

    CHECK_FALSE (f.view->isInterestedInFileDrag ({ "/somewhere/letter.txt" }));
    REQUIRE (f.view->isInterestedInFileDrag ({ file }));
    f.view->fileDragMove ({ file }, at.x, at.y);
    f.view->filesDropped ({ file }, at.x, at.y);
    CHECK (f.clipsOn (1) == 1);

    const auto other = f.root.getChildFile ("More");
    REQUIRE (other.createDirectory());
    REQUIRE (f.view->isInterestedInFileDrag ({ other.getFullPathName() }));
    f.view->filesDropped ({ other.getFullPathName() }, 40, 400);
    REQUIRE (f.sounds.folders().size() == 2);
    CHECK_FALSE (f.sounds.folders().back().mayAgentsUse);        // not until the user says so
}

TEST_CASE ("previews follow the song's tempo and key", "[ui][browser]")
{
    BrowserFixture f;
    REQUIRE (f.session.run ("song.tempo = 60\nsong.key = Am", {}));
    BrowserItem loop;
    loop.facts.tempo = 120;
    loop.facts.key = MusicalKey::parse ("Fm");
    const auto& w = f.view->state();

    const auto synced = requestFor (w, loop, true, 0);
    CHECK (synced.stretch == 2.0);
    CHECK (synced.pitch == 4);                                  // up to A, not down eight

    const auto plain = requestFor (w, loop, false, 0);
    CHECK (plain.stretch == 1.0);
    CHECK (plain.pitch == 0);

    // A major key fits its relative minor as it is.
    loop.facts.key = MusicalKey::parse ("C");
    CHECK (requestFor (w, loop, true, 0).pitch == 0);
}

TEST_CASE ("the library is open at first where there is room, and then stays as it was left", "[ui][browser]")
{
    BrowserFixture f;
    CHECK (f.browser().isVisible());
    f.view->setSize (1100, 700);
    CHECK_FALSE (f.browser().isVisible());

    f.view->perform (Action::toggleBrowser);
    CHECK (f.browser().isVisible());
    f.view->setSize (1600, 1000);
    CHECK (f.browser().isVisible());
    f.view->setSize (1100, 700);
    CHECK (f.browser().isVisible());
    f.view->perform (Action::toggleBrowser);
    CHECK_FALSE (f.browser().isVisible());
    f.view->setSize (1600, 1000);
    CHECK_FALSE (f.browser().isVisible());
}

TEST_CASE ("the browser says that files of the project are missing", "[ui][browser]")
{
    BrowserFixture f;
    auto& tree = f.browser().contents();
    tree.setProjectFiles ({ f.root.getChildFile ("gone.wav"), f.root.getChildFile ("also gone.wav") }, 2);
    tree.rebuild();
    REQUIRE (tree.rows().front().type == BrowserRow::Type::missing);
    CHECK (tree.rows().front().text == "2 files missing");
    CHECK_FALSE (tree.itemAt (0));
}

TEST_CASE ("presets are listed by category, and choosing one plays it without a trace in the project", "[ui][browser][presets]")
{
    BrowserFixture f;
    f.state.openBranches = { "presets", "presets/bass", "presets/brass" };
    f.makeView();
    const auto& rows = f.browser().contents().rows();
    const auto brass = f.rowOf ("Brass"), horns = f.rowOf ("Soft Horns");
    REQUIRE (brass >= 0);
    REQUIRE (horns > brass);
    CHECK (rows[(std::size_t) brass].detail.getIntValue() == 8);
    CHECK (std::ranges::none_of (rows, [] (auto& r) { return r.text == "Clean 808"; }));        // basses are many, so their kinds are closed
    CHECK (f.rowOf ("808") > 0);

    const auto before = f.session.project().edit().state.toXmlString();
    const auto revision = f.session.revision();
    f.browser().rows().selectRow (horns);
    CHECK (f.player.isPlaying());
    f.player.finishLoading();
    CHECK (f.session.revision() == revision);
    CHECK (f.session.project().edit().state.toXmlString() == before);
    f.player.stop();
}

TEST_CASE ("a track that is made for a sound is current, so that what is chosen next goes there", "[ui][browser]")
{
    BrowserFixture f;
    auto& headers = f.find<TrackList>();
    CHECK (f.view->state().selection.track() == 1);
    f.dropOn (headers, { 60, headers.getHeight() - 4 }, { f.item ("kick_dusty_01") });
    CHECK (f.view->state().scene.trackList().size() == 3);
    CHECK (f.view->state().selection.track() == 3);

    BrowserFixture empty ("song.tempo = 100");
    empty.browser().searchFor ("kick_dusty_01");
    empty.browser().rows().selectRow (0);
    empty.browser().rows().keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
    REQUIRE (empty.view->state().scene.trackList().size() == 1);
    CHECK (empty.view->state().selection.track() == empty.view->state().scene.trackList().front().number);
}

TEST_CASE ("the user's own files come before the presets, and may be typed with their ending", "[ui][browser]")
{
    BrowserFixture f;
    const auto firstOf = [&] (auto isWanted) { const auto& rows = f.browser().contents().rows(); return std::find_if (rows.begin(), rows.end(), isWanted) - rows.begin(); };
    f.browser().searchFor ("kick");
    const auto sound = firstOf ([] (auto& r) { return r.sound != nullptr; }), preset = firstOf ([] (auto& r) { return r.preset != nullptr; });
    CHECK (sound < preset);
    f.browser().searchFor ("kick_dusty_02.wav");
    CHECK (f.lists ("kick_dusty_02"));
    CHECK_FALSE (f.lists ("kick_dusty_01"));

    // An effect is what somebody looks for who types its name, not an instrument with one in its chain.
    f.browser().searchFor ("reverb");
    const auto first = firstOf ([] (auto& r) { return r.preset != nullptr; });
    CHECK (f.browser().contents().rows()[(std::size_t) first].preset->preset.device == "reverb");
}

TEST_CASE ("the key down goes from the search field to the first result", "[ui][browser]")
{
    BrowserFixture f;
    f.browser().searchFor ("kick_dusty_01");
    CHECK (f.browser().pressInSearch (juce::KeyPress (juce::KeyPress::downKey)));
    CHECK (f.browser().rows().getSelectedRow() == 0);
    CHECK (f.player.isPlaying());
}

TEST_CASE ("a preset without its sound pack says so in the browser", "[ui][browser][presets]")
{
    const auto before = sampled::packFolder();
    const juce::TemporaryFile none;
    sampled::setPackFolder (none.getFile().getFullPathName().toStdString());
    {
        BrowserFixture f;
        const PresetShelf shelf;
        const auto found = std::ranges::find_if (shelf.entries(), [] (auto& e) { return e.missing.isNotEmpty(); });
        REQUIRE (found != shelf.entries().end());
        f.browser().searchFor (found->name);
        const int row = f.rowOf (found->name);
        f.browser().rows().selectRow (row);
        CHECK (f.said.isNotEmpty());
        CHECK_FALSE (f.said.contains ("sound.list"));
        CHECK_FALSE (f.player.isPlaying());
        f.said.clear();
        f.browser().rows().keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
        CHECK (f.said.startsWithIgnoreCase (found->missing.substring (0, 10)));
        CHECK_FALSE (f.said.contains ("sound.use"));
    }
    sampled::setPackFolder (before);
}

TEST_CASE ("in a narrow browser the name keeps its room beside the words about it", "[ui][browser]")
{
    BrowserFixture f;
    f.browser().searchFor ("Dusty Drums");
    const int row = f.rowOf ("Dusty Drums");
    REQUIRE (f.browser().contents().rows()[(std::size_t) row].detail.length() > 15);
    const auto pictureOf = [&] (int width)
    {
        juce::Image image (juce::Image::ARGB, width, 22, true);
        juce::Graphics g (image);
        f.browser().rows().getListBoxModel()->paintListBoxItem (row, g, width, 22, false);
        return image;
    };

    const auto wide = pictureOf (500), narrow = pictureOf (190);
    bool isSame = true;
    for (int x = 0; x < 80; ++x) for (int y = 0; y < 22; ++y) isSame = isSame && wide.getPixelAt (x, y) == narrow.getPixelAt (x, y);
    CHECK (isSame);
}

TEST_CASE ("nothing in the browser takes something away by Enter or a double click", "[ui][browser][open]")
{
    BrowserFixture f ("b = track.add('Bass'); device.add(b, 'wavetable'); clip.add(b, at=1, len=1bar, notes='C2@1')");
    auto& list = f.browser().rows();
    const auto state = [&] { return f.session.project().edit().state.toXmlString(); };

    for (auto* name : { "Glass Bell", "kick_dusty_01", "keys_loop", "Reverb" })
    {
        INFO (name);
        f.item (name);
        const auto before = state();
        auto* model = list.getListBoxModel();
        list.selectRow (0);
        CHECK (state() == before);                      // a click only plays it

        for (bool isEnter : { true, false })
        {
            if (isEnter) model->returnKeyPressed (0); else model->listBoxItemDoubleClicked (0, f.event (list, {}, {}, juce::ModifierKeys::leftButtonModifier, 2));
            INFO (f.said);
            CHECK (f.said.isEmpty());
            CHECK (state() != before);
            CHECK (f.instruments (1) == std::vector<std::string> { "wavetable" });
            CHECK (f.clipsOn (1) == 1);
            f.view->perform (Action::undo);
            CHECK (state() == before);
        }
    }
}

TEST_CASE ("a drum from the browser joins the drums, and an instrument goes to an empty track", "[ui][browser][open]")
{
    BrowserFixture f ("k = track.add('Kick'); device.add(k, 'drum'); g = track.group('Drums', [k]); track.add('Lead')");
    auto& w = f.view->state();
    w.selectTrack (3);
    f.browser().rows().getListBoxModel()->returnKeyPressed ((f.item ("Glass Bell"), 0));
    CHECK (f.instruments (3) == std::vector<std::string> { "wavetable" });

    f.browser().rows().getListBoxModel()->returnKeyPressed ((f.item ("snare_tight"), 0));
    const auto* added = w.scene.track (w.selection.track());
    REQUIRE (added != nullptr);
    CHECK (added->parent == 2);
    CHECK (f.view->views().isInFront (View::steps));
}
