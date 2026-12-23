#pragma once

#include "ui/controls/TabBar.h"
#include "ui/support/Pane.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The lower part of the window: one editor at a time behind a row of tabs. The editor of
    each tab is given with setEditor. */
class Dock final : public juce::Component
{
public:
    static constexpr int tabHeight = size::header, smallest = 160, usual = 350;

    Dock();

    std::function<void()> onStateChanged;           // opened, closed, maximised or another tab

    void setEditor (Editor, std::unique_ptr<Pane>);
    void setLabel (Editor e, juce::String label)    { tabs.setLabel ((int) e, std::move (label)); }
    void show (Editor);
    void setOpen (bool);
    void setMaximised (bool);
    void setPaneHasFocus (bool);

    Editor current() const                          { return (Editor) tabs.getSelected(); }
    Pane* currentPane() const                       { return isOpen ? editors[(std::size_t) tabs.getSelected()].get() : nullptr; }
    bool isOpenNow() const                          { return isOpen; }
    bool isMaximisedNow() const                     { return isOpen && isMaximised; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    TabBar tabs;
    Button maximise { "Maximise", Icon::maximize }, collapse { "Hide editor", Icon::panelBottom };
    std::array<std::unique_ptr<Pane>, 4> editors;
    bool isOpen = true, isMaximised = false;

    void update();
    juce::Rectangle<int> captionArea() const;
};
}
