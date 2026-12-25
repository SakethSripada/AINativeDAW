#pragma once

#include "engine/Export.h"
#include "ui/controls/Choice.h"
#include "ui/mixer/LoudnessReadout.h"

namespace daw::ui
{
/** Beside the fader of the master: how loud the song is, how loud it is meant to be, and the next step to get there. */
class MasterPanel final : public juce::Component
{
public:
    explicit MasterPanel (Workspace&);

    static constexpr int height = LoudnessReadout::height + 2 * (size::relatedGap + size::controlHeight);

    std::function<void (int target)> onTarget;

    void setTarget (int);                           // reports nothing
    void update();                                  // after the devices of the master changed
    void showLoudness();                            // once per frame

    void resized() override;

private:
    Workspace& workspace;
    int target = 0;
    std::vector<double> measuredWith;               // see masterSettings
    LoudnessReadout readout;
    Dropdown targets { "Loudness target" };
    std::unique_ptr<juce::TemporaryFile> measuredFile;      // outlives what writes it
    std::unique_ptr<Export> measuring;              // the whole song, whatever part of it was played
    Button step { "Mastering", Icon::none, "Add mastering chain", Button::Face::solid };

    void measure();
    void measured (const Status&, const std::vector<double>& with);

    bool isChainMissing() const                     { return masteringScript (workspace.scene, loudnessTargets()[(std::size_t) target]).isNotEmpty(); }
};
}
