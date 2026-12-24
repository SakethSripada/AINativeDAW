#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/support/Motion.h"
#include "ui/theme/DeviceSurface.h"
#include <algorithm>

namespace daw::ui
{
/** Where a face shows: in the chain, or on one of the two pages of the device's window. */
enum class Page { docked, simple, full };

/** A device with a face of its own. It makes each control and display once, and says for each page where they go;
    what a page doesn't mention isn't on it. The frame around it draws the plate, the header and the footer.

    All places are given in the coordinates of the whole frame, from its upper left corner, as in the drawings that
    a face is built from. The frame has the output and the mix in its footer, so the pages of the window leave them out. */
class DeviceFace : public DeviceView, public Ground
{
public:
    explicit DeviceFace (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d)) {}

    /** The whole window at 100 %, with header and footer. */
    virtual juce::Point<int> windowSize() const = 0;
    virtual int dockedWidth() const = 0;
    int idealWidth() const final                        { return dockedWidth(); }

    Page page() const                                   { return current; }
    /** Controls that are on both pages travel to their new place. */
    void setPage (Page, bool shouldGlide = false);

    /** The full page of a device with very many settings has parts that take turns. */
    virtual int numParts() const                        { return 1; }
    virtual void showPart (int)                         {}
    /** Set by a window, for a face where something on one page leads to the other. */
    std::function<void (Page)> onPage;

    /** Whether a setting can be reached on the simple page, which has `shown` on it now. A device with bands shows the
        settings of one, and those of the others are as near. */
    virtual bool isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const     { return std::ranges::count (shown, id) > 0; }

    void refresh() override;
    void resized() final;
    void paint (juce::Graphics&) override;
    juce::Colour colorAt (int y) const override         { return colorBehind (*this, y); }
    juce::Colour colorUnder (juce::Point<int>) const override;

    static constexpr int edge = 12, contentTop = 48, dockedTop = 30, windowTop = 36;

protected:
    /** `size` is that of the frame: the one asked for, or in the chain sometimes higher. */
    virtual void layOut (Page, juce::Point<int> size) = 0;

    // For layOut:

    void put (std::string_view id, juce::Rectangle<int> area)       { putComponent (control (id), area); }
    void putComponent (juce::Component&, juce::Rectangle<int> area);

    /** Knobs side by side with the same space for each, their names on one line whatever their size. `row` says where
        they go across, and its y where the middle of the names is. */
    void putKnobs (juce::Rectangle<int> row, Knob::Size, std::initializer_list<std::string_view>);
    void putKnob (std::string_view id, int centerX, int nameLine, Knob::Size, int width = 90);

    /** A main picture and a second one that has a shape of its own, such as a meter or a curve. They stand side by side,
        the second at the right with its width, until the area is so high that this would stretch it. Then it lies above
        the main one with its height, and that gets the rest. Returns where the second one is. */
    juce::Rectangle<int> putPair (juce::Component& main, juce::Component& second, juce::Rectangle<int> area, juce::Point<int> sizeOfSecond);

    /** A darker field that holds what belongs together. */
    void putGroup (juce::Rectangle<int> area, const char* title);

private:
    static constexpr float darkness = 0.16f;            // of a group
    struct Group { juce::Rectangle<int> area; const char* title; };
    struct Move { juce::Component::SafePointer<juce::Component> what; juce::Rectangle<int> from, to; bool isNew = false; };

    Page current = Page::docked;
    std::vector<Group> groups;
    std::vector<std::pair<juce::Component*, juce::Rectangle<int>>> placed;     // while layOut runs
    std::vector<Move> moves;
    motion::Glide way { 1.0 };
    motion::Steps steps;

    int top() const                                     { return current == Page::docked ? dockedTop : windowTop; }
    void arrange (bool shouldGlide);
    void moveOn();
};
}
