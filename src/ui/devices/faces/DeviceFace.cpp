#include "DeviceFace.h"

namespace daw::ui
{
void DeviceFace::setPage (Page p, bool shouldGlide)
{
    if (std::exchange (current, p) == p || getWidth() == 0) return;
    arrange (shouldGlide && ! motion::isReduced);
}

void DeviceFace::resized()                              { arrange (false); }

void DeviceFace::putComponent (juce::Component& c, juce::Rectangle<int> area)
{
    const auto place = area.translated (0, -top());
    if (const auto known = std::ranges::find (placed, &c, &decltype (placed)::value_type::first); known != placed.end()) known->second = place;
    else placed.emplace_back (&c, place);
}

void DeviceFace::putKnob (std::string_view id, int centerX, int nameLine, Knob::Size size, int width)
{
    auto& k = knob (id);
    k.setFaceSize (size);
    putComponent (k, { centerX - width / 2, nameLine - ParameterKnob::nameLine (size), width, ParameterKnob::heightFor (size) });
}

void DeviceFace::putKnobs (juce::Rectangle<int> row, Knob::Size size, std::initializer_list<std::string_view> ids)
{
    const int count = juce::jmax (1, (int) ids.size()), width = juce::jmin (row.getWidth() / count, 90);
    int i = 0;
    for (auto id : ids)
    {
        if (! id.empty()) putKnob (id, row.getX() + row.getWidth() * (2 * i + 1) / (2 * count), row.getY(), size, width);
        ++i;
    }
}

juce::Rectangle<int> DeviceFace::putPair (juce::Component& main, juce::Component& second, juce::Rectangle<int> area, juce::Point<int> sizeOfSecond)
{
    constexpr int between = 8;
    const bool isStacked = area.getHeight() >= 2 * sizeOfSecond.y + between;
    const auto beside = isStacked ? area.removeFromTop (sizeOfSecond.y) : area.removeFromRight (sizeOfSecond.x);
    if (isStacked) area.removeFromTop (between); else area.removeFromRight (between);
    putComponent (main, area);
    putComponent (second, beside);
    return beside;
}

void DeviceFace::putGroup (juce::Rectangle<int> area, const char* title)            { groups.push_back ({ area.translated (0, -top()), title }); }

void DeviceFace::arrange (bool shouldGlide)
{
    groups.clear();
    placed.clear();
    moves.clear();
    layOut (current, { getWidth(), getHeight() + top() + (current == Page::docked ? 0 : windowTop) });

    for (auto& [c, area] : placed)
    {
        moves.push_back ({ c, c->getBounds(), area, ! c->isVisible() || c->getBounds().isEmpty() });
        if (c->getParentComponent() == nullptr) addAndMakeVisible (c);
        c->setVisible (true);
    }

    for (auto* child : getChildren())
        if (std::ranges::none_of (placed, [child] (auto& p) { return p.first == child; })) child->setVisible (false);

    way.jump (shouldGlide ? 0.0 : 1.0);
    if (shouldGlide) way.to (1.0, motion::time::panel);
    steps.rest();
    moveOn();
    repaint();
}

/** What was on the page before travels, and what is new appears where it belongs. */
void DeviceFace::moveOn()
{
    const auto f = way.isMoving() ? (float) way.value() : 1.0f;
    const auto between = [f] (int a, int b) { return juce::roundToInt ((float) a + (float) (b - a) * f); };

    for (auto& m : moves)
    {
        if (m.what == nullptr) continue;
        m.what->setBounds (m.isNew || f >= 1.0f ? m.to
                                                : juce::Rectangle<int> (between (m.from.getX(), m.to.getX()), between (m.from.getY(), m.to.getY()), between (m.from.getWidth(), m.to.getWidth()), between (m.from.getHeight(), m.to.getHeight())));
        if (m.isNew) m.what->setAlpha (f);
    }

    if (f >= 1.0f) moves.clear();
}

void DeviceFace::refresh()
{
    if (way.isMoving())
    {
        way.step (steps.next (juce::Time::getMillisecondCounterHiRes() * 0.001), 0.002);
        moveOn();
        repaint();
    }

    DeviceView::refresh();
    for (auto* child : getChildren())
        if (auto* display = dynamic_cast<DeviceDisplay*> (child); display != nullptr && display->isVisible()) display->refresh();
}

juce::Colour DeviceFace::colorUnder (juce::Point<int> p) const
{
    const auto plate = colorAt (p.y);
    const bool isInGroup = std::ranges::any_of (groups, [p] (auto& group) { return group.area.contains (p); });
    return isInGroup ? plate.interpolatedWith (juce::Colours::black, darkness) : plate;
}

void DeviceFace::paint (juce::Graphics& g)
{
    for (auto& group : groups)
    {
        g.setColour (juce::Colours::black.withAlpha (darkness));
        g.fillRoundedRectangle (group.area.toFloat(), size::radiusGroup);
        g.setColour (device.look().heading());
        drawText (g, group.title, TextStyle::smallStrong, group.area.withHeight (26).withTrimmedLeft (10).withTrimmedRight (10));
    }

    DeviceView::paint (g);
}
}
