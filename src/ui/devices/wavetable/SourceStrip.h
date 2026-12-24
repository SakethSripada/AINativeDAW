#pragma once

#include "ui/controls/Button.h"
#include "ui/devices/wavetable/Modulation.h"
#include "ui/modulation/SourceChip.h"

namespace daw::ui
{
/** The synth's own sources of modulation side by side, to be dragged onto the knobs that they should move. While one
    is dragged, every knob on the page that can take it has an outline. */
class SourceStrip final : public juce::Component
{
public:
    /** `page` holds the knobs and draws the outlines, see paintOver(). */
    SourceStrip (ModulationMap&, juce::Component& page);

    std::function<void (int source)> onChoose;
    SourceChip& chip (int source) const;

    /** Shows how many connections each source has. */
    void refresh();

    /** For the page's paintOverChildren. */
    void paintOver (juce::Graphics&) const;
    bool cancelDrag();

    /** All sources in two rows under a heading, or in one row that shows a third of them at a time: first envelopes and
        LFOs, then macros, then what comes from the player and from chance. */
    static constexpr int fullHeight = 58, smallHeight = 24;

    /** Of the small one, where a source is among those that show. */
    void showBankOf (int source);

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    static constexpr int headingHeight = 15;
    ModulationMap& map;
    juce::Component& page;
    std::vector<std::unique_ptr<SourceChip>> chips;
    Button more { "Other sources", Icon::chevronRight };
    int bank = 0;

    struct Dragged { int source = 0; juce::Point<int> at; juce::Component::SafePointer<ParameterKnob> over; };
    std::optional<Dragged> dragged;

    bool hasAll() const                             { return getHeight() >= fullHeight; }
    juce::Rectangle<int> group() const              { return getLocalBounds().withTrimmedTop (hasAll() ? headingHeight : 0); }
    void drag (int source, juce::Point<int> screenPosition);
    void drop();
    void placeRow (juce::Rectangle<int>, const std::vector<int>& sources);
    void outline (juce::Graphics&, const juce::Component& parent) const;
};
}
