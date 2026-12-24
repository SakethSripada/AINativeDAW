#include "DeviceHeader.h"
#include "commands/CompareCommand.h"
#include "ui/devices/DeviceActions.h"

namespace daw::ui
{
CompareSwitch::CompareSwitch (ShownDevice& d) : device (d)
{
    setTitle ("Compare A and B");
    setTooltip ("Two states of the device to compare. Alt-click copies this one to the other");
    refresh();
}

void CompareSwitch::refresh()
{
    if (const auto* plugin = device.plugin())
        if (const char now = commands::comparedState (*plugin); std::exchange (shown, now) != now) repaint();
}

void CompareSwitch::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().toFloat(), size::radiusControl);
    auto cells = getLocalBounds().reduced (2);

    for (char state : { 'A', 'B' })
    {
        const auto cell = cells.removeFromLeft (20);
        if (state == shown) drawRaised (g, cell.toFloat(), device.look().face(), size::radiusNote);
        g.setColour (state == shown ? color::ink : color::text2);
        drawText (g, juce::String::charToString ((juce::juce_wchar) state), state == shown ? TextStyle::strong : TextStyle::body, cell.withTrimmedBottom (1), juce::Justification::centred);
    }
}

void CompareSwitch::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const std::string other = shown == 'A' ? "B" : "A";
    if (e.mods.isAltDown())
    {
        if (device.workspace.perform<commands::DeviceCompare> ({ DeviceRef { device.number }, other, true }, "Copy to " + toJuce (other)) && device.workspace.onDone)
            device.workspace.onDone (juce::String::charToString ((juce::juce_wchar) shown) + " was copied to " + toJuce (other));
        return;
    }

    if ((e.x < getWidth() / 2 ? "A" : "B") == other) device.workspace.perform<commands::DeviceCompare> ({ DeviceRef { device.number }, other }, "Switch to " + toJuce (other));
    refresh();
}

Hint CompareSwitch::hintAt (juce::Point<int>, juce::ModifierKeys)       { return { "Compare A and B", { { "Click", "Switch" }, { "Alt click", "Copy to the other" } } }; }

//==============================================================================
DeviceHeader::DeviceHeader (Workspace& w, const DeviceItem& d, Form f) : workspace (w), item (d), form (f), look (DeviceLook::of (d.type))
{
    // Its empty parts belong to whatever it stands on, which can be dragged by them.
    setInterceptsMouseClicks (false, true);

    addAndMakeVisible (power);
    power.onClick = [this] { toggleDevice (workspace, item.number); };

    if (! item.type.empty() && ! item.isBroken)
    {
        device = std::make_unique<ShownDevice> (workspace, item.number);
        presetBar = std::make_unique<PresetBar> (*device, isDocked());
        addAndMakeVisible (*presetBar);
    }

    if (isDocked())
    {
        for (auto* b : { &open, &menu }) addAndMakeVisible (b);
        open.setVisible (item.hasWindow);
        open.onClick = [this] { openDevice (workspace, item.number); };
        menu.onClick = [this] { showDeviceMenu (workspace, item.number, this); };
    }
    else
    {
        if (device != nullptr)
        {
            compareSwitch = std::make_unique<CompareSwitch> (*device);
            addAndMakeVisible (*compareSwitch);
        }

        zoom.setIconAfterLabel (true);
        zoom.setIconSize (9.0f);
        zoom.onClick = [this] { if (onChooseSize) onChooseSize(); };
        close.onClick = [this] { if (onClose) onClose(); };
        for (auto* b : { &zoom, &close }) addAndMakeVisible (b);
    }

    for (auto* b : { &power, &open, &menu, &close }) b->setIconSize (isDocked() ? 12.0f : 13.0f);
    setItem (d);
}

void DeviceHeader::setItem (const DeviceItem& now)
{
    item = now;
    power.setIconColor (item.isActive ? look.accent : color::textOff);
    power.setTooltip (item.isActive ? "Turn off" : "Turn on");
    resized();
    repaint();
}

void DeviceHeader::setZoom (double z)
{
    zoom.setLabel (juce::String (juce::roundToInt (z * 100.0)) + " %");
    resized();
}

void DeviceHeader::refresh()
{
    if (presetBar != nullptr) presetBar->refresh();
    if (compareSwitch != nullptr) compareSwitch->refresh();
}

int DeviceHeader::nameEnd() const
{
    return (isDocked() ? 51 : 61) + juce::roundToInt (textWidth (displayName (item), isDocked() ? TextStyle::strong : TextStyle::title));
}

void DeviceHeader::resized()
{
    auto row = getLocalBounds().withSizeKeepingCentre (getWidth(), size::controlHeight);

    if (isDocked())
    {
        power.setBounds (row.removeFromLeft (26).withTrimmedLeft (4));
        menu.setBounds (row.removeFromRight (28).withTrimmedRight (4));
        if (open.isVisible()) open.setBounds (row.removeFromRight (22));
        if (presetBar == nullptr) return;

        // No wider than a name needs, so that there is header left to drag.
        const auto rest = row.withLeft (juce::jmin (nameEnd() + 12, row.getRight() - 70)).withTrimmedRight (2).reduced (0, 1);
        presetBar->setBounds (rest.withWidth (juce::jmin (240, rest.getWidth())));
        return;
    }

    power.setBounds (row.removeFromLeft (29).withTrimmedLeft (6));
    close.setBounds (row.removeFromRight (29).withTrimmedRight (5));

    zoom.setVisible (getWidth() >= 620);
    if (zoom.isVisible()) zoom.setBounds (row.removeFromRight (zoom.idealWidth()));
    row.removeFromRight (8);
    if (compareSwitch != nullptr) compareSwitch->setBounds (row.removeFromRight (CompareSwitch::width).withSizeKeepingCentre (CompareSwitch::width, CompareSwitch::height));

    if (presetBar == nullptr) return;
    const int width = juce::jmin (300, juce::roundToInt ((float) getWidth() * 0.36f)), left = nameEnd() + 14, right = row.getRight() - 12;
    const int x = juce::jlimit (left, juce::jmax (left, right - width), (getWidth() - width) / 2 - 6);
    presetBar->setBounds (x, (getHeight() - 24) / 2, juce::jmin (width, right - x), 24);
}

void DeviceHeader::paint (juce::Graphics& g)
{
    drawRaised (g, getLocalBounds().toFloat(), look.header(), isDocked() ? size::radiusSheet : 0.0f, isDocked() ? topCorners : noCorners);
    if (! isDocked())
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (PixelGrid (g).across (0.0f, (float) getHeight() - 1.0f, (float) getWidth()));
    }

    const int side = isDocked() ? 18 : 20;
    const bool isOn = item.isActive && ! item.isBroken;
    drawEmblem (g, juce::Rectangle<int> (isDocked() ? 27 : 33, (getHeight() - side) / 2, side, side).toFloat(), look, isOn);
    g.setColour (isOn ? color::text : color::text2);
    const int right = presetBar != nullptr ? presetBar->getX() : open.isVisible() && isDocked() ? open.getX() : getWidth() - 70;
    drawText (g, displayName (item), isDocked() ? TextStyle::strong : TextStyle::title, getLocalBounds().withTrimmedLeft (isDocked() ? 51 : 61).withRight (right - 4));
}
}
