#include "WindowRoot.h"
#include "engine/ProjectFile.h"
#include "ui/library/Placing.h"

namespace daw::ui
{
WindowRoot::WindowRoot()
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    tooltips.setOpaque (false);         // its corners are round
    addAndMakeVisible (dropGuide);
    dropGuide.setAlwaysOnTop (true);
    addMouseListener (&focusWatcher, true);
}

WindowRoot::~WindowRoot()       { removeMouseListener (&focusWatcher); }

void WindowRoot::startDrag (const juce::var& what, juce::Component& from, const juce::ScaledImage& picture)     { startDragging (what, &from, picture, true); }

void WindowRoot::prompt (std::unique_ptr<juce::Component> content, juce::Rectangle<int> screenArea)
{
    juce::CallOutBox::launchAsynchronously (std::move (content), getLocalArea (nullptr, screenArea), this);
}

void WindowRoot::FocusWatcher::mouseDown (const juce::MouseEvent& e)
{
    if (dynamic_cast<juce::TextEditor*> (e.originalComponent) != nullptr) return;
    auto* pane = dynamic_cast<Pane*> (e.originalComponent);
    if (pane == nullptr) pane = e.originalComponent->findParentComponentOfClass<Pane>();
    if (pane != nullptr) root.paneClicked (*pane);
}

//==============================================================================
bool WindowRoot::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (files.size() == 1 && projectfile::isProject (files[0]) && projectReceiver()) return true;
    return std::any_of (files.begin(), files.end(), placing::isRecognized) || (folderReceiver() && std::any_of (files.begin(), files.end(), [] (auto& f) { return juce::File (f).isDirectory(); }));
}

void WindowRoot::itemDropped (const SourceDetails& d)
{
    const auto& items = *DraggedItems::in (d.description);
    if (dropGuide.drop (d.localPosition, items)) placed (items);
}

void WindowRoot::fileDragMove (const juce::StringArray& files, int x, int y)     { dropGuide.moveFiles ({ x, y }, files); }

void WindowRoot::filesDropped (const juce::StringArray& files, int x, int y)
{
    if (const auto open = projectReceiver(); open && files.size() == 1 && projectfile::isProject (files[0])) return open (files[0]);
    if (dropGuide.dropFiles ({ x, y }, files)) return;
    if (const auto receive = folderReceiver())
        for (auto& f : files) if (const juce::File folder (f); folder.isDirectory()) receive (folder);
}
}
