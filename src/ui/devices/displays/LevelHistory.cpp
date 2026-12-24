#include "LevelHistory.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
void LevelHistory::refresh()
{
    if (points.empty()) return;
    const bool isPlaying = device.workspace.transport.isPlaying();

    // Goes on until what was heard has moved out, then rests.
    quietFrames = isPlaying ? 0 : quietFrames + 1;
    if (quietFrames > (int) points.size()) return;

    const Point now { isPlaying ? juce::jlimit (silent, 0.0f, device.meter (meters.input)) : silent,
                      isPlaying ? device.meter (meters.reduction) : 0.0f };
    points[next] = now;
    next = (next + 1) % points.size();
    shownReduction = juce::jmax (now.reduction, shownReduction - 0.3f);
    repaint();
}

void LevelHistory::paint (juce::Graphics& g)
{
    drawGlass (g, getLocalBounds(), device.look());
    const float height = (float) getHeight();

    const PixelGrid grid (g);
    g.setColour (color::lineBar);
    for (float db = 6.0f; db < meters.mostReduction; db += 6.0f) g.fillRect (grid.across (0.0f, db / meters.mostReduction * height, (float) getWidth()));

    juce::RectangleList<float> levels, reductions;
    levels.ensureStorageAllocated ((int) points.size());
    reductions.ensureStorageAllocated ((int) points.size());

    for (std::size_t i = 0; i < points.size(); ++i)
    {
        const auto& p = points[(next + i) % points.size()];
        const float x = (float) i * 2.0f, level = (1.0f - p.input / silent) * height, reduction = juce::jmin (1.0f, p.reduction / meters.mostReduction) * height;
        if (level > 0.5f) levels.addWithoutMerging ({ x, height - level, 2.0f, level });
        if (reduction > 0.2f) reductions.addWithoutMerging ({ x, 0.0f, 2.0f, reduction });
    }

    g.setColour (color::thumb);
    g.fillRectList (levels);
    g.setColour (color::reduction.withAlpha (0.85f));
    g.fillRectList (reductions);

    const auto text = getLocalBounds().reduced (6, 4);
    g.setColour (color::text2);
    drawText (g, "Reduction", TextStyle::small, text.withHeight (14).withY (text.getBottom() - 14));
    g.setColour (color::text);
    drawText (g, (shownReduction < 0.05f ? juce::String ("0.0") : decibelText (-shownReduction)) + " dB", TextStyle::small, text.withHeight (14).withY (text.getBottom() - 14), juce::Justification::centredRight);
    finishGlass (g, getLocalBounds(), colorBehind (*this, 0), colorBehind (*this, getHeight() - 1));
}
}
