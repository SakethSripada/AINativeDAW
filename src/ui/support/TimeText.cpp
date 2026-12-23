#include "TimeText.h"

namespace daw::ui
{
juce::String barText (const Scene& scene, Ticks t, bool withAllParts)
{
    t = std::max<Ticks> (0, t);
    const auto inBar = t % scene.bar();
    const auto beat = inBar / notation::ticksPerBeat + 1, sixteenth = inBar % notation::ticksPerBeat / (notation::ticksPerBeat / 4) + 1;
    auto text = juce::String (t / scene.bar() + 1);
    if (withAllParts || beat > 1 || sixteenth > 1) text << "." << juce::String (beat);
    if (withAllParts || sixteenth > 1)             text << "." << juce::String (sixteenth);
    return text;
}

juce::String lengthText (const Scene& scene, Ticks t)
{
    const bool isWhole = t % scene.bar() == 0 && t != 0;
    const double amount = isWhole ? (double) (t / scene.bar()) : std::round (notation::toBeats (t) * 100.0) / 100.0;
    auto number = juce::String (amount, 2);
    if (number.containsChar ('.')) number = number.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    return number + (isWhole ? " bar" : " beat") + (amount == 1.0 ? "" : "s");
}

juce::String clockText (double seconds)
{
    const auto tenths = (juce::int64) std::floor (juce::jmax (0.0, seconds) * 10.0);
    return juce::String (tenths / 600) + ":" + juce::String (tenths / 10 % 60).paddedLeft ('0', 2) + "." + juce::String (tenths % 10);
}

juce::String distanceText (const Scene& scene, Ticks t)
{
    return (t < 0 ? juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) : juce::String ("+")) + lengthText (scene, std::abs (t));
}
}
