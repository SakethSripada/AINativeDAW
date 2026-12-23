#include "Dock.h"

namespace daw::ui
{
Dock::Dock()
    : tabs ({ { Icon::steps, "Steps", shortcutText (Action::showSteps) }, { Icon::notes, "Notes", shortcutText (Action::showNotes) },
              { Icon::mixer, "Mixer", shortcutText (Action::showMixer) }, { Icon::devices, "Devices", shortcutText (Action::showDevices) } })
{
    setOpaque (true);
    setTitle ("Editors");
    for (auto* c : std::initializer_list<juce::Component*> { &tabs, &maximise, &collapse }) addAndMakeVisible (c);

    tabs.onChange = [this] (int i) { show ((Editor) i); };
    tabs.onDoubleClick = [this] (int) { setMaximised (! isMaximised); };
    maximise.onClick = [this] { setMaximised (! isMaximised); };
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

void Dock::setMaximised (bool m)
{
    isOpen = isOpen || m;
    if (std::exchange (isMaximised, m) != m) update();
}

void Dock::setPaneHasFocus (bool f)     { tabs.setPaneHasFocus (f); }

void Dock::update()
{
    for (std::size_t i = 0; i < editors.size(); ++i)
        if (editors[i] != nullptr) editors[i]->setVisible (isOpen && (int) i == tabs.getSelected());

    maximise.setTooltip (isMaximisedNow() ? "Restore\tEsc" : "Maximise\tShift " + tabs.getTab (tabs.getSelected()).shortcut);
    collapse.setTooltip (isOpen ? "Hide editor\t" : "Show editor\t");
    collapse.setToggleState (false, juce::dontSendNotification);
    repaint();
    if (onStateChanged) onStateChanged();
}

void Dock::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    g.setColour (colour::ground);
    g.fillRect (0, tabHeight - 1, getWidth(), 1);

    const auto* pane = currentPane();
    const auto caption = pane != nullptr ? pane->caption() : std::nullopt;
    auto area = captionArea();
    if (! caption || area.getWidth() < 80) return;

    g.setColour (caption->colour);
    g.fillRoundedRectangle (area.removeFromLeft (9).withSizeKeepingCentre (9, 9).toFloat(), 1.0f);
    area.removeFromLeft (6);
    g.setColour (colour::text);
    drawText (g, caption->name, TextStyle::strong, area.removeFromLeft (juce::jmin (area.getWidth(), juce::roundToInt (textWidth (caption->name, TextStyle::strong)) + 12)));
    g.setColour (colour::text2);
    drawText (g, caption->detail, TextStyle::body, area);
}

juce::Rectangle<int> Dock::captionArea() const
{
    return getLocalBounds().withHeight (tabHeight - 1).withLeft (tabs.getRight() + 12).withRight (juce::jmax (tabs.getRight() + 12, maximise.getX() - 6));
}

void Dock::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (tabHeight).withTrimmedBottom (1);
    top.removeFromRight (6);
    collapse.setBounds (top.removeFromRight (24).withSizeKeepingCentre (24, size::controlHeight));
    maximise.setBounds (top.removeFromRight (24).withSizeKeepingCentre (24, size::controlHeight));
    tabs.setBounds (top.removeFromLeft (juce::jmin (top.getWidth(), tabs.idealWidth())));
    for (auto& e : editors) if (e != nullptr) e->setBounds (area);
}
}
