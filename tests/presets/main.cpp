#include "library/PresetGates.h"
#include "library/Presets.h"
#include "library/PresetWords.h"
#include <cstdio>
#include <juce_audio_formats/juce_audio_formats.h>

/** Measures presets and says which gates they fail, for whoever makes them. Audio files are for
    listening, which no gate can replace.

        daw_preset_gates <folder> [words to search for] [--audio <folder>] [--data] */
int main (int count, char** arguments)
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const juce::StringArray all (arguments + 1, count - 1);
    const auto audioAt = all.indexOf ("--audio");
    const bool asData = all.contains ("--data");

    if (all.isEmpty())
    {
        std::puts ("daw_preset_gates <folder> [words] [--audio <folder>] [--data]");
        return 2;
    }

    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile (all[0]);
    const auto audioFolder = audioAt >= 0 ? juce::File::getCurrentWorkingDirectory().getChildFile (all[audioAt + 1]) : juce::File();
    std::string words;
    for (int i = 1; i < all.size() && ! all[i].startsWith ("--"); ++i) words += all[i].toStdString() + " ";

    // A folder that is read for the browser leaves out broken files. Here they matter.
    std::vector<daw::presets::Preset> presets;
    bool isBroken = false;
    for (const auto& entry : juce::RangedDirectoryIterator (folder, true, juce::String ("*") + daw::presets::extension))
    {
        auto preset = daw::presets::parse (entry.getFile().getFileNameWithoutExtension().toStdString(), entry.getFile().loadFileAsString());
        if (! preset)
        {
            std::printf ("%s: %s\n", entry.getFile().getFileName().toRawUTF8(), preset.error().message.c_str());
            isBroken = true;
        }
        else if (daw::presets::fit (*preset, words) > 0) presets.push_back (std::move (*preset));
    }

    std::sort (presets.begin(), presets.end(), [] (auto& a, auto& b) { return std::pair (a.category, a.name) < std::pair (b.category, b.name); });
    const auto reports = daw::test::checkAll (presets, 1, audioFolder != juce::File());
    int numFailures = 0;
    if (! asData) std::printf ("%-40s %-22s %6s %6s %6s %7s %5s %6s %6s\n", "preset", "category", "LUFS", "peak", "DC", "centre", "side", "own", "CPU %");

    for (auto& r : reports)
    {
        auto& p = r.profile;
        const auto path = daw::test::pathOf (r.preset);
        if (asData) std::printf ("%s\t%.2f\n", path.c_str(), r.correction);
        else        std::printf ("%-40s %-22s %6.1f %6.1f %6.0f %7.0f %4.0f%% %6.1f %6.2f\n", path.c_str(), r.preset.category.c_str(), p.loudness, p.truePeak, p.dc, p.centre, p.side * 100, r.ownDistance, r.cost * 100);

        if (! asData)
            for (auto& f : r.failures)
            {
                std::printf ("    %s: %s\n", f.gate.c_str(), f.reason.c_str());
                ++numFailures;
            }

        if (audioFolder != juce::File())
        {
            const auto file = audioFolder.getChildFile (juce::String (r.preset.category) + " - " + juce::String (r.preset.name) + ".wav");
            audioFolder.createDirectory();
            file.deleteFile();
            std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
            if (stream == nullptr) continue;
            const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (daw::commands::PresetSound::sampleRate).withNumChannels (2).withBitsPerSample (24));
            const float* channels[] { r.audio.left.data(), r.audio.right.data() };
            if (writer != nullptr) writer->writeFromFloatArrays (channels, 2, (int) r.audio.left.size());
        }
    }

    if (! asData) std::printf ("%d presets, %d failures\n", (int) reports.size(), numFailures);
    return isBroken || numFailures > 0 ? 1 : 0;
}
