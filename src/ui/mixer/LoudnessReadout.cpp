#include "LoudnessReadout.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
LoudnessReadout::LoudnessReadout (Workspace& w) : workspace (w)
{
    setTitle ("Loudness");
    showLoudness();
}

void LoudnessReadout::showLoudness()
{
    const auto now = workspace.transport.loudness();
    Texts next { decibelText (now.shortTerm), decibelText (now.integrated), decibelText (now.truePeak), juce::String (now.range, 1) + " LU", now.truePeak > -1.0f };
    if (next == shown) return;
    shown = std::move (next);
    repaint();
}

void LoudnessReadout::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (22);
    g.setColour (colour::text);
    drawText (g, shown.shortTerm, TextStyle::display, top);
    g.setColour (colour::text2);
    drawText (g, "LUFS short", TextStyle::small, top, juce::Justification::centredRight);

    const auto row = [&] (const char* name, const juce::String& value, juce::Colour c)
    {
        if (area.getHeight() < 12) return;
        const auto line = area.removeFromTop (12);
        g.setColour (colour::text2);
        drawText (g, name, TextStyle::small, line);
        g.setColour (c);
        drawText (g, value, TextStyle::small, line, juce::Justification::centredRight);
    };

    row ("Integrated", shown.integrated, colour::text);
    row ("True peak", shown.truePeak, shown.isTooLoud ? colour::meterHigh : colour::text);
    row ("Range", shown.range, colour::text);
}

void LoudnessReadout::mouseDown (const juce::MouseEvent&)   { workspace.transport.restartLoudness(); }

Hint LoudnessReadout::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    return { "Loudness, range " + shown.range, { { "Click", "Measure again from here" } } };
}
}
