#include "dsp/devices/steps/StepLanes.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <cmath>

namespace daw::dsp::steps
{
DataResult parseLane (Lane lane, std::string_view text)
{
    const auto& info = lanes[lane];
    auto result = std::make_shared<LaneSteps>();
    result->values.fill (info.neutral);
    int count = 0;

    for (std::size_t at = 0; at < text.size();)
    {
        if (text[at] == ' ' || text[at] == ',') { ++at; continue; }
        const auto end = std::min (text.find_first_of (" ,", at), text.size());
        const auto word = text.substr (at, end - at);
        at = end;

        if (count == LaneSteps::most) return { nullptr, "a row has up to " + std::to_string (LaneSteps::most) + " steps" };

        float value = info.neutral;
        if (word != ".")
        {
            const auto number = readNumber (word);
            if (! number || *number < (double) info.min || *number > (double) info.max)
                return { nullptr, "'" + std::string (word) + "' is not a number from " + printNumber (info.min, 0) + " to " + printNumber (info.max, 0) + ", or a dot" };
            value = std::round ((float) *number / info.step) * info.step;
        }

        result->values[(std::size_t) count++] = value;
    }

    result->size = std::max (1, count);
    return { result };
}

std::string printLane (Lane lane, std::span<const float> values)
{
    std::string text;
    for (const float v : values) text += (text.empty() ? "" : " ") + (v == lanes[lane].neutral ? std::string (".") : printNumber (v, 0));
    return text;
}
}
