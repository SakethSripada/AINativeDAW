#pragma once

#include "ui/support/Automation.h"
#include "ui/theme/Theme.h"

namespace daw::ui
{
/** A control on screen whose value modulators can move. */
class ModulationTarget
{
public:
    virtual ~ModulationTarget() = default;

    /** Nothing if this value can't be moved. */
    virtual std::optional<AutomationKey> modulationKey() const = 0;
};

/** A target that can be reached with the pointer, with the part of it that shows, relative to the root. */
struct ShownTarget
{
    juce::Component* component = nullptr;
    AutomationKey key;
    juce::Rectangle<int> area;
};

/** Every target inside a component that can be seen just now. */
std::vector<ShownTarget> targetsIn (juce::Component& root);

/** Lies over the devices while a source is dragged: outlines what it can move, and says what would happen. */
class RouteOverlay final : public juce::Component
{
public:
    RouteOverlay()                          { setInterceptsMouseClicks (false, false); }

    /** The pointer in the parent's coordinates, and what a target would be told. */
    void show (std::vector<ShownTarget>, juce::Point<int> pointer, const juce::String& source, juce::Colour, const std::function<juce::String (const AutomationKey&)>& describe);
    void finish()                           { targets.clear(); setVisible (false); }

    /** What the source would move if it was dropped now. */
    std::optional<AutomationKey> target() const;

    void paint (juce::Graphics&) override;

private:
    std::vector<ShownTarget> targets;
    int over = -1;
    juce::Colour tint;
    juce::String text;
    juce::Rectangle<int> label;
};
}
