#include "LibraryFixture.h"
#include "ui/support/Actions.h"

using namespace daw;
using namespace daw::test;
using What = PickerRequest::What;

namespace
{
const juce::KeyPress down (juce::KeyPress::downKey), up (juce::KeyPress::upKey), enter (juce::KeyPress::returnKey), escape (juce::KeyPress::escapeKey);

/** The same with a clip that Steps shows: Drums with a kick, and a bass. */
struct Beat : LibraryFixture
{
    int drums = 0, kick = 0, bass = 0;

    Beat() : LibraryFixture ("k = track.add('Kick')\ndevice.add(k, 'drum', preset='Clean Kick')\nd = track.group('Drums', [k])\nclip.add(d, at=1, len=1bar, notes='Kick: 1 3')\nb = sound.add('Clean 808')\n")
    {
        for (auto& t : w().scene.trackList()) (t.name == "Drums" ? drums : t.name == "Kick" ? kick : bass) = t.number;
    }

    void showSteps()
    {
        w().selectTrack (drums);
        w().selection.selectClip (1, drums, w().scene.clip (1)->pattern);
        view->views().open (View::steps);
    }

    std::vector<int> rowsOfSteps() const
    {
        std::vector<int> all;
        for (auto& t : session.project().tracks()) if (auto* parent = t->getParentTrack(); parent != nullptr && Project::numberOf (parent->state) == drums) all.push_back (Project::numberOf (t->state));
        return all;
    }
};
}

TEST_CASE ("adding a sound: it is chosen, heard, added, selected and open, in one step", "[ui][picker]")
{
    LibraryFixture f;
    f.view->perform (Action::addTrack);
    REQUIRE (f.view->picker() != nullptr);
    auto& picker = *f.view->picker();
    CHECK (picker.getTitle() == "Add a sound");
    CHECK (picker.kinds().chosen() == "drums");             // which the song still lacks
    REQUIRE (picker.sounds().chosen() != nullptr);
    CHECK_FALSE (f.player.isPlaying());                     // nobody asked for one yet

    picker.kinds().choose ("bass");
    const auto revision = f.session.revision();
    CHECK (picker.sounds().box().keyPressed (down));
    CHECK (f.player.isPlaying());
    CHECK (f.session.revision() == revision);

    const auto name = picker.sounds().chosen()->name;
    const auto before = f.content();
    CHECK (picker.sounds().box().keyPressed (enter));
    CHECK (f.view->picker() == nullptr);
    CHECK_FALSE (f.player.isPlaying());
    CHECK (f.session.revision() == revision + 1);

    const int made = f.w().selection.track();
    const auto sound = commands::soundOf (f.session.project(), *f.session.project().track (made));
    REQUIRE (sound);
    CHECK (toJuce (sound->name) == name);
    CHECK (f.view->views().isInFront (View::notes));
    CHECK (f.kept.recent().size() == 1);
    CHECK (f.state.lastPlace == "bass");

    REQUIRE (f.session.undo());
    CHECK (f.content() == before);
}

TEST_CASE ("the plus button asks for a sound, and what is chosen goes below the current track", "[ui][picker]")
{
    LibraryFixture f ("track.add('A'); track.add('B')");
    f.w().selectTrack (1);
    f.view->perform (Action::addTrack);
    CHECK (f.numTracks() == 2);                             // nothing is added before it is chosen
    auto* picker = f.view->picker();
    REQUIRE (picker != nullptr);
    picker->searchFor ("Glass Bell");
    REQUIRE (picker->sounds().chooseFirst (false));
    picker->addChosen (false);
    REQUIRE (f.numTracks() == 3);
    CHECK (f.w().scene.trackList()[1].number == f.w().selection.track());
    CHECK (f.view->views().isInFront (View::notes));
}

TEST_CASE ("the picker is worked with the keyboard alone, and the song hears none of it", "[ui][picker]")
{
    LibraryFixture f;
    const auto tracks = f.numTracks();
    auto& picker = f.pick ({ .what = What::sound });

    // Letters start a search, from the list as well as from anywhere else in the picker.
    for (auto c : juce::String ("piano")) CHECK (picker.keyPressed (juce::KeyPress (c, {}, c)));
    CHECK (picker.searchField().getText() == "piano");
    picker.searchField().onTextChange();                    // which comes as a message
    REQUIRE (picker.sounds().chosen() != nullptr);
    CHECK (picker.sounds().chosen()->entry.kind == "keys");

    // Whatever would change the song stays here. Space goes on to it, and so do shortcuts.
    CHECK (picker.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)));
    CHECK (picker.keyPressed (juce::KeyPress (juce::KeyPress::backspaceKey)));
    CHECK_FALSE (picker.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
    CHECK_FALSE (picker.keyPressed (juce::KeyPress ('z', juce::ModifierKeys::commandModifier, 0)));
    CHECK (f.numTracks() == tracks);

    // With Shift the list stays open for the next one.
    CHECK (picker.keyPressed (juce::KeyPress (juce::KeyPress::returnKey, juce::ModifierKeys::shiftModifier, 0)));
    REQUIRE (f.view->picker() == &picker);
    CHECK (f.numTracks() == tracks + 1);
    CHECK (picker.keyPressed (enter));
    CHECK (f.numTracks() == tracks + 2);
    CHECK (f.view->picker() == nullptr);

    auto& again = f.pick ({ .what = What::sound });
    CHECK (again.keyPressed (escape));
    CHECK (f.view->picker() == nullptr);
    CHECK (f.numTracks() == tracks + 2);
}

TEST_CASE ("Enter in the search adds what is chosen, and Escape brings the whole list back", "[ui][picker]")
{
    LibraryFixture f;
    const auto tracks = f.numTracks();
    auto& picker = f.pick ({ .what = What::sound });
    const auto place = picker.kinds().chosen();
    auto& search = picker.searchField();
    const auto press = [&] (const juce::KeyPress& key) { return picker.pressInSearch (key); };

    search.setText ("Glass Bell", false);                   // typed, and the message about it is still on its way
    CHECK (press (juce::KeyPress (juce::KeyPress::returnKey, juce::ModifierKeys::shiftModifier, 0)));
    REQUIRE (f.numTracks() == tracks + 1);
    CHECK (toJuce (commands::soundOf (f.session.project(), *f.session.project().track (f.w().selection.track()))->name) == "Glass Bell");

    search.onEscapeKey();
    CHECK (search.isEmpty());
    CHECK (picker.kinds().chosen() == place);
    CHECK (picker.sounds().chosen() != nullptr);

    picker.searchFor ("Glass Bell");
    CHECK (press (enter));
    CHECK (f.numTracks() == tracks + 2);
    CHECK (f.view->picker() == nullptr);
}

TEST_CASE ("a search goes through all kinds but offers nothing that can't be added here", "[ui][picker]")
{
    LibraryFixture f;
    auto& picker = f.pick ({ .what = What::sound });
    picker.kinds().choose ("bass");
    picker.searchFor ("dark pad");
    REQUIRE (picker.sounds().chosen() != nullptr);
    CHECK (picker.sounds().chosen()->name == "Dark Pad");
    for (int last = -1; picker.sounds().chosenRow() != last; picker.sounds().step (1))
    {
        last = picker.sounds().chosenRow();
        CHECK (picker.sounds().chosen()->role() != LibraryItem::Role::effect);
    }
    picker.searchFor ({});
    CHECK (picker.kinds().chosen() == "bass");
    CHECK (picker.sounds().chosen()->entry.kind == "bass");

    // The effects themselves are the first ones to choose from, and what is found by the name of one.
    auto& effects = f.pick ({ .what = What::effect, .track = 1 });
    CHECK (effects.sounds().chosen()->id().find ("/") == std::string::npos);
    f.library().searchFor ("reverb");
    CHECK (f.library().contents().rows()[(std::size_t) f.rowOf ("Reverb")].detail.length() > 10);     // it says what it is for
    effects.searchFor ("reverb");
    CHECK (effects.sounds().chosen()->id() == "reverb");
}

TEST_CASE ("closing the project under the open picker does no harm", "[ui][picker]")
{
    LibraryFixture f;
    auto& picker = f.pick ({ .what = What::sound });
    picker.sounds().hear();
    CHECK (f.player.isPlaying());
    f.makeView();
    CHECK (f.view->picker() == nullptr);
    CHECK (f.pick ({ .what = What::sound }).sounds().chosen() != nullptr);
}

TEST_CASE ("a click beside the picker closes it, and it stays within every window", "[ui][picker]")
{
    LibraryFixture f;
    for (auto [width, height] : { std::pair (1100, 700), std::pair (1440, 900), std::pair (1920, 1080) })
    {
        f.view->setSize (width, height);
        f.view->perform (Action::addTrack);
        auto& picker = *f.view->picker();
        INFO (width);
        CHECK (f.view->getLocalBounds().contains (picker.panel()));
        const auto names = f.view->getLocalArea (&f.view->song(), f.view->song().getLocalBounds().withWidth (size::trackHeader));
        CHECK_FALSE (picker.panel().intersects (names));
        for (auto* c : std::initializer_list<juce::Component*> { &picker.sounds(), &picker.kinds(), &picker.addButton() }) CHECK (picker.panel().contains (c->getBounds()));
        UiFixture::click (picker, { 2, height - 2 });
        CHECK (f.view->picker() == nullptr);
    }
}

TEST_CASE_METHOD (Beat, "a drum added from Steps becomes a row of its beat", "[ui][picker][steps]")
{
    showSteps();
    REQUIRE (rowsOfSteps().size() == 1);
    auto& steps = in<StepsCanvas>();
    const auto revision = session.revision();
    UiFixture::click (steps, { 40, steps.rowHeight() + steps.rowHeight() / 2 });
    REQUIRE (view->picker() != nullptr);
    CHECK (session.revision() == revision);                     // nothing is made before something was chosen
    auto& picker = *view->picker();
    CHECK (picker.getTitle() == "Add a drum");
    CHECK (picker.kinds().chosen() == "drums");
    picker.searchFor ("Crack Snare");
    REQUIRE (picker.sounds().choose ("drum/Crack Snare", false));
    CHECK (picker.addButton().getTitle() == "Add to Drums");
    picker.addChosen (false);

    REQUIRE (rowsOfSteps().size() == 2);
    CHECK (view->views().isInFront (View::steps));
    CHECK (w().selection.track() == rowsOfSteps().back());
}

TEST_CASE_METHOD (Beat, "a drum added with the usual button joins the drums of the song, unless told otherwise", "[ui][picker]")
{
    w().selectTrack (drums);
    auto& picker = pick ({ .what = What::sound, .track = drums });
    picker.searchFor ("Crack Snare");
    REQUIRE (picker.sounds().choose ("drum/Crack Snare", false));
    CHECK (picker.goesTo().isVisible());
    const int before = numTracks();

    SECTION ("into them")
    {
        picker.addChosen (false);
        CHECK (rowsOfSteps().size() == 2);
    }

    SECTION ("or on a track of its own")
    {
        picker.goesTo().onChange ((int) PickerGoal::Target::newTrack + 1);
        picker.addChosen (false);
        CHECK (rowsOfSteps().size() == 1);
    }

    CHECK (numTracks() == before + 1);
}

TEST_CASE_METHOD (Beat, "changing a sound starts at the one that plays and keeps every note", "[ui][picker]")
{
    run ("clip.add(t" + std::to_string (bass) + ", at=1, len=1bar, notes='C2@1 E2@3')");
    const auto notes = get ("p2.notes");
    const auto colorBefore = w().scene.track (bass)->color;
    auto& picker = pick ({ .what = What::changeSound, .track = bass });
    CHECK (picker.getTitle() == "Change the sound of Bass");
    REQUIRE (picker.sounds().chosen() != nullptr);
    CHECK (picker.sounds().chosen()->name == "Clean 808");
    CHECK (picker.addButton().getTitle() == "Use");

    picker.searchFor ("Pure Sub");
    REQUIRE (picker.sounds().chooseFirst (false));
    const auto before = content();
    picker.addChosen (false);
    CHECK (commands::soundOf (session.project(), *session.project().track (bass))->name == "Pure Sub");
    CHECK (get ("p2.notes") == notes);
    CHECK (w().scene.track (bass)->color == colorBefore);
    REQUIRE (session.undo());
    CHECK (content() == before);
}

TEST_CASE ("an effect goes behind the device it was asked for", "[ui][picker]")
{
    LibraryFixture f ("a = track.add('A')\ndevice.add(a, 'wavetable')\ndevice.add(a, 'eq')\ndevice.add(a, 'limiter')\n");
    auto& picker = f.pick ({ .what = What::effect, .track = 1, .afterDevice = 2 });
    CHECK (picker.getTitle() == "Add an effect to A");
    REQUIRE (picker.sounds().choose ("reverb", false));
    picker.addChosen (false);
    const auto& chain = f.w().scene.devicesOn (1);
    REQUIRE (chain.size() == 4);
    CHECK (chain[2].type == "reverb");
    CHECK (f.w().selection.device() == chain[2].number);
    CHECK (f.view->views().isInFront (View::sound));
}

TEST_CASE ("an effect that is added from the mixer opens in a window over it", "[ui][picker]")
{
    if (juce::Desktop::getInstance().getDisplays().displays.isEmpty()) SKIP ("needs a screen");
    LibraryFixture f ("a = track.add('A')\ndevice.add(a, 'wavetable')\n");
    f.view->views().open (View::mixer);
    REQUIRE (f.view->views().isInFront (View::mixer));
    auto& picker = f.pick ({ .what = What::effect, .track = 1, .keepsView = true });
    REQUIRE (picker.sounds().choose ("reverb", false));
    picker.addChosen (false);
    const auto& chain = f.w().scene.devicesOn (1);
    REQUIRE (chain.size() == 2);
    CHECK (f.view->views().isInFront (View::mixer));
    auto* device = f.session.project().device (chain[1].number);
    REQUIRE (device != nullptr);
    CHECK (device->windowState->isWindowShowing());
    device->windowState->closeWindowExplicitly();
}

TEST_CASE ("an effect is only offered its own presets", "[ui][picker]")
{
    LibraryFixture f ("a = track.add('A')\nd = device.add(a, 'reverb')\n");
    auto& picker = f.pick ({ .what = What::changeSound, .track = 1, .afterDevice = 1 });
    CHECK (picker.getTitle() == "Presets of Reverb");
    CHECK (picker.kinds().entries().size() == 1);
    int count = 0;
    REQUIRE (picker.sounds().chooseFirst());
    for (int last = -1; picker.sounds().chosenRow() != last; ++count)
    {
        CHECK (picker.sounds().chosen()->entry.id.starts_with ("reverb"));
        last = picker.sounds().chosenRow();
        picker.sounds().step (1);
    }
    CHECK (count > 3);
    picker.addChosen (false);
    CHECK (f.w().scene.devicesOn (1).front().number == 1);   // in place, and what a chain adds stands behind it
}

TEST_CASE ("an example can come along as the first clip, for as long as the section it starts in", "[ui][picker]")
{
    LibraryFixture f ("song.key = Am\nsection.add('Verse', at=1)\nsection.add('Chorus', at=5)\nb = track.add('Bass')\n");
    f.state.addsPhrase = true;
    auto& picker = f.pick ({ .what = What::sound });
    picker.searchFor ("Glass Bell");
    REQUIRE (picker.sounds().chooseFirst (false));
    REQUIRE (picker.withPhrase().isVisible());
    CHECK (picker.withPhrase().getToggleState());
    picker.addChosen (false);
    REQUIRE (f.w().scene.clipList().size() == 1);
    const auto& clip = f.w().scene.clipList().front();
    CHECK (clip.start == 0);
    CHECK (clip.length == 4 * f.w().scene.bar());
    CHECK (std::ranges::count (f.w().selection.clips(), clip.number) == 1);

    // It is what was heard.
    const auto fit = commands::fitFor (f.session.project(), 0);
    const auto phrase = commands::phraseFor (*library::Catalog::get().presetOf ("wavetable/Glass Bell"), fit);
    std::size_t count = 0;
    for (auto& [track, notes] : patterns::notesIn (f.session.project(), patterns::all (f.session.project()).front()))
        for (auto& n : notes) { CHECK (fit.key->contains (n.pitch)); ++count; }
    CHECK (count == phrase.notes.size());
}

TEST_CASE ("an example can come along in a song or a section that is shorter than it", "[ui][picker]")
{
    for (const std::string start : { "clip.add(b, at=1, len=1bar, notes='C2@1')", "section.add('Hit', at=1); section.add('Verse', at=2)" })
    {
        LibraryFixture f ("b = track.add('Bass')\n" + start);
        const auto before = f.w().scene.clipList().size();
        const auto bar = f.w().scene.bar();
        const bool isInSection = ! f.w().scene.sectionList().empty();
        f.state.addsPhrase = true;
        auto& picker = f.pick ({ .what = What::sound });
        picker.searchFor ("Glass Bell");
        REQUIRE (picker.sounds().chooseFirst (false));
        picker.addChosen (false);
        REQUIRE (f.w().scene.clipList().size() == before + 1);

        const auto& clip = f.w().scene.clipList().back();
        const auto* pattern = f.w().scene.pattern (clip.pattern);
        REQUIRE (pattern != nullptr);
        CHECK (pattern->length > bar);
        CHECK (clip.length == (isInSection ? bar : pattern->length));
    }
}

TEST_CASE ("the inputs are listed with their levels, and one becomes a track to record on", "[ui][picker]")
{
    LibraryFixture f;
    auto& picker = f.pick ({ .what = What::sound });
    picker.kinds().choose ("record");
    CHECK (picker.inputs().isVisible());
    CHECK_FALSE (picker.sounds().isVisible());
    picker.inputs().show ({ { "in 1", "Microphone" }, { "in 2", "Line" } });
    picker.inputs().choose (1);
    REQUIRE (picker.inputs().chosen() != nullptr);
    CHECK (picker.keyPressed (up));
    CHECK (picker.inputs().chosen()->name == "Microphone");
    const int before = f.numTracks();
    picker.addChosen (false);
    CHECK (f.numTracks() == before + 1);
    CHECK (f.w().scene.track (f.w().selection.track())->name == "Voice");

    // Its editor waits for a recording instead of asking for a sound.
    auto& notes = f.in<NotesView>();
    CHECK (notes.recordPanel().isVisible());
    CHECK_FALSE (notes.audioView().isVisible());
    f.w().selectTrack (1);
    CHECK_FALSE (notes.recordPanel().isVisible());
}

TEST_CASE ("a microphone or an empty track that is added while a drum is selected goes below all drums", "[ui][picker]")
{
    Beat f;
    for (const bool isInput : { true, false })
    {
        f.w().selectTrack (f.kick);
        auto& picker = f.pick ({ .what = What::sound });
        if (isInput)
        {
            picker.kinds().choose ("record");
            picker.inputs().show ({ { "in 1", "Microphone" } });
        }
        else picker.kinds().choose ("empty");
        picker.addChosen (false);

        const auto* added = f.w().scene.track (f.w().selection.track());
        REQUIRE (added != nullptr);
        CHECK (added->number != f.kick);
        CHECK (added->parent == 0);
    }
}

TEST_CASE ("things dragged from the picker land in the song under it", "[ui][picker]")
{
    LibraryFixture f;
    auto& picker = f.pick ({ .what = What::sound });
    const auto bell = LibraryFixture::sound ("Glass Bell");
    auto& headers = f.in<TrackList>();
    const auto at = headers.newTrackStrip().getCentre();
    const juce::var dragged (new DraggedItems ({ bell }));
    const juce::DragAndDropTarget::SourceDetails details (dragged, &picker, f.view->getLocalPoint (&headers, at));

    f.view->dragOperationStarted (details);
    f.view->itemDragMove (details);
    CHECK (f.view->guide().words() == "New track: Glass Bell");
    f.view->itemDragExit (details);
    f.view->dragOperationEnded (details);
    CHECK (f.view->picker() == &picker);                    // back, as nothing was dropped
    CHECK (picker.getAlpha() == 1.0f);

    f.view->dragOperationStarted (details);
    f.view->itemDropped (details);
    f.view->dragOperationEnded (details);
    CHECK (f.view->picker() == nullptr);
    CHECK (f.numTracks() == 3);
}

TEST_CASE ("examples that were made ahead start at once, also after a restart", "[ui][picker][library]")
{
    const juce::TemporaryFile place ("examples");
    const auto folder = place.getFile();
    const auto bell = LibraryFixture::sound ("Glass Bell");
    const MadePhrases::Wanted wanted { bell.id(), *library::Catalog::get().presetOf (bell.id()), {} };
    const auto wait = [] (auto isDone) { const auto start = juce::Time::getMillisecondCounterHiRes(); while (! isDone()) juce::Thread::sleep (1); return juce::Time::getMillisecondCounterHiRes() - start; };

    std::size_t length = 0;
    {
        MadePhrases phrases (folder);
        CHECK (phrases.find (wanted) == nullptr);
        phrases.makeSoon ({ wanted });
        (void) wait ([&] { return phrases.find (wanted) != nullptr; });
        length = phrases.find (wanted)->left.size();
        CHECK (length > 10000);
        phrases.finish();
    }

    MadePhrases again (folder);
    CHECK (again.find (wanted) == nullptr);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    const auto read = again.load (wanted);
    CHECK (juce::Time::getMillisecondCounterHiRes() - start < 80);
    REQUIRE (read != nullptr);
    CHECK (read->left.size() == length);

    // In another key it is another one.
    auto other = wanted;
    other.fit.key = MusicalKey::parse ("F#m");
    CHECK (again.load (other) == nullptr);
    folder.deleteRecursively();
}
