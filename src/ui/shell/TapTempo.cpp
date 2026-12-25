#include "TapTempo.h"

namespace daw::ui
{
TapTempo::TapTempo (Workspace& w) : Button ("Tap the tempo", Icon::none, "Tap", Face::solid), workspace (w)
{
    setTooltip ("Click in time with the music to set the tempo");
}

/** On the way down, because that is when the finger lands. */
void TapTempo::mouseDown (const juce::MouseEvent& e)
{
    Button::mouseDown (e);
    if (! e.mods.isPopupMenu()) tap (juce::Time::getMillisecondCounterHiRes());
}

void TapTempo::tap (double now)
{
    if (! taps.empty() && now - taps.back() > longestGap) taps.clear();
    if (taps.size() == most) taps.erase (taps.begin());
    taps.push_back (now);
    setLabel (heard() > 0 ? juce::String (juce::roundToInt (heard())) : juce::String::repeatedString (".", (int) taps.size()));
    startTimer ((int) longestGap / 2);
}

double TapTempo::heard() const
{
    if (taps.size() < enough || taps.back() <= taps.front()) return 0;
    return juce::jmin (fastest, 60000.0 * (double) (taps.size() - 1) / (taps.back() - taps.front()));
}

void TapTempo::finish()
{
    stopTimer();
    if (heard() > 0) workspace.setProperty ({ Kind::song, 0 }, "tempo", juce::String (juce::roundToInt (heard())));
    taps.clear();
    setLabel ("Tap");
}
}
