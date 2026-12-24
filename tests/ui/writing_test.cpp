#include "UiFixture.h"
#include "commands/MidiFileCommands.h"
#include "ui/browser/Placing.h"
#include "ui/controls/SwingButton.h"
#include "ui/devices/DevicesView.h"
#include "ui/devices/displays/ArpSteps.h"
#include "ui/support/KeyMenu.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::ui;
using daw::test::UiFixture;

/** The tools of the note editors and the views of note effects. */
namespace
{
constexpr Ticks beat = notation::ticksPerBeat;

struct Writing : UiFixture
{
    explicit Writing (const std::string& script = "k = track.add('Keys'); clip.add(k, at=1, len=1bar, notes='[C4 E4]@1:1 G4@3:1')") : UiFixture (script)
    {
        INFO (problem);
        REQUIRE (problem.empty());
        view->setSize (1600, 1000);
        view->state().selectTrack (1);
        view->editors().show (Editor::notes);
    }

    NotesView& notesView()                  { return dynamic_cast<NotesView&> (*view->editors().currentPane()); }
    const NoteList& notes()                 { return view->state().scene.pattern (1)->notes.at (1); }
    std::string value (Ref ref, std::string_view property)      { return commands::Registry::get().findProperty (ref.kind, property)->get (session.project(), ref); }

    /** Chooses an entry by its path: "Song>50 %". */
    static bool choose (const juce::PopupMenu& menu, const juce::String& path)
    {
        const auto first = path.upToFirstOccurrenceOf (">", false, false), rest = path.fromFirstOccurrenceOf (">", false, false);

        for (juce::PopupMenu::MenuItemIterator i (menu); i.next();)
        {
            auto& item = i.getItem();
            if (item.text != first || ! item.isEnabled) continue;
            if (item.subMenu != nullptr) return choose (*item.subMenu, rest);
            item.action();
            return true;
        }

        return false;
    }
};
}

TEST_CASE_METHOD (Writing, "note tools change the selection, or everything without one", "[ui][notes][writing]")
{
    NoteActions actions (view->state(), notesView().viewState());
    REQUIRE (choose (actions.toolsMenu(), "Strum>Up, slow"));
    CHECK (notes()[0].start == 0);
    CHECK (notes()[1].start > 0);
    view->perform (Action::undo);
    CHECK (notes()[1].start == 0);

    view->state().selection.setNotes ({ { view->state().selection.pattern(), 1, 2 * beat, 67 } });
    REQUIRE (choose (actions.toolsMenu(), "Chop>1/8"));
    CHECK (notes().size() == 4);
    CHECK (view->state().selection.notes().size() == 2);
}

TEST_CASE_METHOD (Writing, "half of a quantize goes half of the way", "[ui][notes][writing]")
{
    notation::Note late;
    late.start = 200;
    late.length = beat;
    REQUIRE (setNotes (view->state(), 1, "Move", { { 1, { late } } }));
    NoteActions actions (view->state(), notesView().viewState());
    REQUIRE (choose (actions.toolsMenu(), "Quantize>50 %"));
    CHECK (notes()[0].start == 100);
}

TEST_CASE_METHOD (Writing, "chords from the menu keep to the key", "[ui][notes][writing]")
{
    REQUIRE (session.setProperty ({ Kind::song, 0 }, "key", "C"));
    view->state().selection.setNotes ({ { view->state().selection.pattern(), 1, 2 * beat, 67 } });
    NoteActions actions (view->state(), notesView().viewState());
    REQUIRE (choose (actions.toolsMenu(), "Chord>Seventh in the key"));
    std::vector<int> pitches;
    for (auto& n : notes()) if (n.start == 2 * beat) pitches.push_back (n.pitch);
    CHECK (pitches == std::vector { 67, 71, 74, 77 });
}

TEST_CASE_METHOD (Writing, "swing is chosen for the song, a pattern and a track", "[ui][writing][swing]")
{
    ShownNotes shown (view->state());
    shown.update();
    SwingButton button (view->state(), shown);
    REQUIRE (choose (button.menu(), "Song>67 %, triplets"));
    CHECK (value ({ Kind::song, 0 }, "swing") == "67%");
    REQUIRE (choose (button.menu(), "This pattern>30 %"));
    CHECK (value ({ Kind::pattern, 1 }, "swing") == "30%");
    REQUIRE (choose (button.menu(), "Keys takes>None, stays on the grid"));
    CHECK (value (trackRef (1), "swing") == "0%");
    REQUIRE (choose (button.menu(), "This pattern>As the song"));
    CHECK (value ({ Kind::pattern, 1 }, "swing") == "song");

    button.update();
    CHECK (button.getTitle() == "Swing 67 %");
    REQUIRE (choose (button.menu(), "Play the song like this pattern"));
    CHECK (value ({ Kind::song, 0 }, "groove") != "none");
    REQUIRE (choose (button.menu(), "Remove the song's groove"));
    CHECK (value ({ Kind::song, 0 }, "groove") == "none");
}

TEST_CASE_METHOD (Writing, "the key can be any scale", "[ui][writing][scales]")
{
    REQUIRE (session.setProperty ({ Kind::song, 0 }, "key", "D"));
    juce::PopupMenu menu;
    addOtherScales (menu, view->state());
    REQUIRE (choose (menu, "Other scales>D dorian"));
    CHECK (value ({ Kind::song, 0 }, "key") == "D dorian");
    CHECK (notesView().viewState().key->contains (65));
    CHECK_FALSE (notesView().viewState().key->contains (66));
}

TEST_CASE ("the piano roll's toolbar fits the narrowest window", "[ui][notes][writing]")
{
    Writing f ("a = track.add('Kick'); b = track.add('Bass'); g = track.group('Beat', [a, b]); clip.add(g, at=1, len=1bar, notes='Kick: 1 3\nBass: C2@1:1'); song.swing = 67");
    f.view->state().selectTrack (2);
    f.view->setSize (1100, 700);

    auto* row = test::UiFixture::find<ToolRow> (f.notesView());
    REQUIRE (row != nullptr);
    std::vector<juce::Component*> controls;
    int inMenu = 0;
    for (auto* c : row->getChildren()) if (c->isVisible()) controls.push_back (c); else inMenu += row->isInMenu (*c);
    REQUIRE (controls.size() + (std::size_t) inMenu >= 11);
    REQUIRE (inMenu <= 3);

    for (auto* c : controls)
        for (auto* other : controls)
        {
            INFO (c->getTitle() << " " << c->getBounds().toString() << " and " << other->getTitle() << " " << other->getBounds().toString());
            CHECK ((c == other || ! c->getBounds().intersects (other->getBounds())));
        }
}

TEST_CASE_METHOD (Writing, "MIDI files are dropped on tracks and beside them", "[ui][writing][midi]")
{
    const juce::TemporaryFile folder ("");
    const auto file = folder.getFile().withFileExtension ("mid");
    REQUIRE (session.perform<commands::MidiExport> ({ file.getFullPathName().toStdString() }));
    REQUIRE (view->isInterestedInFileDrag ({ file.getFullPathName() }));
    const auto items = placing::itemsFrom ({ file.getFullPathName() });
    REQUIRE (items.size() == 1);

    // It holds notes, so it isn't something that a track or a chain can play them with.
    CHECK_FALSE (placing::onTrack (view->state(), 1, items));
    CHECK_FALSE (placing::inChain (view->state(), 1, 0, items));

    const auto clips = view->state().scene.clipList().size(), tracks = view->state().scene.trackList().size();
    REQUIRE (view->state().run ("Drop", *placing::asClips (view->state(), 1, 8 * beat, items)));
    CHECK (view->state().scene.clipList().size() == clips + 1);
    CHECK (view->state().scene.trackList().size() == tracks);
    REQUIRE (view->state().run ("Drop", *placing::asClips (view->state(), 0, 0, items)));
    CHECK (view->state().scene.trackList().size() == tracks + 1);

    // Behind a change of meter it still lands on the bar where it was let go.
    REQUIRE (session.run ("meter.set(at=5, meter='3/4'); tempo.set(at=5, bpm=90)", {}));
    REQUIRE (view->state().run ("Drop", *placing::asClips (view->state(), 0, view->state().scene.bars().startOf (7), items)));
    CHECK (view->state().scene.clipList().back().start == 22 * beat);
    CHECK (view->state().scene.tempoAt (22 * beat) == 90);
    file.deleteFile();
}

TEST_CASE ("steps of an arpeggiator are drawn with the mouse", "[ui][devices][writing]")
{
    Writing f ("k = track.add('Keys'); d = device.add(k, 'arp'); d.pattern = 'x x x x'");
    f.view->editors().show (Editor::devices);
    auto* shown = dynamic_cast<DevicesView&> (*f.view->editors().currentPane()).panel (1);
    REQUIRE (shown != nullptr);
    auto& panel = *shown;
    panel.refresh();
    REQUIRE (UiFixture::find<ArpSteps> (panel) != nullptr);
    auto& steps = *UiFixture::find<ArpSteps> (panel);
    const auto pattern = [&] { panel.refresh(); return ShownDevice (f.view->state(), 1).builtIn()->dataText (0); };
    const auto step = [] (int index) { return juce::Point<int> (index * 44 + 10, 30); };

    UiFixture::click (steps, step (1));
    CHECK (pattern() == "x - x x");
    UiFixture::click (steps, step (1));
    CHECK (pattern() == "x x x x");
    UiFixture::click (steps, step (4));
    CHECK (pattern() == "x x x x x");

    UiFixture::drag (steps, step (2), step (2).translated (0, 27));
    CHECK (pattern() == "x x x!50 x x");
    f.view->perform (Action::undo);         // the drag is one step
    CHECK (pattern() == "x x x x x");
}
