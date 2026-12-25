#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/theme/Theme.h"

namespace daw::app
{
/** A window beside the main one, such as the export options. Its owner deletes it when it
    closes. */
class ToolWindow final : public juce::DocumentWindow
{
public:
    /** The content has the size it wants. */
    ToolWindow (const juce::String& title, std::unique_ptr<juce::Component> content, juce::Component* owner, std::function<void()> closed)
        : DocumentWindow (title, ui::color::panel, DocumentWindow::closeButton), onClose (std::move (closed))
    {
        setUsingNativeTitleBar (true);              // first, or the room for a title bar of its own goes to the content
        setContentOwned (content.release(), true);
        centreAroundComponent (owner, getWidth(), getHeight());
        setVisible (true);
    }

    /** Later, because closing deletes this window. */
    void closeButtonPressed() override      { juce::MessageManager::callAsync ([window = SafePointer (this)] { if (window != nullptr) window->onClose(); }); }

    /** The system gives the keyboard to the window, where typing does nothing. */
    void focusGained (FocusChangeType) override
    {
        if (auto* content = getContentComponent(); content->getWantsKeyboardFocus()) content->grabKeyboardFocus();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key != juce::KeyPress (juce::KeyPress::escapeKey)) return DocumentWindow::keyPressed (key);
        closeButtonPressed();
        return true;
    }

private:
    std::function<void()> onClose;
};
}
