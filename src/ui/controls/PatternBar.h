#pragma once

#include "ui/controls/Choice.h"
#include "ui/support/PatternActions.h"
#include "ui/support/ShownNotes.h"

namespace daw::ui
{
/** The start of both note editors' toolbars: which pattern is open, a new clip, a copy. */
class PatternBar final : public juce::Component, public ToolItem
{
public:
    PatternBar (Workspace&, const ShownNotes&);
    void update();

    int idealWidth() const override         { return 214; }
    void addTo (juce::PopupMenu&) override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    Workspace& workspace;
    const ShownNotes& shown;
    PatternActions actions;
    Dropdown patterns { "Pattern" };
    std::optional<juce::Colour> mark;           // of the track that the pattern belongs to
    Button add { "New clip", Icon::plus }, copy { "Duplicate pattern", Icon::copy };
};
}
