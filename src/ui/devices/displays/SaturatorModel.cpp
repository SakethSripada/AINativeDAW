#include "SaturatorModel.h"
#include "dsp/devices/saturator/SaturatorDevice.h"
#include <algorithm>
#include <cmath>

namespace daw::ui
{
using Parameters = dsp::SaturatorParameters;

SaturatorModel::SaturatorModel() : spare (dsp::SaturatorDevice::create())
{
    spare->setParameter (Parameters::quality, 0.0f);        // without oversampling nothing comes late
    spare->setParameter (Parameters::autoGain, 0.0f);
    spare->prepare ({ 48000.0, 512 });
}

void SaturatorModel::follow (const ShownDevice& device)
{
    for (auto p : { Parameters::curve, Parameters::drive, Parameters::ceiling, Parameters::softness, Parameters::bias }) spare->setParameter (p, device.value ((int) p));
    spare->reset();
}

void SaturatorModel::show (int curve, float driveDb)
{
    spare->setParameter (Parameters::curve, (float) curve);
    spare->setParameter (Parameters::drive, driveDb);
    spare->reset();
}

void SaturatorModel::process (std::span<float> wave)
{
    std::array<float, 512> other;
    for (std::size_t start = 0; start < wave.size(); start += other.size())
    {
        const auto part = wave.subspan (start, std::min (other.size(), wave.size() - start));
        std::ranges::copy (part, other.begin());
        dsp::Block block { .left = part.data(), .right = other.data(), .numSamples = (int) part.size() };
        spare->process (block);
    }
}

std::array<float, SaturatorModel::points> SaturatorModel::curve()
{
    // Two sines, so that whatever settles has settled in the second, from a trough to the next crest.
    std::array<float, 5 * points> wave;
    for (std::size_t i = 0; i < wave.size(); ++i) wave[i] = -std::cos (juce::MathConstants<float>::pi * (float) i / (float) points);
    process (wave);

    std::array<float, points> result;
    const auto from = std::min (wave.size() - points, (std::size_t) (2 * points + spare->latencySamples()));
    std::copy_n (wave.begin() + (std::ptrdiff_t) from, points, result.begin());
    return result;
}

float SaturatorModel::inputAt (int point)                   { return -std::cos (juce::MathConstants<float>::pi * (float) point / (float) points); }
}
