#include "WindowRoot.h"
#include "ui/browser/Placing.h"

namespace daw::ui
{
WindowRoot::WindowRoot()
{
    setOpaque (true);
    setWantsKeyboardFocus (true);
    tooltips.setOpaque (false);         // its corners are round
    addAndMakeVisible (dropGuide);
    dropGuide.setAlwaysOnTop (true);
    dropGuide.onHint = [this] (const juce::String& text) { hint (text, false); };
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
    return std::any_of (files.begin(), files.end(), placing::canPlace) || (folderReceiver() && std::any_of (files.begin(), files.end(), [] (auto& f) { return juce::File (f).isDirectory(); }));
}

void WindowRoot::fileDragMove (const juce::StringArray& files, int x, int y)
{
    if (const auto items = placing::itemsFrom (files); ! items.empty()) dropGuide.move ({ x, y }, items);
}

void WindowRoot::filesDropped (const juce::StringArray& files, int x, int y)
{
    if (const auto items = placing::itemsFrom (files); ! items.empty()) dropGuide.drop ({ x, y }, items);
    else if (const auto receive = folderReceiver())
        for (auto& f : files) if (const juce::File folder (f); folder.isDirectory()) receive (folder);
}
}
