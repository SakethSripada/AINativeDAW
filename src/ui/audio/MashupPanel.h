#pragma once

#include "commands/MashupCommands.h"
#include "ui/controls/Choice.h"
#include "ui/support/FileDialog.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Chooses songs and loops to put together, and shows what each would have to change before anything is done. */
class MashupPanel final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit MashupPanel (Workspace&, std::vector<juce::File> files = {});

    static constexpr int idealWidth = 600, idealHeight = 360;
    std::function<void()> onClose;

    void add (const juce::File&);
    void remove (int row);

    /** The rows as they read: name, what was found, and what would change. */
    struct Row { juce::File file; std::optional<commands::MashupSource> source; juce::String problem, found, change; };
    const std::vector<Row>& rows() const        { return list; }
    const juce::String& result() const          { return summary; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override    { return std::any_of (files.begin(), files.end(), [] (auto& f) { return audiofiles::canOpen (f); }); }
    void filesDropped (const juce::StringArray& paths, int, int) override       { for (auto& p : paths) if (audiofiles::canOpen (p)) add (juce::File (p)); }

    // For tests.
    Button& makeButton()                        { return make; }
    Segmented& orderChoice()                    { return order; }

private:
    Workspace& workspace;
    std::vector<Row> list;
    juce::String summary;
    Button addFile { "Add a song or loop", Icon::plus, "Add song...", Button::Face::solid }, make { "Put them on tracks", Icon::none, "Put them on tracks", Button::Face::solid };
    Segmented order { "Order", { { Icon::none, "Together", "All start on the same bar" }, { Icon::none, "One after another", "Each hands over to the next" } } };
    Dropdown over { "Handover" };
    FileDialog fileDialog;

    static constexpr int rowHeight = 44, top = 34;

    void update();
    void chooseFiles();
    void run();
    juce::Rectangle<int> rowArea (int row) const        { return { size::inset, top + row * rowHeight, getWidth() - 2 * size::inset, rowHeight - 4 }; }
    void timerCallback() override                       { update(); }
};

/** Opens it in a window of its own. */
void showMashup (Workspace&, juce::Component& owner, std::vector<juce::File> files = {});
}
