#include "commands/SessionFixture.h"
#include "commands/PresetCommands.h"
#include "commands/SoundUse.h"
#include "commands/TrackCommands.h"
#include "devices/Catalog.h"
#include "devices/DevicePlugin.h"
#include "engine/ProjectFile.h"
#include "library/Presets.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace daw;
using namespace daw::commands;

namespace
{
juce::Identifier toIdentifier (std::string_view id)     { return juce::Identifier (juce::String::fromUTF8 (id.data(), (int) id.size())); }

/** What changing the sound of a track does: another instrument with a preset, and its name. */
std::function<Status (Transaction&)> sound (std::string device, std::string preset, std::string name)
{
    return [=] (Transaction& t) -> Status
    {
        if (const auto used = SoundUse::run (t, { device + "/" + preset, { 1 }, {} }); ! used) return used.error();
        t.changed ({ Kind::track, 1 }, "name", t.project.nameOf ({ Kind::track, 1 }), name);
        t.project.track (1)->state.setProperty (te::IDs::name, juce::String (name), &t.project.undo());
        return Ok {};
    };
}

struct Trying : test::SessionFixture
{
    std::vector<std::pair<std::string, std::string>> list;

    Trying()
    {
        run ("t = track.add('Piano'); d = device.add(t, 'wavetable'); e = device.add(t, 'eq'); d.level = -9; u = track.add('Bass'); b = device.add(u, 'bass808'); "
             "clip.add(t, at=1, len=2bar, notes='C4@1:4 | E4@1:4')");
        for (auto device : { "wavetable", "bass808", "drum" })
            for (auto& p : presets::all()) if (p.device == device && list.size() < 10 && std::ranges::count (list, device, &std::pair<std::string, std::string>::first) < 5) list.emplace_back (device, p.name);
        REQUIRE (list.size() == 10);
        runMessages();
    }

    Session::Trial trial (int i) const                  { return { 1, list[(std::size_t) i].second, "Soft Night Piano" }; }
    void tryNumber (int i)
    {
        const auto status = session.tryOut (trial (i), sound (list[(std::size_t) i].first, list[(std::size_t) i].second, "Lead"));
        if (! status) FAIL (status.error().message);
    }

    /** Undo writes down a setting that is back at its default, which means the same as leaving it out. */
    static juce::ValueTree withoutDefaults (juce::ValueTree state)
    {
        for (auto child : state)
        {
            const auto device = child.hasType (te::IDs::PLUGIN) ? devices::findType (child[ids::deviceType].toString().toStdString()) : nullptr;
            if (const auto processor = device != nullptr ? device->create() : nullptr)
                for (auto& p : processor->parameters())
                    if (auto values = child.getChildWithName ("DAW_VALUES"); values.hasProperty (toIdentifier (p.storedId())) && (float) values[toIdentifier (p.storedId())] == p.defaultValue)
                        values.removeProperty (toIdentifier (p.storedId()), nullptr);
            withoutDefaults (child);
        }
        return state;
    }

    juce::ValueTree flushed()                           { return withoutDefaults (SessionFixture::flushed()); }

    /** The project's file as it would be written. */
    juce::ValueTree file()
    {
        auto state = session.withoutTrial (projectfile::capture (session.project()).state);
        state.removeChild (state.getChildWithName (ids::project), nullptr);
        state.removeProperty (te::IDs::lastSignificantChange, nullptr);
        return withoutDefaults (state);
    }
};

const Session::ScriptOptions agent { "Work", "helper" };
}

TEST_CASE_METHOD (Trying, "ten sounds that were tried leave nothing behind", "[commands][trial]")
{
    run ("t1.vol = -3");
    REQUIRE (session.undo());
    const auto before = flushed();
    const auto revision = session.revision();
    const auto numSteps = session.undoableSteps().size(), numLogged = session.log().entries().size();
    const auto counters = session.project().refCounters();

    for (int i = 0; i < 10; ++i)
    {
        tryNumber (i);
        CHECK (contains (get ("t1"), "Lead"));
        CHECK (firstDifference (file(), before) == std::string());
        if (i % 3 == 0) runMessages();
    }

    CHECK_FALSE (firstDifference (flushed(), before).empty());
    CHECK (session.revision() == revision);
    REQUIRE (session.cancelTrial());
    CHECK (session.trial() == nullptr);
    CHECK (firstDifference (flushed(), before) == std::string());
    CHECK (session.undoableSteps().size() == numSteps);
    CHECK (session.log().entries().size() == numLogged);
    CHECK (session.stepsSince (revision).empty());
    for (auto& [name, value] : counters) CHECK (session.project().refCounters()[name] == value);

    REQUIRE (session.canRedo());
    REQUIRE (session.redo());
    CHECK (contains (get ("t1.vol"), "-3"));
}

TEST_CASE_METHOD (Trying, "a sound that is kept is one step with its name", "[commands][trial]")
{
    const auto before = flushed();
    const auto numSteps = session.undoableSteps().size();
    for (int i = 0; i < 4; ++i) tryNumber (i);
    REQUIRE (session.keepTrial());
    CHECK_FALSE (session.keepTrial());
    CHECK (session.undoableSteps().size() == numSteps + 1);
    CHECK (session.undoableSteps().back().label == list[3].second);
    const auto kept = flushed();
    CHECK (firstDifference (file(), kept) == std::string());

    REQUIRE (session.undo());
    CHECK (firstDifference (flushed(), before) == std::string());
    REQUIRE (session.redo());
    CHECK (firstDifference (flushed(), kept) == std::string());
}

TEST_CASE_METHOD (Trying, "canceling a sound leaves what an agent did meanwhile", "[commands][trial]")
{
    const auto before = flushed();
    const auto header = session.project().edit().state.getChildWithName (ids::project).createCopy();
    tryNumber (0);
    const auto work = "t2.vol = -7; t1.mute = on; d2.b1.gain = 4; clip.add(t2, at=5, len=1bar, notes='G4@1:2'); f = track.add('Pad')";
    run (work, agent);
    tryNumber (5);                                      // and goes on trying
    run ("t2.pan = 20", agent);

    CHECK (contains (get ("t1"), "Lead"));
    const auto saved = file();
    REQUIRE (session.cancelTrial());
    CHECK (session.undoableSteps().back().label == "Keep Soft Night Piano");
    CHECK (firstDifference (saved, flushed()) == std::string());
    CHECK (contains (get ("t1"), "Piano"));
    CHECK (contains (get ("t2.vol"), "-7"));
    CHECK (contains (get ("t1.mute"), "on"));

    // Exactly what the agent would have made of the project without the trial.
    Session other { openProject (session.project().edit().engine, [&] { auto s = before.createCopy(); s.appendChild (header, nullptr); return s; }()) };
    REQUIRE (other.run (work, agent));
    REQUIRE (other.run ("t2.pan = 20", agent));
    const auto withoutRevision = [] (const Session& from, const char* what) { const auto text = *read (from, what); return text.substr (text.find ('\n')); };
    for (auto* what : { "song", "t1", "t2", "d1", "d2", "d3" }) CHECK (withoutRevision (other, what) == withoutRevision (session, what));

    // The whole history can be walked back and forth.
    const auto end = flushed();
    while (session.canUndo()) REQUIRE (session.undo());
    while (session.canRedo()) REQUIRE (session.redo());
    CHECK (firstDifference (flushed(), end) == std::string());
}

TEST_CASE_METHOD (Trying, "a sound can be kept after someone else changed the project", "[commands][trial]")
{
    tryNumber (0);
    run ("t2.vol = -7", agent);
    REQUIRE (session.keepTrial());
    const auto& steps = session.undoableSteps();
    CHECK (steps[steps.size() - 2].label == list[0].second);
    CHECK_FALSE (steps[steps.size() - 2].isTrial);
    CHECK (session.log().entries()[session.log().entries().size() - 2].label == list[0].second);
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (contains (get ("t1"), "Piano"));
}

TEST_CASE_METHOD (Trying, "keeping a sound after the project was saved is a change to save", "[commands][trial]")
{
    tryNumber (0);
    run ("t2.vol = -7", agent);
    const int saved = session.revision();               // as a document remembers it; the file has the sound from before
    REQUIRE (session.keepTrial());
    CHECK (session.revision() != saved);
}

TEST_CASE_METHOD (Trying, "a trial ends with its track", "[commands][trial]")
{
    const bool isSettled = GENERATE (false, true);
    CAPTURE (isSettled);
    tryNumber (0);
    if (isSettled) run ("t2.vol = -7", agent);
    run ("track.delete(t1)", agent);
    CHECK (session.trial() == nullptr);
    CHECK_FALSE (session.keepTrial());

    // It comes back with the sound that was chosen, not the one that was tried.
    REQUIRE (session.undo());
    CHECK (contains (get ("t1"), "Piano"));
    CHECK (session.trial() == nullptr);
    REQUIRE (session.redo());
    CHECK (session.project().track (1) == nullptr);
}

TEST_CASE_METHOD (Trying, "an agent isn't told of a conflict with a sound that was only tried", "[commands][trial]")
{
    auto options = agent;
    options.base = session.revision();
    tryNumber (0);
    run ("t1.name = 'Keys'", options);
    CHECK (session.stepsSince (*options.base).size() == 2);
    run ("t1.pan = 10", options);
    REQUIRE (session.cancelTrial());
    run ("t1.name = 'Keys'", options);

    // Once it is kept, it is a change like any other.
    tryNumber (1);
    REQUIRE (session.keepTrial());
    CHECK (contains (errorFrom ("t1.name = 'Organ'", options), "changed this"));
}

TEST_CASE_METHOD (Trying, "what fails or comes to nothing leaves a trial and the redo steps alone", "[commands][trial]")
{
    const bool canRedo = GENERATE (true, false);
    run ("t1.vol = -3");
    if (canRedo) REQUIRE (session.undo());
    const auto before = flushed();
    const auto numSteps = session.undoableSteps().size();
    tryNumber (0);
    CHECK_FALSE (session.run ("t2.vol = -7; t9.level = 3", agent));
    CHECK_FALSE (session.run ("x = track.add('X'); device.add(x, 'eq'); device.add(x, 'nothing')", agent));
    REQUIRE (session.run ("sound.list('nothing')", agent));
    CHECK (contains (get ("t1"), "Lead"));
    CHECK (firstDifference (file(), before) == std::string());
    tryNumber (6);
    CHECK_FALSE (session.run ("x = track.add('X'); device.add(x, 'nothing')", agent));
    REQUIRE (session.cancelTrial());
    CHECK (firstDifference (flushed(), before) == std::string());
    CHECK (session.undoableSteps().size() == numSteps);
    CHECK (session.canRedo() == canRedo);
    if (canRedo) { REQUIRE (session.redo()); CHECK (contains (get ("t1.vol"), "-3")); }
    REQUIRE (session.undo());
    CHECK_FALSE (contains (get ("t1.vol"), "-3"));
}

TEST_CASE_METHOD (Trying, "undo takes back a trial, and an agent's undo goes past it", "[commands][trial]")
{
    run ("t2.vol = -7", agent);
    const auto before = flushed();
    tryNumber (0);
    REQUIRE (session.undo ("helper"));
    CHECK_FALSE (contains (get ("t2.vol"), "-7"));
    CHECK (contains (get ("t1"), "Lead"));
    REQUIRE (session.redo ("helper"));
    CHECK (contains (get ("t1"), "Lead"));
    REQUIRE (session.undo());
    CHECK (session.trial() == nullptr);
    CHECK (firstDifference (flushed(), before) == std::string());
    CHECK (contains (get ("t2.vol"), "-7"));
}

TEST_CASE_METHOD (Trying, "a drag in the middle of a trial stays when the sound goes", "[commands][trial]")
{
    tryNumber (0);
    REQUIRE (session.beginGesture ("Level"));
    CHECK_FALSE (session.tryOut (trial (1), sound (list[1].first, list[1].second, "Lead")));
    CHECK_FALSE (session.cancelTrial());
    REQUIRE (session.updateGesture ({ { Ref { Kind::track, 1 }, "vol", "-5" } }));
    session.commitGesture();
    REQUIRE (session.cancelTrial());
    CHECK (contains (get ("t1.vol"), "-5"));
    CHECK (contains (get ("t1"), "Piano"));
}

TEST_CASE_METHOD (Trying, "a trial that fails or reaches for other tracks ends as if it had never been", "[commands][trial]")
{
    const auto before = flushed();
    tryNumber (0);
    CHECK_FALSE (session.tryOut (trial (0), sound ("wavetable", "No such preset", "Lead")));
    CHECK (session.trial() == nullptr);
    CHECK (firstDifference (flushed(), before) == std::string());

    const auto elsewhere = session.tryOut (trial (0), [] (Transaction& t) { const auto done = TrackAdd::run (t, { "New" }); return done ? Status (Ok {}) : Status (done.error()); });
    REQUIRE_FALSE (elsewhere);
    CHECK (contains (elsewhere.error().message, "can't change t3"));
    CHECK (firstDifference (flushed(), before) == std::string());
    CHECK_FALSE (session.tryOut ({ 9, "Nothing", "Nothing" }, [] (Transaction&) { return Status (Ok {}); }));
}

TEST_CASE_METHOD (Trying, "settings, macros and modulators that a sound replaces come back", "[commands][trial]")
{
    // The preset is loaded into the instrument that is there, and brings effects and macros of its own.
    std::string first, second;
    for (auto& p : presets::all())
        if (p.device == "wavetable" && ! p.following.empty() && ! p.macros.empty()) (first.empty() ? first : second) = p.name;
    REQUIRE_FALSE (second.empty());
    run ("preset.load(d1, '" + first + "'); d1.level = -14");
    runMessages();

    // As text, because a value can be stored or be the default and still be the same.
    const auto everything = [&]
    {
        std::string all = get ("t1");
        for (auto* m : session.project().modulatorsOn ({ Kind::track, 1 })) all += "\n" + get (Ref { Kind::modulator, Project::numberOf (m->state) }.toString());
        for (auto* d : session.project().devicesOn ({ Kind::track, 1 }))    all += "\n" + get (Ref { Kind::device, Project::numberOf (d->state) }.toString());
        return all;
    };
    const auto before = everything();
    const auto state = flushed();

    const auto change = [&] (Transaction& t) -> Status { const auto done = PresetLoad::run (t, { { 1 }, second }); return done ? Status (Ok {}) : Status (done.error()); };
    REQUIRE (session.tryOut (trial (0), change));
    runMessages();
    CHECK (everything() != before);
    CHECK (firstDifference (file(), state).empty());
    run ("t2.vol = -7", agent);
    REQUIRE (session.cancelTrial());
    runMessages();
    CHECK (everything() == before);
    CHECK (contains (get ("t2.vol"), "-7"));
    REQUIRE (session.undo());
    REQUIRE (session.redo());
    runMessages();
    CHECK (everything() == before);
}
