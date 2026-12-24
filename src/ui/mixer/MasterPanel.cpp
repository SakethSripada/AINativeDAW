#include "MasterPanel.h"

namespace daw::ui
{
MasterPanel::MasterPanel (Workspace& w) : workspace (w), readout (w)
{
    std::vector<Dropdown::Item> items;
    for (auto& t : loudnessTargets()) items.push_back ({ (int) items.size() + 1, juce::String (t.name) + " " + decibelText (t.loudness).upToFirstOccurrenceOf (".", false, false) });
    targets.setItems (std::move (items));
    targets.onChange = [this] (int id) { if (onTarget) onTarget (id - 1); };
    step.onClick = [this]
    {
        const auto& wanted = loudnessTargets()[(std::size_t) target];
        if (isChainMissing()) addMasteringChain (workspace, wanted); else matchLoudness (workspace, wanted, workspace.transport.loudness());
    };
    step.setReasonWhenDisabled ("Play the song first, also after a change to the master");
    for (auto* c : std::initializer_list<juce::Component*> { &readout, &targets, &step }) addAndMakeVisible (c);
    setTarget (0);
}

void MasterPanel::setTarget (int t)
{
    target = t;
    targets.setSelected (t + 1);
    readout.setTarget (loudnessTargets()[(std::size_t) t]);
    update();
}

void MasterPanel::update()
{
    step.setLabel (isChainMissing() ? "Add mastering chain" : "Match loudness");
    showLoudness();
}

void MasterPanel::showLoudness()
{
    if (auto now = masterSettings (workspace); now != measuredWith)
    {
        if (! measuredWith.empty())
        {
            workspace.transport.restartLoudness();
            workspace.levels.clearHighest (masterChannel);
        }

        measuredWith = std::move (now);
    }

    readout.showLoudness();
    step.setEnabled (step.getTitle() != "Match loudness" || isMeasured (workspace.transport.loudness()));
}

void MasterPanel::resized()
{
    // The numbers stay to the end when there is little room.
    auto area = getLocalBounds();
    const auto place = [&] (juce::Component& c, int height)
    {
        const bool fits = area.getHeight() >= height;
        c.setVisible (fits);
        if (fits) c.setBounds (area.removeFromTop (height));
        area.removeFromTop (size::relatedGap);
    };

    place (readout, juce::jmin (LoudnessReadout::height, area.getHeight()));
    place (targets, size::controlHeight);
    place (step, size::controlHeight);
}
}
