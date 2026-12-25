#include "../PretendCards.h"
#include "EngineFixture.h"
#include "recording/Inputs.h"

using namespace daw;

TEST_CASE_METHOD (test::EngineFixture, "the microphone is there the first time the inputs are opened", "[recording]")
{
    auto& devices = engine->getDeviceManager();
    devices.deviceManager.addAudioDeviceType (std::make_unique<test::Cards>());
    devices.deviceManager.setCurrentAudioDeviceType ("Pretend", true);
    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.outputDeviceName = "Speakers";
    REQUIRE (devices.deviceManager.initialise (0, 2, nullptr, false, {}, &setup).isEmpty());
    devices.deviceManager.dispatchPendingMessages();
    devices.dispatchPendingUpdates();

    const auto project = newProject();
    recording::Inputs inputs (*project);
    REQUIRE (inputs.audioInputs().empty());

    // No message is handled in between, as when a click opens the list.
    const auto opened = inputs.openAudioInputs();
    INFO ((opened ? "" : opened.error().message));
    REQUIRE (opened);
    REQUIRE (! inputs.audioInputs().empty());
    CHECK (inputs.audioInputs().front().name == "Desk microphone");
}
