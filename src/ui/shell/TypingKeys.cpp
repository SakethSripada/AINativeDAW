#include "TypingKeys.h"
#include <string_view>

namespace daw::ui
{
namespace
{
constexpr std::string_view lowerRow = "zsxdcvgbhnjm,l.;/", upperRow = "q2w3er5t6y7ui9o0p";
constexpr int velocity = 100;
}

void TypingKeys::setOn (bool shouldBeOn)
{
    on = shouldBeOn;
    if (on) return;
    for (auto [key, pitch] : std::exchange (held, {})) recording.noteOff (pitch);
}

void TypingKeys::releaseUnheld()
{
    for (auto key = held.begin(); key != held.end();)
    {
        if (juce::KeyPress::isKeyCurrentlyDown (key->first)) { ++key; continue; }
        recording.noteOff (key->second);
        key = held.erase (key);
    }
}

bool TypingKeys::keyPressed (const juce::KeyPress& press, juce::Component*)
{
    if (! on || press.getModifiers().isAnyModifierKeyDown()) return false;
    const int code = press.getKeyCode();
    if (code <= ' ' || code > '~') return false;
    const char key = (char) juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) code);

    if (key == '-' || key == '=')
    {
        lowest = juce::jlimit (12, 96, lowest + (key == '-' ? -12 : 12));
        return true;
    }

    int pitch = lowest;
    if (const auto i = lowerRow.find (key); i != std::string_view::npos)      pitch += (int) i;
    else if (const auto j = upperRow.find (key); j != std::string_view::npos) pitch += 12 + (int) j;
    else return true;               // between the keys: a slip while playing must not change the song

    // Holding a key down repeats it.
    if (pitch <= 127 && held.try_emplace (code, pitch).second) recording.noteOn (pitch, velocity);
    return true;
}
}
