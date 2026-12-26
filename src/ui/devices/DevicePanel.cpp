#include "DevicePanel.h"
#include "commands/PluginCommands.h"
#include "commands/PluginLibraryCommands.h"
#include "plugins/PluginLibrary.h"
#include "ui/devices/DeviceActions.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/support/Actions.h"
#include "ui/support/WindowServices.h"

namespace daw::ui
{
namespace
{
constexpr int emptyWidth = 220;

const te::ExternalPlugin* pluginOf (const Workspace& w, int number)        { return dynamic_cast<te::ExternalPlugin*> (w.session.project().device (number)); }
}

DevicePanel::DevicePanel (Workspace& w, const DeviceItem& d) : number (d.number), workspace (w), item (d), look (DeviceLook::of (d.type)), header (w, d, DeviceHeader::Form::docked)
{
    setTitle (item.name);
    addAndMakeVisible (header);
    if (! item.isBroken) view = createDeviceView (workspace, item);
    if (view != nullptr) addAndMakeVisible (*view);
    addMouseListener (&presses, true);
    update();
}

void DevicePanel::update()
{
    if (const auto* now = workspace.scene.device (number)) item = *now;
    isSelected = workspace.selection.device() == number;
    header.setItem (item);
    updateRetry();
    repaint();
}

void DevicePanel::updateRetry()
{
    const auto* plugin = item.isBroken ? pluginOf (workspace, number) : nullptr;
    const auto blocked = plugin != nullptr ? plugins::PluginLibrary::of (plugin->engine).findBlocked (plugin->desc.fileOrIdentifier) : std::nullopt;
    if (blocked.has_value() == (retry != nullptr)) return;
    if (! blocked) return retry.reset();

    retry = std::make_unique<Button> ("Try again", Icon::none, "Try again", Button::Face::solid);
    retry->onClick = [this, file = blocked->file] { workspace.perform<commands::PluginRetry> ({ file.toStdString() }); };
    addAndMakeVisible (*retry);
    resized();
}

void DevicePanel::rest()
{
    if (! std::exchange (isResting, true)) releaseDisplays (*this);
}

void DevicePanel::select()
{
    if (workspace.selection.device() != number) workspace.selection.setDevice (number);
}

int DevicePanel::idealWidth() const     { return view != nullptr ? view->idealWidth() : emptyWidth; }
bool DevicePanel::cancelDrag()          { return drag.cancel() || (view != nullptr && view->cancelDrag()); }

void DevicePanel::resized()
{
    header.setBounds (getLocalBounds().removeFromTop (headerHeight));
    if (view != nullptr) view->setBounds (getLocalBounds().withTrimmedTop (headerHeight));
    if (retry == nullptr) return;
    const auto area = getLocalBounds().withTrimmedTop (headerHeight).reduced (DeviceView::margin);
    const int above = juce::roundToInt (std::ceil (reasonIn (area.getWidth()).getHeight())) + size::inset;
    retry->setBounds (area.withTrimmedTop (above).withSize (retry->idealWidth(), size::controlHeight));
}

void DevicePanel::paint (juce::Graphics& g)
{
    {
        const juce::Graphics::ScopedSaveState state (g);
        if (g.reduceClipRegion (getLocalBounds().withTrimmedTop (headerHeight))) drawPlate (g, getLocalBounds(), look);
    }

    if (view != nullptr) return;
    const auto area = getLocalBounds().withTrimmedTop (headerHeight).reduced (DeviceView::margin);
    reasonIn (area.getWidth()).draw (g, area.toFloat());
}

juce::TextLayout DevicePanel::reasonIn (int width) const
{
    juce::String reason ("This version doesn't know this device. Its settings are kept.");
    if (const auto* plugin = pluginOf (workspace, number))
        reason = toJuce (commands::whyNotLoaded (*plugin)) + ". Its settings are kept.";

    juce::AttributedString text;
    text.append (reason, fontFor (TextStyle::body), color::text2);
    text.setWordWrap (juce::AttributedString::byWord);
    juce::TextLayout layout;
    layout.createLayout (text, (float) width);
    return layout;
}

void DevicePanel::paintOverChildren (juce::Graphics& g)
{
    if (! item.isActive)
    {
        g.setColour (color::panel.withAlpha (0.55f));
        g.fillRect (getLocalBounds().withTrimmedTop (headerHeight));
    }

    drawSheetCorners (g, getLocalBounds(), color::recess);
    if (isSelected) drawSelectRing (g, getLocalBounds().toFloat(), size::radiusSheet);
}

//==============================================================================
void DevicePanel::mouseDown (const juce::MouseEvent& e)
{
    drag.press();
    if (e.mods.isPopupMenu() && e.y < headerHeight) showDeviceMenu (workspace, number, this);
}

void DevicePanel::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mouseDownPosition.y >= headerHeight || ! e.mods.isLeftButtonDown() || ! drag.move (isRealDrag (e))) return;
    setMouseCursor (e.mods.isAltDown() ? juce::MouseCursor::CopyingCursor : juce::MouseCursor::DraggingHandCursor);
    if (onDrag) onDrag (e.getScreenPosition());
}

void DevicePanel::mouseUp (const juce::MouseEvent& e)
{
    setMouseCursor (juce::MouseCursor::NormalCursor);
    if (drag.release() == HeldDrag::End::drop && onDrop) onDrop (e.mods);       // may delete this panel
}

void DevicePanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.y < headerHeight && item.hasWindow) openDevice (workspace, number);
}

Hint DevicePanel::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (p.y >= headerHeight) return { displayName (item), {} };
    return { displayName (item), { { "Double click", "Open window" }, { "Drag", "Move" }, { "Alt drag", "Copy" }, { "Right click", "Menu" }, { shortcutText (Action::remove), "Delete" } } };
}
}
