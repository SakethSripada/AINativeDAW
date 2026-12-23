#pragma once

#include "library/SoundSearch.h"
#include <functional>

/** Reading folders of sounds. It takes as long as the disk does, so it is for a worker. */
namespace daw::library
{
/** Everything a caller can give up on or hear about while folders are being read. */
struct ScanControl
{
    std::function<bool()> shouldStop;
    std::function<void (SoundIndexPtr)> onProgress;         // with an index that isn't complete yet
};

/** Lists the folders and then looks into each file for its length. Files that are in the cache
    and haven't changed aren't opened again. Null if it was told to stop. */
SoundIndexPtr scan (std::vector<juce::File> folders, const juce::File& cache, const ScanControl&);
}
