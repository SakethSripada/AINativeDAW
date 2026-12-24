#include "Impulse.h"
#include "dsp/core/Math.h"
#include <future>

namespace daw::dsp
{
void makePaths (const std::function<void (std::size_t)>& make)
{
    std::array<std::future<void>, ConvolutionKernel::numPaths> parts;
    for (std::size_t path = 0; path < parts.size(); ++path) parts[path] = std::async (std::launch::async, make, path);
    for (auto& part : parts) part.get();
}

ImpulsePtr impulseFromAudio (const ImpulseAudio& audio, std::string& error)
{
    using P = ConvolutionKernel;
    const auto& channels = audio.channels;
    const auto refuse = [&] (const char* reason) { error = reason; return ImpulsePtr(); };
    if (channels.empty() || channels[0].empty())        return refuse ("it has no audio in it");
    if (channels.size() == 3 || channels.size() > 4)    return refuse ("it has to have one, two or four channels");

    float peak = 0;
    for (auto& c : channels)
        for (const float x : c)
        {
            if (! isUsable (x)) return refuse ("it is damaged");
            peak = std::max (peak, std::abs (x));
        }
    if (peak < 1.0e-5f) return refuse ("it is silent");

    auto result = std::make_shared<Impulse>();
    result->sampleRate = audio.sampleRate;
    result->paths[P::leftToLeft] = channels.front();
    result->paths[P::rightToRight] = channels.back();

    if (channels.size() == 4)
    {
        result->paths[P::leftToRight] = channels[1];
        result->paths[P::rightToLeft] = channels[2];
    }

    return result;
}
}
