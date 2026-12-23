#include "ParameterText.h"
#include "commands/DeviceCommands.h"

namespace daw::ui
{
namespace
{
/** About three digits, as many as an ear or a hand can tell apart. */
juce::String threeDigits (double v)
{
    const auto size = std::abs (v);
    return juce::String (v, size >= 99.95 ? 0 : size >= 9.995 ? 1 : 2);
}

juce::String withSign (const juce::String& number, double v)
{
    const auto minus = juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
    if (number.containsOnly ("-0.")) return number.trimCharactersAtStart ("-");
    return v < 0 ? minus + number.trimCharactersAtStart ("-") : "+" + number;
}
}

juce::String frequencyText (double hz)
{
    return hz >= 999.5 ? threeDigits (hz / 1000.0) + " kHz" : threeDigits (hz) + " Hz";
}

juce::String timeText (double ms)
{
    return ms >= 999.5 ? threeDigits (ms / 1000.0) + " s" : threeDigits (ms) + " ms";
}

juce::String parameterText (const dsp::ParameterInfo& p, double v)
{
    if (! p.choices.empty()) return toJuce (p.choices[(std::size_t) juce::jlimit (0, (int) p.choices.size() - 1, juce::roundToInt (v))]);
    const bool isSigned = p.min < 0 && p.max > 0;
    const auto number = [&] (int decimals) { const juce::String text (v, decimals); return isSigned ? withSign (text, v) : text; };

    switch (p.unit)
    {
        case dsp::Unit::percent:        return number (std::abs (v) < 9.95 && std::abs (v - std::round (v)) > 0.049 ? 1 : 0) + " %";
        case dsp::Unit::decibels:       return (p.min < 0 && p.max <= 0 ? decibelText (v) : number (1)) + " dB";
        case dsp::Unit::hertz:          return frequencyText (v);
        case dsp::Unit::milliseconds:   return timeText (v);
        case dsp::Unit::seconds:        return timeText (v * 1000.0);
        case dsp::Unit::semitones:      return number (std::abs (v - std::round (v)) < 0.005 ? 0 : 2) + " st";
        case dsp::Unit::cents:          return number (0) + " ct";
        case dsp::Unit::beats:          return number (2) + " beats";
        case dsp::Unit::ratio:          return threeDigits (v) + " : 1";
        case dsp::Unit::degrees:        return number (0) + juce::String (juce::CharPointer_UTF8 ("\xc2\xb0"));
        case dsp::Unit::none:           break;
    }

    return isSigned ? withSign (threeDigits (v), v) : threeDigits (v);
}

ValueSpec parameterSpec (const dsp::ParameterInfo& p, const juce::String& label)
{
    ValueSpec s;
    s.name = label;
    s.initial = p.defaultValue;
    s.print = [&p] (double v) { return parameterText (p, v); };

    if (! p.choices.empty())
        s.range = { 0.0, (double) p.choices.size() - 1.0, 1.0 };
    else if (p.scale == dsp::Scale::logarithmic)
        s.range = { p.min, p.max,
                    [] (double low, double high, double f) { return low * std::pow (high / low, f); },
                    [] (double low, double high, double v) { return std::log (v / low) / std::log (high / low); } };
    else
        s.range = { p.min, p.max };

    s.read = [&p] (const juce::String& typed) -> std::optional<double>
    {
        if (! p.choices.empty())
        {
            for (std::size_t i = 0; i < p.choices.size(); ++i)
                if (toJuce (p.choices[i]).equalsIgnoreCase (typed.trim())) return (double) i;
            return {};
        }

        auto text = typed.removeCharacters (" ").toLowerCase();
        if (text.endsWith (juce::String (juce::CharPointer_UTF8 ("\xc2\xb0")))) text = text.dropLastCharacters (1);
        if (const auto v = commands::parseNumber (text.toStdString(), commands::toUnit (p.unit))) return *v;
        return {};
    };

    return s;
}
}
