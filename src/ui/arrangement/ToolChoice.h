#pragma once

#include "ui/controls/Button.h"
#include "ui/support/Actions.h"
#include "ui/support/Workspace.h"
#include <functional>
#include <tuple>

namespace daw::ui
{
/** The tools of the timeline side by side, each with the key that takes it. */
class ToolChoice final : public juce::Component, public ToolItem
{
public:
    ToolChoice()
    {
        setTitle ("Tool");
        for (auto* b : { &pointer, &draw, &slice }) addAndMakeVisible (b);
        for (auto [button, action, tool] : { std::tuple (&pointer, Action::pointerTool, Tool::pointer), std::tuple (&draw, Action::drawTool, Tool::draw), std::tuple (&slice, Action::sliceTool, Tool::slice) })
        {
            button->setTooltip (tooltipFor (action));
            button->onClick = [this, chosen = tool] { if (onChange) onChange (chosen); };
        }
        setSelected (Tool::pointer);
    }

    std::function<void (Tool)> onChange;

    void setSelected (Tool t)
    {
        pointer.setToggleState (t == Tool::pointer, juce::dontSendNotification);
        draw.setToggleState (t == Tool::draw, juce::dontSendNotification);
        slice.setToggleState (t == Tool::slice, juce::dontSendNotification);
    }

    int idealWidth() const override             { return pointer.idealWidth() + draw.idealWidth() + slice.idealWidth() + 6; }
    void addTo (juce::PopupMenu& menu) override { for (auto* b : { &pointer, &draw, &slice }) b->addTo (menu); }
    void paint (juce::Graphics& g) override     { drawSunk (g, getLocalBounds().toFloat(), size::radiusControl); }

    void resized() override
    {
        auto area = getLocalBounds().reduced (2);
        for (auto* b : { &pointer, &draw, &slice })
        {
            b->setBounds (area.removeFromLeft (b->idealWidth()));
            area.removeFromLeft (1);
        }
    }

private:
    Button pointer { "Pointer", Icon::pointer, shortcutText (Action::pointerTool), Button::Face::cell }, draw { "Draw", Icon::pencil, shortcutText (Action::drawTool), Button::Face::cell },
           slice { "Slice", Icon::scissors, shortcutText (Action::sliceTool), Button::Face::cell };
};
}
