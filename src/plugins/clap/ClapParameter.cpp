#include "ClapParameter.h"

namespace daw::plugins::clap
{
ClapParameter::ClapParameter (const ClapHost& h, Owner& o, const clap_param_info& i, juce::String shownName)
    : info (i), host (h), owner (o), name (std::move (shownName)), position (toPosition (i.default_value)) {}

void ClapParameter::setValue (float value)
{
    position = juce::jlimit (0.0f, 1.0f, value);
    owner.parameterWasSet (getParameterIndex());
}

juce::String ClapParameter::getText (float value, int length) const
{
    const double plain = toPlain (value);
    char text[256] {};

    // Plugins may be asked for their words only on the message thread.
    if (juce::MessageManager::existsAndIsCurrentThread() && host.params->value_to_text (host.plugin(), info.id, plain, text, sizeof (text)))
        return juce::String (juce::CharPointer_UTF8 (text)).substring (0, length);

    return juce::String (plain, isDiscrete() ? 0 : 3).substring (0, length);
}

float ClapParameter::getValueForText (const juce::String& text) const
{
    double plain = 0;
    if (juce::MessageManager::existsAndIsCurrentThread() && host.params->text_to_value (host.plugin(), info.id, text.toRawUTF8(), &plain)) return toPosition (plain);
    return toPosition (text.getDoubleValue());
}

float ClapParameter::toPosition (double plain) const
{
    const double range = info.max_value - info.min_value;
    return range > 0 ? (float) juce::jlimit (0.0, 1.0, (plain - info.min_value) / range) : 0.0f;
}

double ClapParameter::toPlain (float value) const
{
    const double plain = info.min_value + (info.max_value - info.min_value) * (double) value;
    return isDiscrete() ? std::round (plain) : plain;
}
}
