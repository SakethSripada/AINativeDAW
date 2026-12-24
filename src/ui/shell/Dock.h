#pragma once

#include "ui/controls/TabStrip.h"
#include "ui/support/Pane.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
enum class Editor { steps, notes, mixer, devices };

/** The lower part of the window: one editor at a time behind a row of tabs. The editor of
    each tab is given with setEditor. */
class Dock final : public juce::Component
{
public:
    static constexpr int tabHeight = size::header, smallest = 160, usual = 356;

    Dock();

    std::function<void()> onStateChanged;           // opened, closed, maximized or another tab

    void setEditor (Editor, std::unique_ptr<Pane>);
    void setLabel (Editor e, juce::String label)    { tabs.setLabel ((int) e, std::move (label)); }
    void show (Editor);
    void setOpen (bool);
    void setMaximized (bool);
    void setPaneHasFocus (bool);

    Editor current() const                          { return (Editor) tabs.getSelected(); }
    Pane* currentPane() const                       { return isOpen ? editors[(std::size_t) tabs.getSelected()].get() : nullptr; }
    bool isOpenNow() const                          { return isOpen; }
    bool isMaximizedNow() const                     { return isOpen && isMaximized; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    TabStrip tabs;
    Button maximize { "Maximize", Icon::maximize }, collapse { "Hide editor", Icon::panelBottom };
    std::array<std::unique_ptr<Pane>, 4> editors;
    bool isOpen = true, isMaximized = false;

    void update();
    juce::Rectangle<int> captionArea() const;
};
}
