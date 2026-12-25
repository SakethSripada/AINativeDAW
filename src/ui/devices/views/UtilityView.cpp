#include "UtilityView.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
std::vector<DeviceDisplay::Handle> StereoField::handles() const
{
    const float middle = (float) getWidth() * 0.5f, reach = middle - 10.0f, y = (float) getHeight() * 0.5f;
    return { { "Width", { middle + reach * value ("width") / 200.0f, y }, { "width", [middle, reach] (float x) { return 200.0 * (x - middle) / reach; } }, {} },
             { "Balance", { middle + reach * value ("balance") * 0.01f, (float) getHeight() - 12.0f }, { "balance", [middle, reach] (float x) { return 100.0 * (x - middle) / reach; } }, {} } };
}

void StereoField::draw (juce::Graphics& g)
{
    const float width = (float) getWidth(), middle = width * 0.5f, reach = middle - 10.0f, height = (float) getHeight();
    const PixelGrid grid (g);
    g.setColour (color::lineBar);
    for (float side : { -1.0f, 1.0f }) g.fillRect (grid.down (middle + side * reach * 0.5f, 18.0f, height - 40.0f));
    g.setColour (color::line);
    g.fillRect (grid.down (middle, 0.0f, height));
    drawPill (g, { 10.0f, height - 13.0f, width - 20.0f, 3.0f }, color::deep);

    // How far each side reaches, lowered by the balance.
    const float spread = reach * value ("width") / 200.0f, balance = value ("balance") * 0.01f;
    const float left = 1.0f - juce::jmax (0.0f, balance), right = 1.0f - juce::jmax (0.0f, -balance), top = 22.0f, floor = height - 24.0f;
    juce::Path shape;
    shape.startNewSubPath (middle - spread, floor);
    shape.lineTo (middle - spread, floor - (floor - top) * left);
    shape.lineTo (middle + spread, floor - (floor - top) * right);
    shape.lineTo (middle + spread, floor);
    drawLitCurve (g, shape, device.color(), top, floor);

    g.setColour (color::text3);
    drawText (g, "Left", TextStyle::small, { 6, 3, 40, 14 });
    drawText (g, "Right", TextStyle::small, { getWidth() - 46, 3, 40, 14 }, juce::Justification::centredRight);
}

UtilityView::UtilityView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (field);
    addKnobs ({ { "gain", "Gain" }, { "balance", "Balance" }, { "width", "Width" }, { "bassFreq", "Bass below" }, { "delay", "Delay" } });
    addChoice ("channels", "Channels");
    addSwitch ("bassMono", "Bass in mono");
    addSwitch ("invertLeft", "Invert left");
    addSwitch ("invertRight", "Invert right");
}

void UtilityView::refresh()
{
    DeviceView::refresh();
    field.refresh();
    setUsed ("bassFreq", device.isOn ("bassMono"));
}

void UtilityView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto last = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (6);
    auto first = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (8);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "gain", "balance", "width", "bassFreq", "delay" });
    area.removeFromBottom (8);
    field.setBounds (area);

    place ("bassMono", first.removeFromRight (98));
    place ("channels", first.withWidth (170));
    place ("invertRight", last.removeFromRight (98));
    last.removeFromRight (size::gap);
    place ("invertLeft", last.removeFromRight (98));
}
}
