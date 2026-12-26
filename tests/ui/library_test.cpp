#include "LibraryFixture.h"
#include "PendingMessages.h"
#include "audio/Mp3Format.h"
#include "base/AudioFileTypes.h"
#include "library/PresetFacts.h"
#include "sampled/Packs.h"
#include "ui/support/Actions.h"
#include "ui/support/FloatingWindow.h"

using namespace daw;
using namespace daw::test;

using Page = SoundRows::Page;

TEST_CASE ("the library lists sounds by kind, files by type and folder, and effects by what they do", "[ui][library]")
{
    LibraryFixture f;
    for (auto* kind : { "Bass", "Synth", "Drums" }) CHECK (f.lists (kind));
    f.library().show (Page::samples);
    CHECK (f.lists ("Kicks"));
    CHECK (f.lists ("Loops"));
    CHECK (f.lists ("Pack"));
    CHECK_FALSE (f.lists ("kick_dusty_01"));

    f.open ("Kicks");
    CHECK (f.lists ("kick_dusty_01"));
    CHECK_FALSE (f.lists ("snare_tight"));
    f.open ("Kicks");
    CHECK_FALSE (f.lists ("kick_dusty_01"));

    // A loop says how long it is in the song's terms.
    f.open ("Loops");
    CHECK (f.library().contents().rows()[(std::size_t) f.rowOf ("keys_loop_120_Fm")].detail == "1 bar  120 BPM");

    f.library().show (Page::effects);
    CHECK_FALSE (f.library().contents().rows().empty());
    f.library().show (Page::samples);

    SECTION ("branches stay open when another project is shown")
    {
        f.makeView();
        f.library().show (Page::samples);
        CHECK (f.lists ("keys_loop_120_Fm"));
    }
}

TEST_CASE ("searching finds sounds, files and effects, and Escape goes back", "[ui][library]")
{
    LibraryFixture f;
    f.library().searchFor ("kick");
    CHECK (f.lists ("kick_dusty_01"));
    CHECK_FALSE (f.lists ("snare_tight"));
    CHECK (std::ranges::any_of (f.library().contents().rows(), [] (auto& r) { return r.item.kind == LibraryItem::Kind::catalog && r.item.entry.kind == "drums"; }));

    f.library().searchFor ("bitcrusher");               // an effect is found by what people call it
    CHECK (f.lists ("Crush"));

    f.library().searchFor ("kick_dusty_02.wav");         // the user's files may be typed with their ending
    CHECK (f.lists ("kick_dusty_02"));
    CHECK_FALSE (f.lists ("kick_dusty_01"));

    f.library().show (Page::samples);
    f.library().searchFor ("dusty kik");
    CHECK (f.lists ("kick_dusty_02"));
    CHECK (std::ranges::any_of (f.library().contents().rows(), [] (auto& r) { return r.type == SoundRow::Type::note && r.text.contains ("dusty kick"); }));

    f.library().searchFor ("zzzzqqqq");
    REQUIRE (f.library().contents().rows().size() == 1);
    CHECK (f.library().contents().rows().front().text == "Nothing for 'zzzzqqqq'");

    CHECK (f.library().stepBack());
    CHECK (f.lists ("Loops"));
    CHECK_FALSE (f.library().stepBack());
}

TEST_CASE ("sounds that cannot play are not listed, and rough ones come last", "[ui][library]")
{
    LibraryFixture f;
    std::set<juce::String> open;
    for (auto& place : f.library().contents().places (Page::sounds))
    {
        if (place.id == "plugins" || place.id == "favorites" || place.id == "recent") continue;
        bool wasRough = false;
        SoundRows rows (f.kept, open);
        rows.query.place = place.id;
        rows.listPlace();
        for (int i = 0, count = (int) rows.rows().size(); i < count; ++i)
        {
            if (rows.itemAt (i) == nullptr) continue;
            const auto& e = rows.itemAt (i)->entry;
            INFO (e.id);
            CHECK ((e.canHear || e.type == library::SoundEntry::Type::plugin || presets::needsSound (e.id)));
            CHECK (e.isRough >= wasRough);
            wasRough = e.isRough;
        }
    }

    // Without its pack a recorded sound isn't there at all, and one that a user marked is passed over.
    const auto before = sampled::packFolder();
    const juce::TemporaryFile none;
    sampled::setPackFolder (none.getFile().getFullPathName().toStdString());
    for (auto& e : library::Catalog::get().search ({})) if (e.id.find ('/') != std::string::npos) { INFO (e.id); CHECK (e.canHear); }
    sampled::setPackFolder (before);
}

TEST_CASE ("chips narrow a search to files of one type, tempo or key", "[ui][library]")
{
    LibraryFixture f;
    std::set<juce::String> open;
    SoundRows rows (f.kept, open);
    rows.setSounds (f.sounds.index(), f.sounds.folders());
    rows.query.page = Page::samples;
    rows.listAsTree();
    REQUIRE (! rows.suggestions().types.empty());
    CHECK (rows.suggestions().types.front() == "kick");

    rows.query.files.type = "kick";
    rows.listAsTree();
    CHECK (rows.rows().size() == 2);
    CHECK (std::ranges::find (rows.suggestions().types, "kick") == rows.suggestions().types.end());

    rows.query.files = {};
    rows.query.files.key = MusicalKey::parse ("Fm");
    rows.listAsTree();
    REQUIRE (rows.rows().size() == 1);
    CHECK (rows.rows().front().text == "keys_loop_120_Fm");
}

TEST_CASE ("every line of the keyboard lands on something that can be chosen", "[ui][library]")
{
    LibraryFixture f;
    f.library().searchFor ("kick");
    auto& list = f.library().sounds();
    REQUIRE (list.chooseFirst());
    int headings = 0;
    for (auto& r : f.library().contents().rows()) headings += r.isDivider();
    REQUIRE (headings > 0);

    const juce::KeyPress down (juce::KeyPress::downKey), up (juce::KeyPress::upKey);
    const int first = list.chosenRow();
    int last = first, steps = 0;
    while (true)
    {
        f.list().keyPressed (down);
        if (list.chosenRow() == last) break;
        CHECK (list.chosenRow() > last);
        REQUIRE (f.library().contents().itemAt (list.chosenRow()) != nullptr);
        last = list.chosenRow();
        ++steps;
    }

    CHECK (last == (int) f.library().contents().rows().size() - 1);
    for (int i = 0; i < steps; ++i) f.list().keyPressed (up);
    CHECK (list.chosenRow() == first);

    // Headings cover their row, which would be selected by a click otherwise.
    const auto heading = std::ranges::find_if (f.library().contents().rows(), [] (auto& r) { return r.isDivider(); }) - f.library().contents().rows().begin();
    const std::unique_ptr<juce::Component> cover (f.list().getListBoxModel()->refreshComponentForRow ((int) heading, false, nullptr));
    CHECK (cover != nullptr);
}

TEST_CASE ("choosing a sound plays it without a trace in the project", "[ui][library]")
{
    LibraryFixture f;
    const auto before = f.content();
    const auto revision = f.session.revision();
    f.library().searchFor ("Glass Bell");
    REQUIRE (f.library().sounds().chooseFirst());
    CHECK (f.player.isPlaying());
    f.player.finishLoading();
    CHECK (f.session.revision() == revision);
    CHECK (f.content() == before);

    // One click on another replaces it, and a folder stops it.
    f.library().show (Page::samples);
    f.library().searchFor ({});
    f.list().selectRow (0);
    for (int i = 0; i < 100 && f.player.isPlaying(); ++i) juce::Thread::sleep (5);       // a device fades it out
    CHECK_FALSE (f.player.isPlaying());
}

TEST_CASE ("favorites and recent sounds are kept for the next project", "[ui][library]")
{
    LibraryFixture f;
    CHECK_FALSE (f.lists ("Favorites"));
    const auto bell = LibraryFixture::sound ("Glass Bell");
    f.kept.setFavorite (bell.id(), true);
    REQUIRE (f.lists ("Favorites"));
    f.open ("Favorites");
    CHECK (f.library().contents().rows()[(std::size_t) f.rowOf ("Favorites") + 1].text == "Glass Bell");
    CHECK (f.library().contents().rows()[(std::size_t) f.rowOf ("Favorites") + 1].isFavorite);

    f.dropOn (f.in<TrackList>(), { 60, f.in<TrackList>().newTrackStrip().getCentreY() }, { bell });
    CHECK (f.kept.recent() == std::vector<std::string> { bell.id() });
    CHECK (f.lists ("Recent"));

    library::KeptSounds next;
    next.read (f.kept.toText());
    CHECK (next.isFavorite (bell.id()));
    CHECK (next.recent() == f.kept.recent());

    f.kept.setFavorite (bell.id(), false);
    CHECK_FALSE (f.lists ("Favorites"));
}

TEST_CASE ("the row under the pointer stays there when a sound becomes a favorite", "[ui][library]")
{
    LibraryFixture f;
    f.open ("Keys");
    f.open ("Bell");
    auto& box = f.in<SoundList>().box();
    const auto y = [&] { return box.getRowPosition (f.rowOf ("Glass Bell"), true).getY(); };
    const int before = y(), row = f.rowOf ("Glass Bell");
    f.kept.setFavorite (LibraryFixture::sound ("Glass Bell").id(), true);
    CHECK (f.rowOf ("Glass Bell") == row + 1);
    CHECK (y() == before);
}

TEST_CASE ("files from outside can be dropped, and folders join the library", "[ui][library]")
{
    LibraryFixture f;
    auto& lanes = f.in<ArrangementCanvas>();
    const auto file = f.folder.getChildFile ("Snares/snare_tight.wav").getFullPathName();
    const auto at = f.view->getLocalPoint (&lanes, juce::Point<int> (4, 20));

    CHECK_FALSE (f.view->isInterestedInFileDrag ({ "/somewhere/letter.txt" }));
    REQUIRE (f.view->isInterestedInFileDrag ({ file }));
    f.view->fileDragMove ({ file }, at.x, at.y);
    CHECK (f.view->guide().words().contains ("Kick"));
    f.view->filesDropped ({ file }, at.x, at.y);
    CHECK (f.clipsOn (1) == 1);
    CHECK (f.view->guide().words().isEmpty());

    const auto other = f.root.getChildFile ("More");
    REQUIRE (other.createDirectory());
    REQUIRE (f.view->isInterestedInFileDrag ({ other.getFullPathName() }));
    f.view->filesDropped ({ other.getFullPathName() }, 40, 400);
    REQUIRE (f.sounds.folders().size() == 2);
    CHECK_FALSE (f.sounds.folders().back().mayAgentsUse);        // not until the user says so
}

TEST_CASE ("files of every kind that is offered land on the timeline", "[ui][library]")
{
    LibraryFixture f;
    f.run ("song.tempo = 120");
    auto& lanes = f.in<ArrangementCanvas>();
    juce::AudioBuffer<float> sound (2, 88200);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < sound.getNumSamples(); ++i) sound.setSample (c, i, 0.5f * std::sin ((float) i * 0.03f));

    const auto write = [&] (juce::AudioFormat& format, const juce::File& file)
    {
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        const auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (44100).withNumChannels (2).withBitsPerSample (16));
        REQUIRE (writer != nullptr);
        REQUIRE (writer->writeFromAudioSampleBuffer (sound, 0, sound.getNumSamples()));
    };

    for (auto& ending : juce::StringArray::fromTokens (audiofiles::extensions, ";", {}))
    {
        INFO (ending);
        const auto file = f.root.getChildFile ("Loop 120bpm." + ending);
        if (ending.startsWith ("aif") && ending != "aifc")          { juce::AiffAudioFormat format; write (format, file); }
        else if (ending == "flac")                                  { juce::FlacAudioFormat format; write (format, file); }
        else if (ending == "ogg")                                   { juce::OggVorbisAudioFormat format; write (format, file); }
        else if (ending == "mp3")                                   { Mp3Format format; write (format, file); }
        else if (ending == "wav" || ending == "bwf")                { juce::WavAudioFormat format; write (format, file); }
        else
        {
            // macOS makes the ones that only it can read.
            const auto source = f.root.getChildFile ("source.wav");
            if (! source.existsAsFile()) { juce::WavAudioFormat format; write (format, source); }
            const auto type = ending == "m4a" ? "m4af" : ending == "aac" ? "adts" : ending == "caf" ? "caff" : "AIFC";
            juce::ChildProcess convert;
            REQUIRE (convert.start (juce::StringArray { "/usr/bin/afconvert", "-f", type, "-d", ending == "aifc" ? "BEI16" : "aac", source.getFullPathName(), file.getFullPathName() }));
            REQUIRE (convert.waitForProcessToFinish (20000));
        }

        const auto path = file.getFullPathName();
        const auto at = f.view->getLocalPoint (&lanes, juce::Point<int> (4, lanes.newTrackStrip().getCentreY()));
        const auto before = f.w().scene.clipList().size();
        REQUIRE (f.view->isInterestedInFileDrag ({ path }));
        f.view->fileDragMove ({ path }, at.x, at.y);
        CHECK (f.view->guide().target());
        f.view->filesDropped ({ path }, at.x, at.y);
        REQUIRE (f.w().scene.clipList().size() == before + 1);
        const auto& clip = *std::ranges::max_element (f.w().scene.clipList(), {}, &ClipItem::number);
        CHECK (std::abs (clip.end() - clip.start - 4 * notation::ticksPerBeat) < notation::ticksPerBeat / 4);
    }
}

TEST_CASE ("files that can't be used say why before and after they are dropped", "[ui][library]")
{
    LibraryFixture f;
    auto& lanes = f.in<ArrangementCanvas>();
    const auto at = f.view->getLocalPoint (&lanes, juce::Point<int> (4, 20));
    const auto good = f.folder.getChildFile ("Snares/snare_tight.wav");
    const auto make = [&] (const char* name, const void* content, std::size_t size) { const auto file = f.root.getChildFile (name); REQUIRE (file.replaceWithData (content, size)); return file.getFullPathName(); };
    juce::MemoryBlock whole;
    REQUIRE (good.loadFileAsData (whole));

    const auto damaged = make ("damaged.wav", "not a sound at all", 18), empty = make ("empty.mp3", "", 0), other = make ("take.wma", "x", 1), called = make ("called.flac", whole.getData(), whole.getSize());
    const auto six = f.root.getChildFile ("six.wav");
    {
        std::unique_ptr<juce::OutputStream> stream = six.createOutputStream();
        const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (44100).withChannelLayout (juce::AudioChannelSet::create5point1()).withBitsPerSample (16));
        REQUIRE (writer != nullptr);
        REQUIRE (writer->writeFromAudioSampleBuffer (juce::AudioBuffer<float> (6, 4410), 0, 4410));
    }

    const auto before = f.clipsOn (1);
    for (auto& [path, words] : std::initializer_list<std::pair<juce::String, const char*>> { { damaged, "damaged.wav is damaged" }, { empty, "empty.mp3 is damaged" }, { called, "called.flac is damaged" },
                                                                                              { other, "take.wma can't be opened. WAV, AIFF" }, { six.getFullPathName(), "six.wav has more than two channels" } })
    {
       #if JUCE_MAC
        if (path == called) continue;                   // macOS goes by what is in a file, whatever it is called
       #endif
        INFO (path);
        REQUIRE (f.view->isInterestedInFileDrag ({ path }));
        f.view->fileDragMove ({ path }, at.x, at.y);
        CHECK (f.view->guide().words().startsWith (words));
        CHECK_FALSE (f.view->guide().target());
        f.view->filesDropped ({ path }, at.x, at.y);
        CHECK (f.clipsOn (1) == before);
    }

    // The others come in all the same.
    f.view->filesDropped ({ damaged, good.getFullPathName() }, at.x, at.y);
    CHECK (f.clipsOn (1) == before + 1);
}

TEST_CASE ("samples that came with a sound pack are listed as included, and stay", "[ui][library]")
{
    LibraryFixture f;
    f.sounds.setFolders ({ { f.root.getChildFile ("Pack"), true, "Starter drums" } });
    f.library().show (Page::samples);
    CHECK (f.lists ("Included"));
    CHECK (f.lists ("Starter drums"));
    CHECK_FALSE (f.lists ("Your folders"));
    CHECK_FALSE (f.lists ("No folders"));

    f.sounds.setFolders ({ { f.root.getChildFile ("Pack"), true, "Starter drums" }, { f.root.getChildFile ("Mine") } });
    f.sounds.waitUntilRead();
    CHECK (f.rowOf ("Included") < f.rowOf ("Your folders"));
    CHECK (f.rowOf ("Mine") > f.rowOf ("Your folders"));

    // The tempo is beside the name, so it isn't said twice.
    f.addSound ("Loops/House Beat 120bpm.wav");
    f.sounds.readAgain();
    f.sounds.waitUntilRead();
    f.open ("Loops");
    CHECK (f.library().contents().rows()[(std::size_t) f.rowOf ("House Beat")].detail == "1 bar  120 BPM");
}

TEST_CASE ("a project that is dropped on the window is opened, wherever it lands", "[ui][library]")
{
    UiFixture ui;
    juce::File opened;
    ui::MainView::Host host;
    host.openProject = [&] (const juce::File& file) { opened = file; };
    ui::MainView view (ui.session, ui.transport, std::move (host));
    view.setSize (1200, 800);
    const auto path = [] (const char* name) { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name).getFullPathName(); };

    for (auto* name : { "Beat 1.2.spritz", "Older.song" })
    {
        REQUIRE (view.isInterestedInFileDrag ({ path (name) }));
        view.fileDragMove ({ path (name) }, 600, 300);
        view.filesDropped ({ path (name) }, 600, 300);
        CHECK (opened.getFileName() == name);
    }
    CHECK_FALSE (view.isInterestedInFileDrag ({ path ("a.spritz"), path ("b.spritz") }));
}

TEST_CASE ("previews follow the song's tempo and key", "[ui][library]")
{
    LibraryFixture f;
    f.run ("song.tempo = 60\nsong.key = Am");
    Previews previews (f.w(), f.player, f.phrases, f.state.preview);
    LibraryItem loop;
    loop.facts.tempo = 120;
    loop.facts.key = MusicalKey::parse ("Fm");

    const auto synced = previews.requestFor (loop, 0);
    CHECK (synced.stretch == 2.0);
    CHECK (synced.pitch == 4);                                  // up to A, not down eight

    previews.setSynced (false);
    const auto plain = previews.requestFor (loop, 0);
    CHECK (plain.stretch == 1.0);
    CHECK (plain.pitch == 0);

    // A major key fits its relative minor as it is.
    previews.setSynced (true);
    loop.facts.key = MusicalKey::parse ("C");
    CHECK (previews.requestFor (loop, 0).pitch == 0);
}

TEST_CASE ("an example is in the key that the song's notes are in, and says so", "[ui][library]")
{
    LibraryFixture f ("b = track.add('Bass')\ndevice.add(b, 'bass808')\nclip.add(b, at=1, len=2bar, notes='A1@1 C2@2 E2@3 G2@4 | A1@1:2 B1@3')\n");
    Previews previews (f.w(), f.player, f.phrases, f.state.preview);
    const auto words = previews.describe (LibraryFixture::sound ("Glass Bell"));
    CHECK (words.contains ("An example"));
    CHECK (words.contains ("A minor"));
    CHECK (words.contains ("like your bass"));

    f.run ("song.key = Dm");
    CHECK (previews.describe (LibraryFixture::sound ("Glass Bell")).contains ("D minor"));
}

TEST_CASE ("the library makes room in a narrow window until it is asked for", "[ui][library]")
{
    LibraryFixture f;
    CHECK (f.library().isVisible());
    f.view->setSize (1100, 700);
    CHECK_FALSE (f.library().isVisible());
    f.view->perform (Action::toggleBrowser);
    CHECK (f.library().isVisible());
    f.view->setSize (1600, 1000);
    CHECK (f.library().isVisible());
    f.view->perform (Action::toggleBrowser);
    CHECK_FALSE (f.library().isVisible());
    CHECK_FALSE (f.view->views().isOpen (View::library));
}

TEST_CASE ("a loop goes on the chosen audio track if there is room, or else on one of its own", "[ui][library]")
{
    LibraryFixture f;
    f.library().searchFor ("keys_loop");
    const auto add = [&]
    {
        REQUIRE (f.library().sounds().chooseFirst());
        f.list().keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
    };

    add();
    const int tracks = f.numTracks(), first = f.w().selection.track();
    const auto clips = [&] { return std::ranges::count (f.w().scene.clipList(), first, &ClipItem::owner); };
    REQUIRE (clips() == 1);
    add();
    CHECK (f.numTracks() == tracks + 1);
    CHECK (clips() == 1);

    f.w().selection.setTrack (first);
    f.w().transport.setPosition (16 * f.w().scene.bar());
    add();
    CHECK (f.numTracks() == tracks + 1);
    CHECK (clips() == 2);
}

TEST_CASE ("nothing in the library takes something away by Enter or a double click", "[ui][library]")
{
    LibraryFixture f ("b = track.add('Bass'); device.add(b, 'wavetable'); clip.add(b, at=1, len=1bar, notes='C2@1')");
    auto& list = f.library().sounds();

    for (auto* name : { "Glass Bell", "kick_dusty_01", "keys_loop", "Reverb" })
    {
        INFO (name);
        f.library().searchFor (name);
        const auto before = f.content();
        REQUIRE (list.chooseFirst());
        CHECK (f.content() == before);                              // a click only plays it

        for (bool isEnter : { true, false })
        {
            const int row = list.chosenRow();
            if (isEnter) f.list().keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
            else f.list().getListBoxModel()->listBoxItemDoubleClicked (row, f.event (f.list(), { 40, 4 }, { 40, 4 }, juce::ModifierKeys::leftButtonModifier, 2));
            INFO (f.said);
            CHECK (f.said.isEmpty());
            CHECK (f.content() != before);
            CHECK (f.instruments (1) == std::vector<std::string> { "wavetable" });
            CHECK (f.clipsOn (1) == 1);
            f.view->perform (Action::undo);
            CHECK (f.content() == before);
        }
    }
}

TEST_CASE ("a drum from the library joins the drums, and an instrument goes to an empty track", "[ui][library]")
{
    LibraryFixture f ("k = track.add('Kick'); device.add(k, 'drum'); g = track.group('Drums', [k]); track.add('Lead')");
    f.w().selectTrack (3);
    f.library().searchFor ("Glass Bell");
    REQUIRE (f.library().sounds().chooseFirst());
    f.library().sounds().addChosen (false);
    CHECK (f.instruments (3) == std::vector<std::string> { "wavetable" });

    f.library().searchFor ("snare_tight");
    REQUIRE (f.library().sounds().chooseFirst());
    f.library().sounds().addChosen (false);
    const auto* added = f.w().scene.track (f.w().selection.track());
    REQUIRE (added != nullptr);
    CHECK (added->parent == 2);
    CHECK (f.view->views().isInFront (View::steps));
}

TEST_CASE ("the library says that files of the project are missing", "[ui][library]")
{
    LibraryFixture f;
    std::set<juce::String> open;
    SoundRows rows (f.kept, open);
    rows.query.page = Page::project;
    rows.setProjectFiles ({ f.root.getChildFile ("gone.wav"), f.root.getChildFile ("also gone.wav") }, 2);
    rows.listAsTree();
    REQUIRE (rows.rows().front().type == SoundRow::Type::missing);
    CHECK (rows.rows().front().text == "2 files missing");
    CHECK (rows.itemAt (0) == nullptr);
}

TEST_CASE ("an effect dropped on the mixer opens in its window, and the mixer stays", "[ui][library][mixer]")
{
    LibraryFixture f ("b = track.add('Bass')\ndevice.add(b, 'bass808')\n");
    f.view->views().open (View::mixer);
    auto& mixer = *f.view->views().pane (View::mixer);
    std::function<MixerStrip* (juce::Component&)> strip = [&] (juce::Component& c) -> MixerStrip*
    {
        if (auto* found = dynamic_cast<MixerStrip*> (&c)) return found;
        for (auto* child : c.getChildren()) if (auto* found = strip (*child)) return found;
        return nullptr;
    };

    auto* first = strip (mixer);
    REQUIRE (first != nullptr);
    const auto before = f.w().scene.devicesOn (1).size();
    f.dropOn (*first, { first->getWidth() / 2, first->getHeight() - 60 }, { LibraryFixture::sound ("Reverb") });
    CHECK (f.w().scene.devicesOn (1).size() == before + 1);
    CHECK (f.view->views().isInFront (View::mixer));
    bool isOpen = false;
    for (int i = 0; i < juce::TopLevelWindow::getNumTopLevelWindows(); ++i) isOpen = isOpen || dynamic_cast<FloatingWindow*> (juce::TopLevelWindow::getTopLevelWindow (i)) != nullptr;
    CHECK (isOpen);
}

TEST_CASE ("in a narrow library the name keeps its room beside the words about it", "[ui][library]")
{
    LibraryFixture f;
    f.library().searchFor ("Dusty Drums");
    const int row = f.rowOf ("Dusty Drums");
    REQUIRE (f.library().contents().rows()[(std::size_t) row].detail.length() > 8);
    const auto pictureOf = [&] (int width)
    {
        juce::Image image (juce::Image::ARGB, width, SoundList::rowHeight, true);
        juce::Graphics g (image);
        f.list().getListBoxModel()->paintListBoxItem (row, g, width, SoundList::rowHeight, false);
        return image;
    };

    const auto wide = pictureOf (500), narrow = pictureOf (190);
    bool isSame = true;
    for (int x = 0; x < 80; ++x) for (int y = 0; y < SoundList::rowHeight; ++y) isSame = isSame && wide.getPixelAt (x, y) == narrow.getPixelAt (x, y);
    CHECK (isSame);
}
