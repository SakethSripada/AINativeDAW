#include "LoudnessReadout.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
LoudnessReadout::LoudnessReadout (Workspace& w) : workspace (w)
{
    setTitle ("Loudness");
    showLoudness();
}

void LoudnessReadout::setTarget (const LoudnessTarget& t)
{
    target = t;
    showLoudness();
}

void LoudnessReadout::showLoudness()
{
    const auto now = workspace.transport.loudness();
    Texts next { decibelText (now.shortTerm), decibelText (now.integrated), decibelText (now.truePeak), juce::String (now.range, 1) + " LU",
                 ! isMeasured (now) ? Texts::Fit::unknown : now.integrated > target.loudness + 1.0f ? Texts::Fit::high : now.integrated < target.loudness - 1.0f ? Texts::Fit::low : Texts::Fit::right,
                 now.truePeak > target.truePeak + 0.05f };
    if (next == shown) return;
    shown = std::move (next);
    repaint();
}

void LoudnessReadout::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (22);
    g.setColour (color::text);
    drawText (g, shown.shortTerm, TextStyle::display, top);
    g.setColour (color::text2);
    drawText (g, "LUFS short", TextStyle::small, top, juce::Justification::centredRight);

    const auto row = [&] (const char* name, const juce::String& value, juce::Colour c)
    {
        if (area.getHeight() < 13) return;
        const auto line = area.removeFromTop (13);
        g.setColour (color::text2);
        drawText (g, name, TextStyle::small, line);
        g.setColour (c);
        drawText (g, value, TextStyle::small, line, juce::Justification::centredRight);
    };

    row ("Integrated", shown.integrated, shown.fit == Texts::Fit::high ? color::meterHigh : shown.fit == Texts::Fit::right ? color::meterLow : color::text);
    row ("True peak", shown.truePeak, shown.isPeakTooHigh ? color::meterHigh : color::text);
    row ("Range", shown.range, color::text);
}

void LoudnessReadout::mouseDown (const juce::MouseEvent&)   { workspace.transport.restartLoudness(); }

Hint LoudnessReadout::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    const juce::String fit = shown.fit == Texts::Fit::unknown ? "" : shown.fit == Texts::Fit::right ? ", at the target" : shown.fit == Texts::Fit::low ? ", below the target" : ", above the target";
    return { "Loudness, range " + shown.range + fit, { { "Click", "Measure again from here" } } };
}
}
