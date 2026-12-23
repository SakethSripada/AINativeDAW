#include "DevicePanel.h"
#include "commands/PluginCommands.h"
#include "ui/devices/DeviceActions.h"
#include "ui/support/Actions.h"

namespace daw::ui
{
namespace
{
constexpr int emptyWidth = 220;
}

DevicePanel::DevicePanel (Workspace& w, const DeviceItem& d) : number (d.number), workspace (w), item (d)
{
    setTitle (item.name);
    for (auto* b : { &power, &open, &presets, &menu }) { addAndMakeVisible (b); b->setIconSize (12.0f); }
    open.setVisible (item.type.empty() && ! item.isBroken);
    presets.setVisible (! item.type.empty() && ! item.isBroken);
    power.onClick = [this] { toggleDevice (workspace, number); };
    open.onClick = [this] { openDevice (workspace, number); };
    presets.onClick = [this] { showPresetMenu (workspace, number, presets); };
    menu.onClick = [this] { showDeviceMenu (workspace, number); };

    if (! item.isBroken) view = createDeviceView (workspace, item);
    if (view != nullptr) addAndMakeVisible (*view);
    addMouseListener (&presses, true);
    update();
}

void DevicePanel::update()
{
    if (const auto* now = workspace.scene.device (number)) item = *now;
    isSelected = workspace.selection.device() == number;
    power.setIconColour (item.isActive ? colour::on : colour::textOff);
    power.setTooltip (item.isActive ? "Turn off" : "Turn on");
    repaint();
}

void DevicePanel::select()
{
    if (workspace.selection.device() != number) workspace.selection.setDevice (number);
}

int DevicePanel::idealWidth() const     { return view != nullptr ? view->idealWidth() : emptyWidth; }
bool DevicePanel::cancelDrag()          { return view != nullptr && view->cancelDrag(); }

void DevicePanel::resized()
{
    auto header = getLocalBounds().removeFromTop (headerHeight);
    power.setBounds (header.removeFromLeft (26).reduced (2));
    menu.setBounds (header.removeFromRight (26).reduced (2));
    if (open.isVisible()) open.setBounds (header.removeFromRight (24).reduced (0, 2));
    if (presets.isVisible()) presets.setBounds (header.removeFromRight (presets.idealWidth()).reduced (0, 2));
    if (view != nullptr) view->setBounds (getLocalBounds().withTrimmedTop (headerHeight));
}

void DevicePanel::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    const auto header = getLocalBounds().removeFromTop (headerHeight);
    g.setColour (isSelected ? colour::row : colour::raised);
    g.fillRect (header);
    g.setColour (colour::ground);
    g.fillRect (header.withTop (header.getBottom() - 1));

    g.setColour (item.isActive && ! item.isBroken ? colour::text : colour::text3);
    drawText (g, displayName (item), TextStyle::strong, header.withTrimmedLeft (28).withRight (open.isVisible() ? open.getX() : presets.isVisible() ? presets.getX() : menu.getX()));

    if (view != nullptr) return;
    auto area = getLocalBounds().withTrimmedTop (headerHeight).reduced (DeviceView::margin);
    juce::String reason ("This version doesn't know this device. Its settings are kept.");
    if (auto* plugin = dynamic_cast<te::ExternalPlugin*> (workspace.session.project().device (number)))
        reason = toJuce (commands::whyNotLoaded (*plugin)) + ". Its settings are kept.";

    juce::AttributedString text;
    text.append (reason, fontFor (TextStyle::body), colour::text2);
    text.setWordWrap (juce::AttributedString::byWord);
    text.draw (g, area.toFloat());
}

void DevicePanel::paintOverChildren (juce::Graphics& g)
{
    if (! item.isActive)
    {
        g.setColour (colour::panel.withAlpha (0.55f));
        g.fillRect (getLocalBounds().withTrimmedTop (headerHeight));
    }

    if (isSelected)
    {
        g.setColour (colour::select);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.75f), size::radiusControl, 1.5f);
    }
}

//==============================================================================
void DevicePanel::mouseDown (const juce::MouseEvent& e)
{
    isDragging = false;
    if (e.mods.isPopupMenu() && e.y < headerHeight) showDeviceMenu (workspace, number);
}

void DevicePanel::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mouseDownPosition.y >= headerHeight || ! e.mods.isLeftButtonDown() || (! isDragging && ! isRealDrag (e))) return;
    isDragging = true;
    setMouseCursor (e.mods.isAltDown() ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
    if (onDrag) onDrag (e.getScreenPosition());
}

void DevicePanel::mouseUp (const juce::MouseEvent& e)
{
    setMouseCursor (juce::MouseCursor::NormalCursor);
    if (std::exchange (isDragging, false) && onDrop) onDrop (e.mods);       // may delete this panel
}

void DevicePanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.y < headerHeight && open.isVisible()) openDevice (workspace, number);
}

Hint DevicePanel::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (p.y >= headerHeight) return { displayName (item), {} };
    return { displayName (item), { { "Drag", "Move" }, { "Alt drag", "Copy" }, { "Right click", "Menu" }, { shortcutText (Action::remove), "Delete" } } };
}
}
