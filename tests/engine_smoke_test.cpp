#include <catch2/catch_test_macros.hpp>
#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion;
using namespace tracktion::literals;

TEST_CASE ("a MIDI clip through a synth renders audible audio", "[engine]")
{
    te::Engine engine { "AINativeDAW-tests" };
    auto edit = te::Edit::createSingleTrackEdit (engine);
    auto* track = te::getAudioTracks (*edit)[0];

    auto synth = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {});
    track->pluginList.insertPlugin (synth, 0, nullptr);

    auto clip = track->insertMIDIClip ({ 0_tp, 2_tp }, nullptr);
    clip->getSequence().addNote (60, 0_bp, 2_bd, 100, 0, nullptr);

    juce::TemporaryFile output (".wav");
    REQUIRE (te::Renderer::renderToFile (*edit, output.getFile(), false));

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (output.getFile()));
    REQUIRE (reader != nullptr);

    juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
    CHECK (reader->lengthInSamples > (juce::int64) reader->sampleRate);
    CHECK (audio.getMagnitude (0, audio.getNumSamples()) > 0.01f);
}
