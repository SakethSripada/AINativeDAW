#pragma once

#include "sampled/Packs.h"

namespace daw::sampled
{
/** Makes a new pack. It is built next to where it goes and moved there at the end, so that a pack is
    either complete or not there at all. */
class PackWriter
{
public:
    /** The id becomes the folder's name, and people see it if there is no other. Fails if there is such
        a pack, unless that may be replaced. */
    static Result<PackWriter> create (const std::filesystem::path& packs, const std::string& id, bool mayReplace, const std::string& name = {});

    PackWriter (PackWriter&&) = default;
    ~PackWriter();

    /** Both make the folders they need. Paths are inside the pack. */
    Status write (const std::string& path, std::string_view content);
    Status copy (const std::filesystem::path& from, const std::string& path);

    /** Its paths are the ones given to write(). Anything else in it is as in a finished pack. */
    void add (Sound, const std::string& path);
    void add (Credit, const std::string& licencePath);

    /** Gives the pack's id. */
    Result<std::string> finish();

private:
    PackWriter (std::filesystem::path working, std::filesystem::path goal, std::string packName);

    std::filesystem::path folder, destination;
    std::string name, sounds, credits;
};

/** Letters, digits, spaces and a few signs, so that it is a file's name everywhere. Never empty. */
std::string fileNameFor (std::string_view);
}
