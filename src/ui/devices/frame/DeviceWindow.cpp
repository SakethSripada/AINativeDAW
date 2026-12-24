#include "DeviceWindow.h"
#include "model/Project.h"

namespace daw::ui
{
std::unique_ptr<juce::Component> DeviceWindow::create (Workspace& w, te::Plugin& plugin, WindowServices& main)
{
    const auto* item = w.scene.device (Project::numberOf (plugin.state));
    if (item == nullptr || item->type.empty() || item->isBroken) return nullptr;
    return std::unique_ptr<juce::Component> (new DeviceWindow (w, *item, plugin, main));
}

DeviceWindow::DeviceWindow (Workspace& w, const DeviceItem& item, te::Plugin& p, WindowServices& m) : FloatingWindow (p), main (m), type (item.type), frame (w, item)
{
    addAndMakeVisible (frame);
    addAndMakeVisible (corner);
    const auto last = WindowMemory::get().of (type);
    frame.setPage (last.page);
    frame.onPageChanged = [this] (Page) { remember(); };
    frame.top().onClose = [this] { close(); };
    frame.top().onChooseSize = [this] { showSizes(); };

    setTopLeftPosition (plugin.windowState->choosePositionForPluginWindow());      // says which screen it has to fit on
    shownZoom = 0.0;
    setZoom (juce::jmin (last.zoom, largest()));
    open();
}

double DeviceWindow::largest() const
{
    const auto* display = juce::Desktop::getInstance().getDisplays().getDisplayForPoint (getPosition().toFloat());
    if (display == nullptr) return 2.0;
    double most = WindowMemory::sizes[0];
    for (double z : WindowMemory::sizes)
        if (frame.idealSize().x * z <= display->userBounds.getWidth() && frame.idealSize().y * z <= display->userBounds.getHeight()) most = z;
    return most;
}

void DeviceWindow::setZoom (double z)
{
    if (juce::approximatelyEqual (std::exchange (shownZoom, z), z)) return;
    const auto size = frame.idealSize();
    frame.setBounds (0, 0, size.x, size.y);
    frame.setTransform (juce::AffineTransform::scale ((float) z));
    frame.top().setZoom (z);
    setSize (juce::roundToInt (size.x * z), juce::roundToInt (size.y * z));
    corner.setBounds (getLocalBounds().removeFromBottom (14).removeFromRight (14));
}

void DeviceWindow::showSizes()
{
    juce::PopupMenu menu;
    for (double z : WindowMemory::sizes)
        menu.addItem (juce::String (juce::roundToInt (z * 100.0)) + " %", z <= largest(), juce::approximatelyEqual (z, shownZoom), [safe = SafePointer (this), z]
        {
            if (safe == nullptr) return;
            safe->setZoom (z);
            safe->keepOnScreen();
            safe->remember();
        });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withStandardItemHeight (24));
}

/** Within this window, which lies above the main one. */
void DeviceWindow::prompt (std::unique_ptr<juce::Component> content, juce::Rectangle<int> screenArea)
{
    juce::CallOutBox::launchAsynchronously (std::move (content), getLocalArea (nullptr, screenArea), this);
}

/** The picker opens in the main window. This one lies above that and would cover it, so it steps aside until then. */
void DeviceWindow::pick (const PickerRequest& request)
{
    auto asked = request;
    asked.from = getScreenBounds();
    asked.onClosed = [safe = SafePointer (this)] { if (safe != nullptr) safe->setVisible (true); };
    setVisible (false);
    main.pick (asked);
}

/** Escape first gives up what is being dragged. */
bool DeviceWindow::keyPressed (const juce::KeyPress& key)
{
    return (key == juce::KeyPress::escapeKey && frame.cancelDrag()) || FloatingWindow::keyPressed (key);
}

//==============================================================================
void DeviceWindow::Corner::paint (juce::Graphics& g)
{
    g.setColour (color::text3);
    for (float d : { 4.0f, 8.0f }) g.drawLine ((float) getWidth() - d - 1.0f, (float) getHeight() - 2.0f, (float) getWidth() - 2.0f, (float) getHeight() - d - 1.0f, 1.0f);
}

void DeviceWindow::Corner::mouseDrag (const juce::MouseEvent& e)
{
    const auto size = window.frame.idealSize();
    const auto at = e.getEventRelativeTo (&window).position;
    const double wanted = juce::jmax (at.x / (float) size.x, at.y / (float) size.y);
    double nearest = WindowMemory::sizes[0];
    for (double z : WindowMemory::sizes) if (z <= window.largest() && std::abs (z - wanted) < std::abs (nearest - wanted)) nearest = z;
    if (juce::approximatelyEqual (nearest, window.shownZoom)) return;
    window.setZoom (nearest);
    window.remember();
}
}
