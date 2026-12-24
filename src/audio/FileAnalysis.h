#pragma once

#include "base/Result.h"
#include "model/FileBeats.h"
#include "model/MusicalKey.h"
#include <memory>

namespace daw::audio
{
/** What a recording is like: its beats, its key and its tuning. */
struct FileAnalysis
{
    double seconds = 0;
    double tempo = 0;                                   // 0 when it has no beat
    bool isSteady = false;                              // plays to a click
    std::vector<double> beats;                          // seconds
    int firstDownbeat = 0;
    std::optional<MusicalKey> key;
    double tuning = 0;                                  // cents above concert pitch

    /** Where its beats are, with the first downbeat as beat 1, for a song that counts so many times
        as fast: 0.5, 1 or 2. A steady file needs two markers, any other one for each bar. */
    std::vector<FileBeats::Marker> markers (double level = 1) const;
};

/** Reads a file and measures it, a few hundred times faster than it plays. Any thread. The last
    ones are remembered for as long as the file doesn't change. */
Result<std::shared_ptr<const FileAnalysis>> analyze (const juce::File&);

/** Whether analyze() would answer at once. */
bool isAnalyzed (const juce::File&);

/** Starts on it in the background, so that it is ready by the time it is needed. */
void analyzeSoon (const juce::File&);
}
