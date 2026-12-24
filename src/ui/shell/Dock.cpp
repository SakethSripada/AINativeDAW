#include "Dock.h"

namespace daw::ui
{
Dock::Dock()
    : tabs ({ { Icon::steps, "Steps", shortcutText (Action::showSteps) }, { Icon::notes, "Notes", shortcutText (Action::showNotes) },
              { Icon::mixer, "Mixer", shortcutText (Action::showMixer) }, { Icon::devices, "Devices", shortcutText (Action::showDevices) } })
{
    setOpaque (true);
    setTitle ("Editors");
    tabs.setTitle ("Editors");
    for (auto* c : std::initializer_list<juce::Component*> { &tabs, &maximize, &collapse }) addAndMakeVisible (c);

    tabs.onChange = [this] (int i) { show ((Editor) i); };
    tabs.onDoubleClick = [this] (int) { setMaximized (! isMaximized); };
    maximize.onClick = [this] { setMaximized (! isMaximized); };
    collapse.onClick = [this] { setOpen (! isOpen); };
    update();
}

void Dock::setEditor (Editor e, std::unique_ptr<Pane> pane)
{
    auto& place = editors[(std::size_t) e];
    place = std::move (pane);
    addChildComponent (*place);
    place->onCaptionChanged = [this] { repaint (captionArea()); };
    update();
    resized();
}

void Dock::show (Editor e)
{
    tabs.setSelected ((int) e);
    isOpen = true;
    update();
}

void Dock::setOpen (bool open)
{
    if (std::exchange (isOpen, open) != open) update();
}

void Dock::setMaximized (bool m)
{
    isOpen = isOpen || m;
    if (std::exchange (isMaximized, m) != m) update();
}

void Dock::setPaneHasFocus (bool f)     { tabs.setPaneHasFocus (f); }

void Dock::update()
{
    for (std::size_t i = 0; i < editors.size(); ++i)
        if (editors[i] != nullptr) editors[i]->setVisible (isOpen && (int) i == tabs.getSelected());

    maximize.setTooltip (isMaximizedNow() ? "Restore\tEsc" : "Maximize\tShift " + tabs.getTab (tabs.getSelected()).shortcut);
    collapse.setTooltip (isOpen ? "Hide editor\t" : "Show editor\t");
    collapse.setToggleState (false, juce::dontSendNotification);
    repaint();
    if (onStateChanged) onStateChanged();
}

void Dock::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);

    const auto* pane = currentPane();
    const auto caption = pane != nullptr ? pane->caption() : std::nullopt;
    auto area = captionArea();
    if (! caption || area.getWidth() < 80) return;

    fillRounded (g, area.removeFromLeft (9).withSizeKeepingCentre (9, 9).toFloat(), caption->color, size::radiusNote);
    area.removeFromLeft (6);
    g.setColour (color::text);
    drawText (g, caption->name, TextStyle::strong, area.removeFromLeft (juce::jmin (area.getWidth(), juce::roundToInt (textWidth (caption->name, TextStyle::strong)) + 12)));
    g.setColour (color::text2);
    drawText (g, caption->detail, TextStyle::body, area);
}

juce::Rectangle<int> Dock::captionArea() const
{
    return getLocalBounds().withHeight (tabHeight).withLeft (tabs.getRight() + 12).withRight (juce::jmax (tabs.getRight() + 12, maximize.getX() - 6));
}

void Dock::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (tabHeight);
    top.removeFromRight (6);
    collapse.setBounds (top.removeFromRight (24).withSizeKeepingCentre (24, size::controlHeight));
    maximize.setBounds (top.removeFromRight (24).withSizeKeepingCentre (24, size::controlHeight));
    top.removeFromRight (size::gap);
    tabs.setBounds (top.removeFromLeft (juce::jmin (top.getWidth(), tabs.idealWidth())));
    for (auto& e : editors) if (e != nullptr) e->setBounds (area);
}
}
