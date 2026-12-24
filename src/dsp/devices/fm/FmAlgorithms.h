#pragma once

#include "dsp/devices/fm/FmParameters.h"
#include <span>

namespace daw::dsp::fm
{
/** A ready way to connect the operators. */
struct Algorithm
{
    std::string_view name;
    std::string_view links;             // pairs such as "21 32": 2 modulates 1, and 3 modulates 2
    std::string_view heard;             // "13": 1 and 3 are heard
    std::string_view feedback;          // those that also modulate themselves

    bool isLinked (int to, int by) const;
    bool isHeard (int index) const;
    bool hasFeedback (int index) const;
    bool isUsed (int index) const;
};

std::span<const Algorithm> algorithms();

/** By its name in any case, or null. */
const Algorithm* findAlgorithm (std::string_view name);

/** What a device's parameters have to be for it. Amounts that are above zero already are kept. */
struct ParameterChange { int index = 0; float value = 0; };
std::vector<ParameterChange> changesFor (const Algorithm&, std::span<const float> now);
}
