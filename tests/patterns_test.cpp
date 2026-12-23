#include "engine/EngineHost.h"
#include "model/Patterns.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

namespace
{
namespace te = tracktion;
using Catch::Approx;

/** Records the note-ons that reach a track's plugin chain, with their edit times. */
class NoteProbe final : public te::Plugin
{
public:
    static constexpr const char* xmlTypeName = "noteProbe";
    struct Event { int pitch; double seconds; };
    static inline std::vector<Event> events;

    explicit NoteProbe (te::PluginCreationInfo info) : Plugin (info) {}
    ~NoteProbe() override { notifyListenersOfDeletion(); }

    juce::String getName() const override              { return "Note Probe"; }
    juce::String getPluginType() override              { return xmlTypeName; }
    juce::String getSelectableDescription() override   { return getName(); }
    void initialise (const te::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
    bool takesMidiInput() override                     { return true; }
    bool producesAudioWhenNoAudioInput() override      { return true; }     // or the renderer skips the track
    BusLayout getBusses() const override               { return BusLayout::singleStereoInOut(); }

    void applyToBuffer (const te::PluginRenderContext& context) override
    {
        if (context.bufferForMidiMessages != nullptr)
            for (auto& m : *context.bufferForMidiMessages)
                if (m.isNoteOn())
                    events.push_back ({ m.getNoteNumber(), context.editTime.getStart().inSeconds() + m.getTimeStamp() });
    }
};

struct Fixture
{
    std::unique_ptr<te::Engine> engine = daw::createEngine ("AINativeDAW-tests");
    std::unique_ptr<te::Edit> edit;

    Fixture()
    {
        engine->getPluginManager().createBuiltInType<NoteProbe>();
        edit = daw::createEmptyEdit (*engine);
        edit->tempoSequence.getTempo (0)->setBpm (120.0);
    }

    te::AudioTrack::Ptr addChannel()
    {
        auto track = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, nullptr), nullptr);
        track->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (NoteProbe::xmlTypeName, {}), 0, nullptr);
        return track;
    }

    std::vector<NoteProbe::Event> render (te::Edit& source)
    {
        NoteProbe::events.clear();
        juce::TemporaryFile file (".wav");

        te::Renderer::Parameters parameters (source);
        parameters.destFile = file.getFile();
        parameters.audioFormat = engine->getAudioFileFormatManager().getWavFormat();
        parameters.time = { te::TimePosition(), source.getLength() };
        parameters.tracksToDo = te::toBitSet (te::getAllTracks (source));

        std::atomic<float> progress { 0.0f };
        te::Renderer::RenderTask task ("Test render", parameters, &progress, nullptr);
        while (task.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}
        INFO (task.errorMessage);
        REQUIRE (task.errorMessage.isEmpty());

        std::sort (NoteProbe::events.begin(), NoteProbe::events.end(), [] (auto& a, auto& b) { return a.seconds < b.seconds; });
        return NoteProbe::events;
    }
};
}

TEST_CASE_METHOD (Fixture, "a placed pattern loops its notes at the right times", "[patterns]")
{
    auto channel = addChannel();
    auto pattern = daw::patterns::create (*edit, "Drums", 4.0);
    daw::patterns::addNote (*edit, pattern, channel->itemID, { 36, 0.0, 0.25 });
    daw::patterns::addNote (*edit, pattern, channel->itemID, { 38, 2.5, 0.25 });
    daw::patterns::place (*edit, pattern, 4.0, 8.0);

    const auto events = render (*edit);
    for (auto& e : events) UNSCOPED_INFO ("pitch " << e.pitch << " at " << e.seconds);
    REQUIRE (events.size() == 4);
    const std::vector<std::pair<int, double>> expected { { 36, 2.0 }, { 38, 3.25 }, { 36, 4.0 }, { 38, 5.25 } };

    for (size_t i = 0; i < expected.size(); ++i)
    {
        CHECK (events[i].pitch == expected[i].first);
        CHECK (events[i].seconds == Approx (expected[i].second).margin (0.001));
    }
}

TEST_CASE_METHOD (Fixture, "editing a pattern changes every placement", "[patterns]")
{
    auto kick = addChannel(), hat = addChannel();
    auto pattern = daw::patterns::create (*edit, "Drums", 4.0);
    daw::patterns::addNote (*edit, pattern, kick->itemID, { 36, 0.0, 0.25 });

    for (int bar = 0; bar < 3; ++bar)
        daw::patterns::place (*edit, pattern, bar * 4.0, 4.0);

    CHECK (render (*edit).size() == 3);

    daw::patterns::addNote (*edit, pattern, hat->itemID, { 42, 1.0, 0.25 });   // a channel the pattern didn't use before
    CHECK (render (*edit).size() == 6);
}

TEST_CASE_METHOD (Fixture, "pattern edits undo and redo as one step", "[patterns]")
{
    auto channel = addChannel();
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction();
    auto pattern = daw::patterns::create (*edit, "Drums", 4.0);
    daw::patterns::addNote (*edit, pattern, channel->itemID, { 36, 0.0, 0.25 });
    daw::patterns::place (*edit, pattern, 0.0, 4.0);
    undo.beginNewTransaction();
    daw::patterns::addNote (*edit, pattern, channel->itemID, { 38, 1.0, 0.25 });

    CHECK (render (*edit).size() == 2);
    REQUIRE (undo.undo());
    CHECK (render (*edit).size() == 1);
    REQUIRE (undo.redo());
    CHECK (render (*edit).size() == 2);
}

TEST_CASE_METHOD (Fixture, "patterns survive saving and loading", "[patterns]")
{
    auto channel = addChannel();
    auto pattern = daw::patterns::create (*edit, "Drums", 4.0);
    daw::patterns::addNote (*edit, pattern, channel->itemID, { 36, 0.0, 0.25 });
    daw::patterns::place (*edit, pattern, 0.0, 8.0);
    edit->flushState();

    const auto xml = edit->state.toXmlString();
    te::Edit::Options options { *engine, juce::ValueTree::fromXml (xml), te::ProjectItemID::createNewID (te::ProjectID {}) };
    auto loaded = te::Edit::createEdit (options);
    REQUIRE (loaded != nullptr);
    CHECK (render (*loaded).size() == 2);
}
