#include "PatternBar.h"

namespace daw::ui
{
PatternBar::PatternBar (Workspace& w, const ShownNotes& s) : workspace (w), shown (s), actions (w)
{
    for (auto* c : std::initializer_list<juce::Component*> { &patterns, &add, &copy }) addAndMakeVisible (c);
    patterns.setStrong (true);
    patterns.setTextWhenNone ("No pattern");
    add.setTooltip (tooltipFor (Action::newPattern));
    copy.setTooltip (tooltipFor (Action::duplicatePattern));
    add.setReasonWhenDisabled ("Select the track that it is for first");
    patterns.setReasonWhenDisabled ("Choose a track with a sound first");
    copy.setReasonWhenDisabled ("Choose a clip to copy first");
    add.onClick = [this] { actions.perform (Action::newPattern, *this); };
    copy.onClick = [this] { actions.perform (Action::duplicatePattern, *this); };

    patterns.onChange = [this] (int number)
    {
        if (number == newNumber) return workspace.addClip();
        workspace.selection.clear();
        workspace.selection.setPattern (number);

        // The track may be one that this pattern doesn't play.
        if (const auto* p = workspace.scene.pattern (number); p != nullptr && ! workspace.playsTrack (*p, workspace.selection.track())) workspace.selection.setTrack (p->owner);
    };

    patterns.extendMenu = [this] (juce::PopupMenu& menu)
    {
        menu.addSubMenu ("Ready pattern at the playhead", actions.readyMenu (workspace.transport.position()));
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
    items.push_back ({ newNumber, "New clip", {}, ! items.empty() });

    patterns.setEnabled (items.size() > 1 || shown.item() != nullptr);
    patterns.setItems (std::move (items));
    patterns.setSelected (shown.pattern());
    copy.setEnabled (actions.canPerform (Action::duplicatePattern));
    add.setEnabled (actions.canPerform (Action::newPattern));

    const auto* p = shown.item();
    const auto* owner = p != nullptr ? workspace.scene.track (p->owner) : nullptr;
    const auto now = p == nullptr ? std::nullopt : std::optional (owner != nullptr ? owner->color : color::thumb);
    if (std::exchange (mark, now) != now) repaint();
}

void PatternBar::addTo (juce::PopupMenu& menu)
{
    patterns.addTo (menu);
    add.addTo (menu);
    copy.addTo (menu);
}

void PatternBar::paint (juce::Graphics& g)
{
    if (mark) fillRounded (g, juce::Rectangle<int> (0, (getHeight() - 8) / 2, 8, 8).toFloat(), *mark, size::radiusNote);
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
