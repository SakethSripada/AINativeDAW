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
        if (measuring != nullptr) measuring->cancel(); else if (isChainMissing()) addMasteringChain (workspace, wanted); else measure();
    };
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
    if (measuring == nullptr) step.setLabel (isChainMissing() ? "Add mastering chain" : "Match loudness");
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
    if (measuring != nullptr) step.setLabel ("Measuring " + juce::String (juce::roundToInt (measuring->progress() * 100.0f)) + "%");
}

void MasterPanel::measure()
{
    measuredFile = std::make_unique<juce::TemporaryFile> (".wav");
    ExportOptions options;
    options.file = measuredFile->getFile();
    options.bitDepth = 32;
    options.allowMissingSamples = true;             // it is measured as it is heard now

    auto created = Export::create (workspace.session.project(), options);
    if (! created) return workspace.report (created.error());
    measuring = std::move (*created);
    measuring->start ([this, with = masterSettings (workspace)] (Status status) { measured (status, with); });
    showLoudness();
}

void MasterPanel::measured (const Status& status, const std::vector<double>& with)
{
    const auto done = std::exchange (measuring, nullptr);
    const auto loudness = done->loudness();
    update();

    if (! status) { if (status.error().message != "canceled") workspace.report (status.error()); }
    else if (! loudness || *loudness <= -60.0f) workspace.report ({ "the song is too short or too quiet to measure" });
    else if (masterSettings (workspace) != with) workspace.report ({ "the master was changed meanwhile, so nothing was done" });
    else matchLoudness (workspace, loudnessTargets()[(std::size_t) target], *loudness);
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
