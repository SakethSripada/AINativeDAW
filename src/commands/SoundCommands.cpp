#include "SoundCommands.h"
#include "base/Text.h"
#include "commands/AudioCommands.h"
#include "commands/DeviceText.h"
#include "devices/SampleLoader.h"
#include "dsp/analysis/PitchDetector.h"
#include "sampled/FileImport.h"
#include "sampled/SfzText.h"
#include "sampled/SoundFont.h"

namespace daw::commands
{
namespace
{
constexpr std::size_t mostFiles = 512;

std::filesystem::path pathOf (const juce::File& file)
{
    const auto text = file.getFullPathName().toStdString();
    return { std::u8string (text.begin(), text.end()) };
}

bool isSoundFont (const juce::File& file)               { return file.hasFileExtension ("sf2;sf3"); }

/** What an imported sound is owed isn't known, so the pack says where it came from instead. */
void addOrigin (sampled::PackWriter& pack, const juce::File& file, const std::string& textPath)
{
    pack.add (sampled::Credit { file.getFileName().toStdString(), {}, "see the original for its licence", {}, {} }, textPath);
}

Status import (const std::vector<juce::File>& files, const std::string& name, bool mayReplace)
{
    auto pack = sampled::PackWriter::create (sampled::packFolder(), name, mayReplace);
    if (! pack) return pack.error();

    if (isSoundFont (files.front()))
    {
        const auto count = sampled::addSoundFont (*pack, pathOf (files.front()));
        if (! count) return Error { files.front().getFileName().toStdString() + " can't be used: " + count.error().message };
        addOrigin (*pack, files.front(), "ABOUT.txt");
    }
    else
    {
        std::vector<sampled::SampleFile> samples;

        for (auto& file : files)
        {
            const auto sample = devices::readSampleFile (file);
            if (! sample) return sample.error();
            std::optional<int> key;
            if (const auto pitch = dsp::detectRootPitch (**sample)) key = juce::roundToInt (pitch->semitones);
            samples.push_back ({ pathOf (file), key });
        }

        if (auto status = sampled::addFiles (*pack, name, samples); ! status) return status;
        if (auto status = pack->write ("ABOUT.txt", "Made of " + std::to_string (files.size()) + " files of your own.\n"); ! status) return status;
        addOrigin (*pack, files.front(), "ABOUT.txt");
    }

    const auto id = pack->finish();
    return id ? Status (Ok {}) : Status (id.error());
}
}

Result<Ok> SoundList::run (Transaction& t, const Args& a)
{
    constexpr std::size_t mostInDetail = 3;
    auto text = sampled::listSounds (a.words);

    // What is on which key takes reading the sound, so only the last few of a search are told in full.
    if (const auto found = sampled::searchSounds (a.words); found.size() <= mostInDetail)
        for (auto& sound : found) text += "\n" + quoteText (sound.name) + rangeOf (sound);

    t.notice (text);
    return Ok {};
}

Result<Ok> SoundImport::run (Transaction& t, const Args& a)
{
    if (a.files.empty()) return Error { "there are no files" };
    if (a.files.size() > mostFiles) return Error { "that is more than " + std::to_string (mostFiles) + " files" };
    std::vector<juce::File> files;

    for (auto& path : a.files)
    {
        const auto file = readFilePath (t, path);
        if (! file) return file.error();
        if (! file->existsAsFile()) return Error { "there is no file " + path };
        if (file->hasFileExtension ("sfz")) return Error { "an SFZ file needs no import; give it to the instrument as its file" };
        if (isSoundFont (*file) && a.files.size() > 1) return Error { "import each SoundFont by itself" };
        files.push_back (*file);
    }

    const auto name = sampled::fileNameFor (a.name.empty() ? files.front().getFileNameWithoutExtension().toStdString() : a.name);
    const bool mayReplace = ! t.mayUseFile;             // an agent may add packs, but not replace the user's
    t.whenDone ([=] { return import (files, name, mayReplace); });
    t.notice ("makes the sound pack '" + name + "' at the end of this script; from the next one on, sound.list('" + name + "') shows what is in it and instruments can play it");
    return Ok {};
}

void addSoundCommands (Registry& r)
{
    r.add<SoundList>();
    r.add<SoundImport>();
}
}
