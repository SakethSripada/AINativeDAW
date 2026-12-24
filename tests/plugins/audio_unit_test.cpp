#include "EngineFixture.h"

#if JUCE_MAC
#include "commands/Query.h"
#include "engine/ProjectFile.h"
#include "plugins/PluginLibrary.h"
#include "plugins/PluginParameters.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

/** Every Mac has a few Audio Units of Apple's own. */
namespace
{
struct Fixture : test::EngineFixture
{
    commands::Session session { newProject() };
    plugins::PluginLibrary& library = plugins::PluginLibrary::of (*engine);

    Fixture()
    {
        library.forgetAll();
        const auto found = library.scanNow ({});
        for (auto& b : library.blocked()) UNSCOPED_INFO (b.name << ": " << b.explanation());
        INFO (found.toString());
        REQUIRE (library.find ("AUDelay"));
        REQUIRE (library.find ("DLSMusicDevice"));
    }

    void run (const std::string& script)
    {
        const auto outcome = session.run (script, {});
        if (! outcome) FAIL (outcome.error().message);
    }

    static te::ExternalPlugin& plugin (const commands::Session& s, int number) { return dynamic_cast<te::ExternalPlugin&> (*s.project().device (number)); }
};
}

TEST_CASE_METHOD (Fixture, "Audio Units of the system play, and are saved with their settings", "[plugins][au]")
{
    CHECK (library.find ("DLSMusicDevice")->isInstrument);
    CHECK_FALSE (library.find ("AUDelay")->isInstrument);

    run ("k = track.add('Keys'); device.add(k, 'DLSMusicDevice'); device.add(k, 'AUDelay'); clip.add(k, at=1, len=1bar, notes='C4@1:2')");
    REQUIRE (plugin (session, 1).getAudioPluginInstance() != nullptr);
    REQUIRE (plugin (session, 2).getAudioPluginInstance() != nullptr);

    const auto audio = renderAudio (session.project(), { .bitDepth = 32 });
    CHECK (audio.getMagnitude (0, audio.getNumSamples()) > 0.001f);

    // Any setting will do, away from where it is.
    te::AutomatableParameter* knob = nullptr;
    for (auto* p : plugin (session, 2).getAutomatableParameters())
        if (! plugins::isEngines (plugin (session, 2), p)) { knob = p; break; }
    REQUIRE (knob != nullptr);
    const auto id = knob->paramID;
    const float wanted = knob->getCurrentValue() > 0.5f ? 0.25f : 0.75f;
    knob->setParameter (wanted, juce::sendNotificationSync);

    juce::TemporaryFile file (projectfile::extension);
    REQUIRE (projectfile::save (session.project(), file.getFile()));
    auto opened = projectfile::open (*engine, file.getFile());
    REQUIRE (opened);
    const commands::Session again (std::move (*opened));
    REQUIRE (plugin (again, 2).getAudioPluginInstance() != nullptr);
    CHECK (plugin (again, 2).getAutomatableParameterByID (id)->getCurrentValue() == Approx (wanted).margin (0.01));
}
#endif
