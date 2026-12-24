#include "SoundCheck.h"
#include "Starters.h"
#include "sampled/SoundFont.h"
#include <cstdio>
#include <fstream>
#include <juce_events/juce_events.h>

/** For making sound packs and measuring them.

        daw-sounds convert <SF2 or SF3 file> <pack id> <name> <folder of packs>
        daw-sounds starters <folder of packs>
        daw-sounds check <folder of packs> [words] [--step <keys>] [--data]
        daw-sounds play <folder of packs> <folder for WAV files> <key:velocity:start:length,...> [words] */
namespace
{
using namespace daw;

int fail (const std::string& message)
{
    std::fprintf (stderr, "daw-sounds: %s\n", message.c_str());
    return 1;
}

int convert (const std::string& file, const std::string& id, const std::string& name, const std::string& packs)
{
    auto pack = sampled::PackWriter::create (packs, id, true, name);
    if (! pack) return fail (pack.error().message);
    const auto count = sampled::addSoundFont (*pack, file);
    if (! count) return fail (count.error().message);
    if (const auto done = pack->finish(); ! done) return fail (done.error().message);
    std::printf ("%d sounds\n", *count);
    return 0;
}

bool fits (const sampled::Sound& sound, const juce::StringArray& words)
{
    const juce::String text (sound.id + " " + sound.category + " " + sound.words);
    return std::all_of (words.begin(), words.end(), [&] (auto& w) { return text.containsIgnoreCase (w); });
}

/** For listening, and for comparing with other players. */
int play (const juce::StringArray& options)
{
    commands::Phrase phrase;
    phrase.seconds = 0;

    for (auto& text : juce::StringArray::fromTokens (options[3], ",", {}))
    {
        const auto parts = juce::StringArray::fromTokens (text, ":", {});
        if (parts.size() != 4) return fail ("a note is written as key:velocity:start:length");
        phrase.notes.push_back ({ parts[2].getDoubleValue(), parts[3].getDoubleValue(), parts[0].getFloatValue(), parts[1].getFloatValue() / 127.0f });
        phrase.seconds = std::max (phrase.seconds, phrase.notes.back().start + phrase.notes.back().length + 1);
    }

    const juce::StringArray words (options.begin() + 4, options.size() - 4);
    std::filesystem::create_directories (options[2].toStdString());

    for (auto& pack : sampled::installedPacks())
        for (auto& sound : pack.sounds)
        {
            if (! fits (sound, words)) continue;
            auto player = tools::playerFor (sound);
            if (! player) return fail (sound.id + ": " + player.error().message);
            const auto wav = tools::wavOf (player->play (phrase));
            std::ofstream (std::filesystem::path (options[2].toStdString()) / (sound.name + ".wav"), std::ios::binary) << wav;
        }

    return 0;
}

int check (const juce::StringArray& options)
{
    const bool asData = options.contains ("--data");
    const auto step = options.indexOf ("--step");
    juce::StringArray words;
    for (int i = 2; i < options.size() && ! options[i].startsWith ("--"); ++i) words.add (options[i]);
    int numSounds = 0, numBad = 0;
    std::map<tools::CheckResult::Verdict, std::string> verdicts;

    for (auto& pack : sampled::installedPacks())
        for (auto& sound : pack.sounds)
        {
            if (! fits (sound, words)) continue;
            const auto result = tools::checkSound (sound, step >= 0 ? std::max (1, options[step + 1].getIntValue()) : 1, asData ? std::span<const int> (tools::loudestVelocity) : tools::allVelocities);
            ++numSounds;

            if (asData)
            {
                std::printf ("%s\t%.2f\t%.2f\t%.2f\n", sound.id.c_str(), result.loudness, result.peak, result.loudest);
                std::fflush (stdout);
                continue;
            }

            verdicts[result.verdict()] += " \"" + sound.name + "\",";
            if (! result.error.empty()) { ++numBad; std::printf ("%s: %s\n", sound.id.c_str(), result.error.c_str()); continue; }
            std::printf ("%-44s %4d regions %4d notes, ready in %3.0f ms, %6.1f LUFS, peak %5.1f dB, worst pitch %+5.1f ct\n", sound.id.c_str(), result.numRegions, result.numNotes, result.loadSeconds * 1000, result.loudness, result.peak, result.worstPitch);

            std::map<std::string, std::vector<const tools::Problem*>> kinds;
            for (auto& p : result.problems) kinds[p.kind].push_back (&p);
            numBad += kinds.empty() ? 0 : 1;

            for (auto& [kind, list] : kinds)
            {
                std::printf ("    %s: %d of %d", kind.c_str(), (int) list.size(), result.numNotes);
                for (std::size_t i = 0; i < std::min<std::size_t> (6, list.size()); ++i) std::printf ("%s key %d at %d: %.2f", i == 0 ? ";" : ",", list[i]->key, list[i]->velocity, list[i]->amount);
                std::printf ("\n");
            }

            std::fflush (stdout);
        }

    if (! asData) std::printf ("%d sounds, %d with problems\nrough:%s\nbroken:%s\n", numSounds, numBad, verdicts[tools::CheckResult::Verdict::rough].c_str(), verdicts[tools::CheckResult::Verdict::broken].c_str());
    return numBad > 0 ? 1 : 0;
}
}

int main (int count, char** arguments)
{
    const juce::ScopedJuceInitialiser_GUI juce;
    const juce::StringArray options (arguments + 1, count - 1);
    const auto text = [&] (int i) { return options[i].toStdString(); };

    if (options[0] == "convert" && options.size() == 5) return convert (text (1), text (2), text (3), text (4));
    if (options[0] == "starters" && options.size() == 2)
    {
        const auto status = tools::writeStarters (text (1));
        return status ? 0 : fail (status.error().message);
    }
    if ((options[0] == "check" && options.size() >= 2) || (options[0] == "play" && options.size() >= 4))
    {
        sampled::setPackFolder (text (1));
        return options[0] == "check" ? check (options) : play (options);
    }

    std::puts ("daw-sounds convert <SF2 or SF3 file> <pack id> <name> <folder of packs>\n"
               "daw-sounds starters <folder of packs>\n"
               "daw-sounds check <folder of packs> [words] [--step <keys>] [--data]\n"
               "daw-sounds play <folder of packs> <folder for WAV files> <key:velocity:start:length,...> [words]");
    return 2;
}
