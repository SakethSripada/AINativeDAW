#pragma once

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <string>
#include <vector>

namespace daw::sampled::test
{
/** A folder for one test, deleted after it. */
struct Folder
{
    std::filesystem::path path;

    explicit Folder (const std::string& name)
        : path (std::filesystem::temp_directory_path() / ("daw-" + name + "-" + std::to_string ((unsigned long long) (std::uintptr_t) this)))
    {
        std::filesystem::remove_all (path);
        std::filesystem::create_directories (path);
    }

    ~Folder()                                           { std::error_code ignored; std::filesystem::remove_all (path, ignored); }

    std::filesystem::path write (const std::filesystem::path& name, const std::string& content) const
    {
        std::filesystem::create_directories ((path / name).parent_path());
        std::ofstream (path / name, std::ios::binary) << content;
        return path / name;
    }
};

/** A mono WAV file with 16 bits. */
inline std::string wav (const std::vector<float>& audio, int sampleRate = 48000)
{
    const auto number = [] (std::uint32_t value, int bytes) { std::string s; for (int i = 0; i < bytes; ++i) s += (char) (value >> (8 * i)); return s; };
    std::string data;
    for (float x : audio) data += number ((std::uint32_t) (std::int32_t) std::lround (x * 32767), 2);
    return "RIFF" + number ((std::uint32_t) data.size() + 36, 4) + "WAVEfmt " + number (16, 4) + number (1, 2) + number (1, 2)
             + number ((std::uint32_t) sampleRate, 4) + number ((std::uint32_t) sampleRate * 2, 4) + number (2, 2) + number (16, 2) + "data" + number ((std::uint32_t) data.size(), 4) + data;
}

inline std::vector<float> tone (double hz, double seconds, float level = 0.5f, int sampleRate = 48000)
{
    std::vector<float> audio ((std::size_t) (seconds * sampleRate));
    for (std::size_t i = 0; i < audio.size(); ++i) audio[i] = level * (float) std::sin (2 * std::numbers::pi * hz * (double) i / sampleRate);
    return audio;
}

/** A pack with an instrument of pure tones that ring as long as a note is held. A4 is exactly 440 Hz.
    It is kept in memory, so that no check depends on how fast the disk is. */
inline void writeTonePack (const Folder& folder)
{
    folder.write ("tones/samples/A3.wav", wav (tone (220, 4)));
    folder.write ("tones/samples/A4.wav", wav (tone (440, 4)));
    folder.write ("tones/samples/A5.wav", wav (tone (880, 4)));
    folder.write ("tones/Tones.sfz",
        "<control> hint_ram_based=1 label_cc20=Second tone set_cc20=0\n"
        "<global> loop_mode=loop_continuous loop_start=48000 loop_end=143999 ampeg_release=0.2 ampeg_attack=0.002 volume=-6 amp_veltrack=60\n"
        "<region> sample=samples/A3.wav hikey=63 pitch_keycenter=57\n"
        "<region> sample=samples\\A4.wav lokey=64 hikey=75 pitch_keycenter=69\n"
        "<region> sample=samples/a5.wav lokey=76 pitch_keycenter=81\n"
        "<region> sample=samples/A5.wav lokey=64 hikey=75 pitch_keycenter=69 amplitude_oncc20=100\n");
    folder.write ("tones/LICENCE.txt", "Made for a test.");
    folder.write ("tones/pack.json",
        R"({ "name": "Tones", "version": "1", "sounds": [ { "name": "Tones", "file": "Tones.sfz", "category": "keys", "words": "pure sine" } ],
             "credits": [ { "work": "Tones", "author": "Nobody", "licence": "CC0-1.0", "source": "none", "licenceFile": "LICENCE.txt" } ] })");
}
}
