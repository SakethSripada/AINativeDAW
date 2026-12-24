#pragma once

#include "base/Result.h"
#include <bitset>
#include <filesystem>
#include <string>
#include <vector>

/** Instruments made of recordings. */
namespace daw::sampled
{
/** An SFZ file after everything in it has been checked: no includes or macros are left, there is one
    setting on each line, and every sample is a file that exists inside the folder it may use. */
struct SfzSound
{
    /** Something the sound's maker left to the player, such as the level of a microphone. */
    struct Control
    {
        int number = 0;
        std::string name;
        float start = 0;                                // 0 to 1
    };

    std::string text;
    std::filesystem::path file;                         // sample paths are relative to its folder
    std::vector<std::filesystem::path> samples;
    int numRegions = 0, lowestKey = 127, highestKey = 0;
    std::bitset<128> keys;                              // all that play something
    std::bitset<128> ownKeys;                           // keys with a recording of their own, or shared with one other, as in a drum kit
    std::vector<Control> controls;
    bool usesWheel = false;
    float longestRelease = 0.05f;                       // seconds
    bool playsToTheEnd = false;                         // some of it ignores the end of the note
};

/** Reads a file that anyone may have written. It may include other files and play samples from
    `root` and the folders in it, and nothing else. */
Result<SfzSound> readSfz (const std::filesystem::path& file, const std::filesystem::path& root);

/** The same with the text of the file given. */
Result<SfzSound> readSfzText (const std::string& text, const std::filesystem::path& file, const std::filesystem::path& root);

/** The path of a file a text refers to. It fails unless the file exists inside `root`, links followed.
    Upper and lower case may differ, because most sounds are made where that doesn't matter. */
Result<std::filesystem::path> findInside (const std::filesystem::path& root, const std::filesystem::path& folder, std::string name);

std::string utf8 (const std::filesystem::path&);

/** Fails for a file that is larger than any honest one. */
Result<std::string> readWholeFile (const std::filesystem::path&, std::size_t largest);
}
