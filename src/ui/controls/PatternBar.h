#pragma once

#include "ui/controls/Choice.h"
#include "ui/support/PatternActions.h"

namespace daw::ui
{
/** The start of both note editors' toolbars: which pattern is open, a new one, a copy. */
class PatternBar final : public juce::Component, public ToolItem
{
public:
    explicit PatternBar (Workspace&);
    void update();

    int idealWidth() const override         { return 214; }
    void addTo (juce::PopupMenu&) override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    Workspace& workspace;
    PatternActions actions;
    Dropdown patterns { "Pattern" };
    std::optional<juce::Colour> mark;           // of the track that the pattern belongs to
    Button add { "New pattern", Icon::plus }, copy { "Duplicate pattern", Icon::copy };
};
}
