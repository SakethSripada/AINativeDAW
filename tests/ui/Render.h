#pragma once

#include "engine/Export.h"
#include <catch2/catch_test_macros.hpp>

namespace daw::test
{
/** The whole project as it sounds. */
inline juce::AudioBuffer<float> render (const Project& project)
{
    const juce::TemporaryFile file (".wav");
    ExportOptions options;
    options.file = file.getFile();
    const auto job = Export::create (project, options);
    REQUIRE (job);
    REQUIRE ((*job)->renderNow());

    juce::WavAudioFormat wav;
    const std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.getFile().createInputStream().release(), true));
    REQUIRE (reader != nullptr);
    juce::AudioBuffer<float> audio (2, (int) reader->lengthInSamples);
    reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
    return audio;
}
}
