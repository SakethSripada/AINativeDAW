#include "PatternBar.h"

namespace daw::ui
{
PatternBar::PatternBar (Workspace& w) : workspace (w), actions (w)
{
    for (auto* c : std::initializer_list<juce::Component*> { &patterns, &add, &copy }) addAndMakeVisible (c);
    patterns.setStrong (true);
    patterns.setTextWhenNone ("No pattern");
    add.setTooltip (tooltipFor (Action::newPattern));
    copy.setTooltip (tooltipFor (Action::duplicatePattern));
    patterns.setReasonWhenDisabled ("The song has no patterns yet");
    add.setReasonWhenDisabled ("Select the track that it is for first");
    copy.setReasonWhenDisabled ("Choose a pattern to copy first");
    add.onClick = [this] { actions.perform (Action::newPattern, *this); };
    copy.onClick = [this] { actions.perform (Action::duplicatePattern, *this); };

    patterns.onChange = [this] (int number)
    {
        workspace.selection.clear();
        workspace.selection.setPattern (number);

        // The track may be one that this pattern doesn't play.
        if (const auto* p = workspace.scene.pattern (number); p != nullptr && ! workspace.playsTrack (*p, workspace.selection.track())) workspace.selection.setTrack (p->owner);
    };

    patterns.extendMenu = [this] (juce::PopupMenu& menu)
    {
        const bool isChosen = actions.canPerform (Action::renamePattern);
        menu.addItem ("Rename pattern", isChosen, false, [this] { actions.perform (Action::renamePattern, *this); });
        menu.addItem ("Delete pattern", isChosen, false, [this] { actions.perform (Action::deletePattern, *this); });
    };
}

void PatternBar::update()
{
    std::vector<Dropdown::Item> items;
    for (auto& p : workspace.scene.patternList())
    {
        const auto* owner = workspace.scene.track (p.owner);
        items.push_back ({ p.number, p.name, owner != nullptr ? owner->color : juce::Colour() });
    }

    patterns.setEnabled (! items.empty());
    patterns.setItems (std::move (items));
    patterns.setSelected (workspace.selection.pattern());
    copy.setEnabled (actions.canPerform (Action::duplicatePattern));
    add.setEnabled (actions.canPerform (Action::newPattern));
    repaint();
}

void PatternBar::addTo (juce::PopupMenu& menu)
{
    patterns.addTo (menu);
    add.addTo (menu);
    copy.addTo (menu);
}

void PatternBar::paint (juce::Graphics& g)
{
    const auto* p = workspace.scene.pattern (workspace.selection.pattern());
    if (p == nullptr) return;
    const auto* owner = workspace.scene.track (p->owner);
    fillRounded (g, juce::Rectangle<int> (0, (getHeight() - 8) / 2, 8, 8).toFloat(), owner != nullptr ? owner->color : color::thumb, size::radiusNote);
}

void PatternBar::resized()
{
    auto area = getLocalBounds();
    area.removeFromLeft (14);
    patterns.setBounds (area.removeFromLeft (142));
    area.removeFromLeft (size::gap);
    add.setBounds (area.removeFromLeft (26));
    copy.setBounds (area.removeFromLeft (26));
}
}
