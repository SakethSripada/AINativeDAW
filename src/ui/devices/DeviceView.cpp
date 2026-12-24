#include "DeviceView.h"

namespace daw::ui
{
ControlGroup::ControlGroup (ShownDevice& d) : device (d), arcColor (d.color())       {}
ControlGroup::~ControlGroup() = default;

void ControlGroup::refresh()
{
    for (auto& c : controls) if (c->isVisible()) c->refresh();

    if (const auto now = knobColor(); std::exchange (arcColor, now) != now)
        for (auto& c : controls) if (auto* k = dynamic_cast<ParameterKnob*> (c.get())) k->setArcColor (now);
}

void ControlGroup::paint (juce::Graphics& g)
{
    g.setColour (device.look().heading());
    for (auto& h : headings) drawText (g, h.text, TextStyle::smallStrong, h.area);
}

bool DeviceView::cancelDrag()
{
    if (ValueControl::cancelDrag()) return true;
    if (! device.isChanging()) return false;
    device.end (false);
    return true;
}

void ControlGroup::add (std::unique_ptr<ParameterControl> c)
{
    addAndMakeVisible (*c);
    controls.push_back (std::move (c));
}

void ControlGroup::addKnobs (std::initializer_list<Named> list)
{
    for (auto& [id, label] : list)
    {
        auto made = std::make_unique<ParameterKnob> (device, id, label);
        made->setArcColor (arcColor);
        add (std::move (made));
    }
}

void ControlGroup::addChoice (std::string_view id, const char* label)     { add (std::make_unique<ParameterChoice> (device, id, label)); }
void ControlGroup::addSwitch (std::string_view id, const char* label)     { add (std::make_unique<ParameterSwitch> (device, id, label)); }
void ControlGroup::addSegments (std::string_view id)                     { add (std::make_unique<ParameterSegments> (device, id, juce::String())); }
void ControlGroup::addSlider (std::string_view id, const char* label)     { add (std::make_unique<ParameterSlider> (device, id, label)); }

ParameterControl& ControlGroup::control (std::string_view id) const
{
    const auto found = std::find_if (controls.begin(), controls.end(), [&] (auto& c) { return c->id == id; });
    jassert (found != controls.end());
    return **found;
}

void ControlGroup::placeKnobs (juce::Rectangle<int> row, std::initializer_list<std::string_view> ids)
{
    const int each = row.getWidth() / juce::jmax (1, (int) ids.size());

    for (auto id : ids)
    {
        const auto cell = row.removeFromLeft (each);
        if (! id.empty()) place (id, cell.withSizeKeepingCentre (juce::jmax (ParameterKnob::cellWidth, juce::jmin (each, 72)), ParameterKnob::cellHeight).withY (row.getY()));
    }
}

void ControlGroup::shareRow (juce::Rectangle<int> row, const std::vector<std::string>& ids, int gap)
{
    // Counted from the start each time, so that what doesn't divide is spread and nothing is left.
    const int count = (int) ids.size(), step = row.getWidth() + gap;
    for (int i = 0; i < count; ++i)
        place (ids[(std::size_t) i], row.withX (row.getX() + i * step / count).withRight (row.getX() + (i + 1) * step / count - gap));
}
}
