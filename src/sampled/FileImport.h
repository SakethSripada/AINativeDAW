#pragma once

#include "sampled/PackWriter.h"
#include <optional>

namespace daw::sampled
{
struct SampleFile
{
    std::filesystem::path file;
    std::optional<int> heardKey;                        // what its pitch sounds like, for names that don't tell
};

/** What a name like "Piano_C#4_mf_rr2" says. */
struct NameParts
{
    std::optional<int> key;
    int loudness = 0;                                   // only the order counts
    int repeat = 0;
};

NameParts partsOfName (std::string_view);

/** Makes one instrument of recordings of single notes and adds it to a pack. Names give the key, how
    hard it was played and which repeat it is. Sounds without a pitch, such as drum hits, each
    get a key of their own from C1 up. */
Status addFiles (PackWriter&, const std::string& name, const std::vector<SampleFile>&);
}
