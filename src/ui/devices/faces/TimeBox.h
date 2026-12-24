#pragma once

#include "ui/devices/ParameterControls.h"

namespace daw::ui
{
/** One value that matters most, written large in a dark field: a note length or a time. It is dragged, turned with the
    wheel or typed like any other, and arrows at its sides take it a step further. Below it stands what it comes to. */
class TimeBox final : public ParameterControl
{
public:
    TimeBox (ShownDevice&, std::string_view id, juce::String label);

    void refresh() override;
    void setBelow (const juce::String& text);
    void setLabel (const juce::String& text);
    /** How many choices an arrow goes on, such as past the dotted and the triplet length to the next even one. */
    void setArrowStep (int s)                               { arrowStep = s; }
    void resized() override                                 { field.setBounds (getLocalBounds()); }
    void enablementChanged() override                       { field.setEnabled (isEnabled()); }
    std::optional<AutomationKey> modulationKey() const override     { return keyIfMovable(); }

private:
    class Field final : public ValueControl
    {
    public:
        Field (ValueSpec, juce::Colour);

        juce::String label, below;
        std::function<void (int direction)> onArrow;

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;

    private:
        const juce::Colour lit;
        bool isOnArrow = false;

        bool isLarge() const                                { return getHeight() > 60; }
        int arrowAt (int x) const                           { return ! isLarge() ? 0 : x < 26 ? -1 : x >= getWidth() - 26 ? 1 : 0; }
        juce::Rectangle<int> editorBounds() const override  { return getLocalBounds().withSizeKeepingCentre (getWidth() - 20, 24); }
    };

    Field field;
    int arrowStep = 1;
};
}
