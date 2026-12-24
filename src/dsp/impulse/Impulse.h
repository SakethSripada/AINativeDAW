#pragma once

#include "dsp/spectral/ConvolutionKernel.h"
#include <array>
#include <memory>
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

/** Impulse responses of spaces and boxes: those made in code and those from files. */
namespace daw::dsp
{
/** How a space answers a click from the left and one from the right, at each of two ears. The paths
    are in the order of ConvolutionKernel::Path; those that cross over are empty for plain stereo. */
struct Impulse
{
    double sampleRate = 48000;
    std::array<std::vector<float>, ConvolutionKernel::numPaths> paths;

    bool hasCrossPaths() const          { return ! paths[ConvolutionKernel::rightToLeft].empty() || ! paths[ConvolutionKernel::leftToRight].empty(); }

    std::size_t numFrames() const
    {
        std::size_t longest = 0;
        for (auto& p : paths) longest = std::max (longest, p.size());
        return longest;
    }
};

using ImpulsePtr = std::shared_ptr<const Impulse>;

/** Calls make (path) for each path of a space, at the same time on several threads. */
void makePaths (const std::function<void (std::size_t path)>& make);

/** The channels of an audio file as they are stored. */
struct ImpulseAudio
{
    std::vector<std::vector<float>> channels;
    double sampleRate = 48000;

    /** Reads a file. On failure it says why, for a person, and the audio is empty. */
    using Reader = ImpulseAudio (*) (const std::string& path, std::string& error);
};

/** One channel is heard on both sides, two are the two sides, and four are true stereo: left to left,
    left to right, right to left, right to right. The error is empty if it can be used. */
ImpulsePtr impulseFromAudio (const ImpulseAudio&, std::string& error);
}
