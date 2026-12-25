#pragma once

#include "ui/library/DropGuide.h"
#include "ui/support/Pane.h"
#include "ui/support/WindowServices.h"

namespace daw::ui
{
/** What the content of every window with views has: things can be dragged about in it and dropped
    from outside, questions and tooltips appear in it, and the pane that is clicked gets the keyboard. */
class WindowRoot : public juce::Component, public WindowServices, public juce::DragAndDropContainer, public juce::DragAndDropTarget, public juce::FileDragAndDropTarget
{
public:
    WindowRoot();
    ~WindowRoot() override;

    void startDrag (const juce::var&, juce::Component& from, const juce::ScaledImage&) override;
    bool isCarrying() const override                                    { return isDragAndDropActive(); }
    void prompt (std::unique_ptr<juce::Component>, juce::Rectangle<int> screenArea) override;

    // The views in the window say what they do with things from the library, and with files.
    bool isInterestedInDragSource (const SourceDetails& d) override     { return DraggedItems::in (d.description) != nullptr; }
    void itemDragMove (const SourceDetails& d) override                 { dropGuide.move (d.localPosition, *DraggedItems::in (d.description)); }
    void itemDragExit (const SourceDetails&) override                   { dropGuide.end(); }
    void itemDropped (const SourceDetails&) override;
    bool shouldDrawDragImageWhenOver() override                         { return true; }
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override               { dropGuide.end(); }
    void filesDropped (const juce::StringArray&, int x, int y) override;
    const DropGuide& guide() const                                      { return dropGuide; }

protected:
    /** A click landed somewhere in a pane. */
    virtual void paneClicked (Pane&) = 0;
    /** Something from the library has found its place. */
    virtual void placed (const LibraryItems&) {}
    /** What to do with a folder, if anything. */
    virtual std::function<void (juce::File)> folderReceiver()           { return {}; }

    /** Opens a project that is dropped on the window, if there is a place for that. */
    virtual std::function<void (juce::File)> projectReceiver()          { return {}; }

    /** To be called by whoever lays out the window, after its last child was added. */
    void coverWithGuide()                                               { dropGuide.setBounds (getLocalBounds()); }

    DropGuide dropGuide;

private:
    /** Wherever in the pane the click lands. */
    struct FocusWatcher final : public juce::MouseListener
    {
        explicit FocusWatcher (WindowRoot& r) : root (r) {}
        void mouseDown (const juce::MouseEvent&) override;
        WindowRoot& root;
    } focusWatcher { *this };

    juce::TooltipWindow tooltips { this, 500 };
};
}
