#include "MixerChoices.h"

namespace daw::ui
{
juce::String MixerChoices::toText() const
{
    juce::StringArray words;
    if (width == StripWidth::narrow) words.add ("narrow");
    if (width == StripWidth::wide) words.add ("wide");
    if (! showsInserts) words.add ("noInserts");
    if (! showsSends) words.add ("noSends");
    if (! showsRouting) words.add ("noRouting");
    if (turnsWidth) words.add ("stereoWidth");
    if (target != 0) words.add (loudnessTargets()[(std::size_t) target].id);
    return words.joinIntoString (" ");
}

MixerChoices MixerChoices::fromText (const juce::String& text)
{
    const auto words = juce::StringArray::fromTokens (text, false);
    MixerChoices c;
    c.width = words.contains ("narrow") ? StripWidth::narrow : words.contains ("wide") ? StripWidth::wide : StripWidth::normal;
    c.showsInserts = ! words.contains ("noInserts");
    c.showsSends = ! words.contains ("noSends");
    c.showsRouting = ! words.contains ("noRouting");
    c.turnsWidth = words.contains ("stereoWidth");
    for (std::size_t i = 0; auto& t : loudnessTargets()) { if (words.contains (t.id)) c.target = (int) i; ++i; }
    return c;
}
}
