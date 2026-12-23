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

    setEditor (Editor::mixer, std::make_unique<MissingPane> ("The mixer isn't built yet. Levels, mute and solo are in the track list."));
    setEditor (Editor::devices, std::make_unique<MissingPane> ("Instruments and effects can't be added here yet."));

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
    if (onStateChanged) onStateChanged();
}

void Dock::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    g.setColour (colour::edge);
    g.fillRect (0, tabHeight - 1, getWidth(), 1);
}

void Dock::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (tabHeight).withTrimmedBottom (1);
    top.removeFromRight (6);
    collapse.setBounds (top.removeFromRight (24).withSizeKeepingCentre (24, size::controlHeight));
    maximise.setBounds (top.removeFromRight (24).withSizeKeepingCentre (24, size::controlHeight));
    tabs.setBounds (top);
    for (auto& e : editors) if (e != nullptr) e->setBounds (area);
}
}
