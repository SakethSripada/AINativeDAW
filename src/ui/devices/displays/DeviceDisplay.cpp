#include "DeviceDisplay.h"
#include "ui/support/CanvasDrag.h"
#include "ui/theme/DeviceSurface.h"
#include <limits>

namespace daw::ui
{
DeviceDisplay::DeviceDisplay (ShownDevice& d) : device (d)      { setOpaque (true); }

void DeviceDisplay::refresh()
{
    if (! device.read (values) && ! isStale) return;
    isStale = false;
    shape.invalidate();
    valuesChanged();
    repaint();
}

void DeviceDisplay::setTitle (const juce::String& name, const juce::String& now)
{
    if (title == name && subtitle == now) return;
    title = name;
    subtitle = now;
    repaint();
}

std::optional<DeviceDisplay::Handle> DeviceDisplay::handleAt (juce::Point<float> p) const
{
    std::optional<Handle> nearest;
    float distance = std::numeric_limits<float>::max();

    for (auto& h : handles())
    {
        // Points come before lines, which would otherwise cover them.
        const float d = h.isLine ? std::abs (h.at.x - p.x) + 6.0f : h.isLevel ? std::abs (h.at.y - p.y) + 4.0f : h.at.getDistanceFrom (p);
        // Of two levels in one place, the later one is taken from below.
        const bool isBelow = h.isLevel && nearest && nearest->isLevel && std::abs (nearest->at.y - h.at.y) < 1.0f && p.y >= h.at.y;
        if (d >= h.reach || (d >= distance && ! (isBelow && d < 12.0f))) continue;
        distance = d;
        nearest = h;
    }

    return nearest;
}

std::optional<DeviceDisplay::Handle> DeviceDisplay::named (const juce::String& name) const
{
    for (auto& h : handles()) if (h.name == name) return h;
    return {};
}

juce::String DeviceDisplay::describe (const Handle& h) const
{
    juce::String text;
    for (auto* axis : { &h.x, &h.y })
        if (! axis->id.empty())
        {
            const auto& info = device.info (device.indexOf (axis->id));
            text += (text.isEmpty() ? "" : "   ") + toJuce (info.name) + " " + parameterText (info, value (axis->id));
        }
    return text;
}

void DeviceDisplay::paint (juce::Graphics& g)
{
    if (hasLayers)
    {
        const auto paintGround = [this] (juce::Graphics& to)
        {
            ground.paint (to, getLocalBounds(), true, [this] (juce::Graphics& glass) { drawGlass (glass, getLocalBounds(), device.look(), glow); drawGround (glass); });
        };

        // The shape is kept with the ground under it. Copying one opaque picture costs a third of blending a second over the first.
        if (hasShape) shape.paint (g, getLocalBounds(), true, [&] (juce::Graphics& to) { paintGround (to); drawShape (to); });
        else          paintGround (g);
    }
    else drawGlass (g, getLocalBounds(), device.look());

    draw (g);

    if (title.isNotEmpty())
    {
        auto line = getLocalBounds().withHeight (titleHeight).reduced (12, 0);
        g.setColour (color::text);
        drawText (g, title, TextStyle::strong, line);
        g.setColour (color::text3);
        drawText (g, subtitle, TextStyle::small, line.withTrimmedLeft (juce::roundToInt (textWidth (title, TextStyle::strong)) + 8));
    }

    const auto current = currentHandle();
    for (auto& h : handles())
    {
        if (h.isLevel || ! h.isDrawn) continue;
        const bool isCurrent = h.name == current;
        const auto tint = isCurrent ? color::select : device.color();

        if (h.isLine)
        {
            g.setColour (tint);
            g.fillRect (h.at.x - 0.5f, 0.0f, isCurrent ? 2.0f : 1.0f, (float) getHeight());
            fillRounded (g, juce::Rectangle<float> (7.0f, 8.0f).withCentre ({ h.at.x, 4.0f }), tint, size::radiusNote, bottomCorners);
        }
        else
        {
            drawDot (g, h.at, isCurrent ? 21.0f : 17.0f, device.color().withAlpha (isCurrent ? 0.26f : 0.16f));
            drawHandle (g, h.at, color::select, isCurrent ? 10.0f : 8.0f);
        }
    }

    // Its name and value while it is held, and for a point or marker also under the pointer.
    if (const auto shown = named (current); shown && (drag || ! shown->isLevel))
    {
        const auto text = describe (*shown);
        const int width = juce::jmin (getWidth(), juce::roundToInt (textWidth (text, TextStyle::small)) + 12);
        const auto box = juce::Rectangle<int> (width, 17).withX (shown->at.x < (float) getWidth() * 0.5f ? getWidth() - width - 3 : 3).withY (3);
        fillRounded (g, box.toFloat(), color::on, size::radiusItem);
        g.setColour (color::ink);
        drawText (g, text, TextStyle::small, box, juce::Justification::centred);
    }

    finishGlass (g, getLocalBounds(), colorBehind (*this, 0), colorBehind (*this, getHeight() - 1));
}

//==============================================================================
void DeviceDisplay::mouseMove (const juce::MouseEvent& e)
{
    const auto found = handleAt (e.position);
    const auto name = found ? found->name : juce::String();
    if (std::exchange (hovered, name) != name) repaint();
    setMouseCursor (! found ? juce::MouseCursor::NormalCursor
                            : found->x.id.empty() ? juce::MouseCursor::UpDownResizeCursor
                            : found->y.id.empty() ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor);
}

void DeviceDisplay::mouseExit (const juce::MouseEvent&)
{
    if (std::exchange (hovered, juce::String()).isNotEmpty()) repaint();
}

void DeviceDisplay::mouseDown (const juce::MouseEvent& e)
{
    ValueControl::finishWheelEdit();

    // The second click of two on a point resets it. Elsewhere each counts, as when somebody taps a rhythm.
    const auto found = handleAt (e.position);
    if (! found || e.mods.isPopupMenu())  press (e);
    else if (e.getNumberOfClicks() == 1)  drag = Drag { *found, e.position, {} };
}

void DeviceDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (! drag) return;

    if (! device.isChanging())
    {
        if (drag->moved != juce::Point<float>()) return;            // taken back with Escape
        if (! isRealDrag (e)) return;
        device.begin (drag->start.name);
    }

    drag->moved += (e.position - drag->last) * (e.mods.isShiftDown() ? 0.1f : 1.0f);
    drag->last = e.position;
    const auto at = drag->start.exact.value_or (drag->start.at) + drag->moved;

    std::vector<ShownDevice::Value> changes;
    if (const auto& both = drag->start.valuesAt)
    {
        const auto values = both (at);
        changes = { { drag->start.x.id, values.x }, { drag->start.y.id, values.y } };
    }
    else
    {
        if (auto& x = drag->start.x; ! x.id.empty()) changes.push_back ({ x.id, x.valueAt (at.x) });
        if (auto& y = drag->start.y; ! y.id.empty()) changes.push_back ({ y.id, y.valueAt (at.y) });
    }
    device.change (changes);
}

void DeviceDisplay::mouseUp (const juce::MouseEvent&)
{
    if (drag && device.isChanging()) device.end (true);
    if (std::exchange (drag, std::nullopt)) repaint();
}

void DeviceDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto found = handleAt (e.position);
    if (! found) return;

    std::vector<ShownDevice::Value> changes;
    for (auto* axis : { &found->x, &found->y })
        if (! axis->id.empty()) changes.push_back ({ axis->id, device.info (device.indexOf (axis->id)).defaultValue });
    device.set (std::move (changes), "Reset " + found->name.toLowerCase());
}

Hint DeviceDisplay::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (const auto found = handleAt (p.toFloat())) return { found->name, { { "Drag", "Change" }, { "Shift drag", "Fine" }, { "Double-click", "Reset" } } };
    return {};
}

void releaseDisplays (juce::Component& parent)
{
    if (auto* keeper = dynamic_cast<KeepsPictures*> (&parent)) keeper->release();
    for (auto* child : parent.getChildren()) releaseDisplays (*child);
}
}
