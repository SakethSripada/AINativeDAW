#pragma once

#include "ui/controls/Button.h"
#include "ui/modulation/ModulationActions.h"

namespace daw::ui
{
/** Everything that one modulator moves, with how far, and a button to let it move something else. */
class TargetList final : public juce::Component
{
public:
    TargetList (Workspace&, int modulator);
    ~TargetList() override;

    void update();                          // after the project changed
    int count() const                       { return (int) rows.size(); }

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    class Row;

    Workspace& workspace;
    const int modulator;
    juce::Component content;
    juce::Viewport viewport;
    std::vector<std::unique_ptr<Row>> rows;
    Button add { "Move something", Icon::plus, "Move something", Button::Face::solid };

    void showChoices();
};
}
