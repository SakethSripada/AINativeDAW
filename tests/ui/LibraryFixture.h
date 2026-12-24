#pragma once

#include "EngineFixture.h"
#include "UiFixture.h"
#include "commands/Query.h"
#include "devices/DevicePlugin.h"
#include "library/Catalog.h"
#include "library/KeptSounds.h"
#include "ui/library/Picker.h"
#include "ui/library/Placing.h"
#include <catch2/catch_test_macros.hpp>

namespace daw::test
{
using namespace daw::ui;

/** The window with a library that has a folder of sounds. */
struct LibraryFixture : UiFixture
{
    using What = PickerRequest::What;

    juce::File root = juce::File::createTempFile ("library"), folder = root.getChildFile ("Pack");
    LibraryState state;
    juce::String said;
    library::SoundLibrary sounds { root.getChildFile ("cache") };
    library::KeptSounds kept;
    MadePhrases phrases;
    SoundPlayer player { engine->getDeviceManager().deviceManager };

    explicit LibraryFixture (const std::string& script = "track.add('Kick')\ntrack.add('Bass')\n") : UiFixture (script)
    {
        INFO (problem);
        REQUIRE (problem.empty());
        for (auto* name : { "Kicks/kick_dusty_01.wav", "Kicks/kick_dusty_02.wav", "Snares/snare_tight.wav", "Loops/keys_loop_120_Fm.wav" }) addSound (name);
        sounds.setFolders ({ { folder } });
        sounds.waitUntilRead();
        makeView();
    }

    ~LibraryFixture()
    {
        view.reset();
        player.stop();
        root.deleteRecursively();
    }

    void makeView()
    {
        view.reset();
        MainView::Host host;
        host.browser.emplace (LibraryView::Host { sounds, kept, player, phrases, state, {}, {} });
        view = std::make_unique<MainView> (session, transport, std::move (host));
        view->setSize (1600, 1000);
        view->setVisible (true);        // only what is visible can be dropped on
        w().onProblem = [this] (juce::String text) { said = text; };
    }

    juce::File addSound (const juce::String& name)
    {
        const auto file = folder.getChildFile (name);
        REQUIRE (file.getParentDirectory().createDirectory());
        writeConstant (file, 0.5f, 88200);        // two seconds
        return file;
    }

    Workspace& w()              { return view->state(); }
    LibraryView& library()      { return *view->library(); }
    juce::ListBox& list()       { return library().sounds().box(); }

    static int rowIn (const std::vector<SoundRow>& rows, const juce::String& text)
    {
        const auto found = std::ranges::find (rows, text, &SoundRow::text);
        return found != rows.end() ? (int) (found - rows.begin()) : -1;
    }

    bool lists (const juce::String& text)       { return rowIn (library().contents().rows(), text) >= 0; }
    int rowOf (const juce::String& text)
    {
        INFO (text);
        const int row = rowIn (library().contents().rows(), text);
        REQUIRE (row >= 0);
        return row;
    }

    /** Opens or closes a branch as a click on it does. */
    void open (const juce::String& branch)      { library().contents().toggle (rowOf (branch)); library().sounds().update(); }

    LibraryItem item (const juce::String& search)
    {
        library().searchFor (search);
        for (int i = 0; i < (int) library().contents().rows().size(); ++i)
            if (const auto* found = library().contents().itemAt (i)) return *found;
        FAIL ("nothing found for " << search);
        std::abort();
    }

    static LibraryItem sound (const std::string& idOrName)
    {
        const auto entry = library::Catalog::get().choose (idOrName);
        INFO (idOrName);
        REQUIRE (entry);
        return LibraryItem::of (*entry);
    }

    /** Lets go of items over a point of a view, and gives the words that were beside the pointer until then. */
    juce::String dropOn (juce::Component& c, juce::Point<int> p, LibraryItems items)
    {
        const juce::var dragged (new DraggedItems (std::move (items)));
        juce::DragAndDropTarget::SourceDetails details (dragged, &library(), view->getLocalPoint (&c, p));
        REQUIRE (view->isInterestedInDragSource (details));
        view->itemDragMove (details);
        const auto words = view->guide().words();
        view->itemDropped (details);
        INFO (said);
        CHECK (said.isEmpty());
        return words;
    }

    Picker& pick (PickerRequest request)
    {
        view->pick (request);
        REQUIRE (view->picker() != nullptr);
        return *view->picker();
    }

    int numTracks() const       { return (int) session.project().tracks().size(); }

    std::vector<std::string> instruments (int track)
    {
        std::vector<std::string> found;
        for (auto* plugin : session.project().devicesOn (trackRef (track)))
            if (auto* device = dynamic_cast<devices::DevicePlugin*> (plugin); device != nullptr && plugin->isSynth()) found.emplace_back (device->type()->id);
        return found;
    }

    int clipsOn (int track)     { return (int) std::ranges::count (w().scene.clipList(), track, &ClipItem::owner); }

    template <typename View> View& in()
    {
        auto* found = UiFixture::find<View> (*view);
        REQUIRE (found != nullptr);
        return *found;
    }

    std::string get (const std::string& text)
    {
        const auto done = commands::read (session, text, {});
        return done ? done->substr (done->find ('=') + 1) : "error: " + done.error().message;
    }

    void run (const std::string& script)
    {
        const auto done = session.run (script, {});
        INFO ((done ? std::string() : done.error().message));
        REQUIRE (done);
    }

    /** All of a project but what differs between any two. */
    static juce::String textOf (LibraryFixture& f)
    {
        auto copy = f.session.project().edit().state.createCopy();
        copy.removeChild (copy.getChildWithName (ids::project), nullptr);
        copy.removeChild (copy.getChildWithName (te::IDs::TRANSPORT), nullptr);
        for (auto& id : { te::IDs::lastSignificantChange, te::IDs::projectID, te::IDs::creationTime }) copy.removeProperty (id, nullptr);
        return copy.toXmlString();
    }
};
}
