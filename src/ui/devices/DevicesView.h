#pragma once

#include "ui/library/LibraryItem.h"
#include "ui/controls/EmptyState.h"
#include "ui/devices/DevicePanel.h"
#include "ui/modulation/ModulationPane.h"
#include "ui/support/Pane.h"
#include "ui/support/timeline/Timeline.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
/** The devices of the current track side by side, in the order that sound passes them. In front of them stands
    what the sound is and what moves it, and stays there while the chain is scrolled. */
class DevicesView final : public Pane, public DropReceiver, private Workspace::Listener, private Selection::Listener, private FrameClock::Client
{
public:
    explicit DevicesView (Workspace&);
    ~DevicesView() override;

    DevicePanel* panel (int device) const;
    ModulationPane& modulation()            { return pane; }

    std::optional<Caption> caption() const override;
    bool canPerform (Action) const override;
    void performAction (Action) override;
    void reveal (const Destination& d) override     { showDevice (d.device); }
    bool stepBack() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    std::optional<Drop> dropAt (juce::Point<int>, const LibraryItems&) override;

private:
    /** Holds the panels and draws where a dragged one would go. */
    struct Chain final : public juce::Component
    {
        int insertion = -1;                 // x of the mark, or -1
        juce::Rectangle<int> add;           // the place of the button at the end
        void paint (juce::Graphics& g) override
        {
            drawSunk (g, add.toFloat(), size::radiusSheet, color::canvas);
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            drawSheetCorners (g, add, color::recess);          // over the button's own face
            if (insertion >= 0) drawPill (g, juce::Rectangle<int> (insertion - 1, 0, 2, getHeight()).toFloat(), color::select);
        }
    };

    /** Says when it was scrolled, so that what stands in front follows up and down. */
    struct Scroller final : public juce::Viewport
    {
        std::function<void()> onScroll;
        void visibleAreaChanged (const juce::Rectangle<int>&) override      { if (onScroll) onScroll(); }
    };

    static constexpr int padding = size::gutter, between = size::relatedGap, addWidth = 34;

    Workspace& workspace;
    int shownTrack = 0;
    Chain chain;
    Scroller viewport;
    ModulationPane pane;
    Button add { "Add a device", Icon::plus, {}, Button::Face::ghost };
    EmptyState empty;
    std::vector<std::unique_ptr<DevicePanel>> panels;
    int dragged = 0, dropIndex = -1;
    juce::Point<int> heldAt;                // on the screen, while a device is dragged
    juce::Point<double> toScroll;           // less than a pixel, left over from the last frame
    motion::Steps steps;
    double latency = 0.0;

    void sceneChanged (int parts) override;
    void selectionChanged() override;
    void frame (double seconds) override;
    void update();
    void placePane();
    void showDevice (int device);
    void bringIntoView (juce::Rectangle<int> areaOfChain);
    const juce::Component* controlFor (const AutomationKey&);
    void drag (int device, juce::Point<int> screenPosition);
    void drop (juce::ModifierKeys);
    void scrollAtEdge (double seconds);
    int insertionAt (int x) const;          // in the chain
    int insertionX (int index) const;
    void setInsertion (int index);
    void pick();
};
}
