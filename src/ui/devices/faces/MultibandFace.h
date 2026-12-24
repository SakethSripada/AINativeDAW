#pragma once

#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/MultibandGraph.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The settings of one band as knobs. In the chain only a row of the main ones. */
class MultibandPanel final : public ControlGroup
{
public:
    MultibandPanel (ShownDevice&, int band, bool isRow);

    void refresh() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    const int band;
    const bool isRow;
    juce::Colour knobColor() const override             { return MultibandGraph::colorOf (band); }
    std::string idOf (std::string_view parameter) const { return MultibandGraph::idOf (band, parameter); }
};

/** The bands over the spectrum, with the chosen one below. The full page has all bands side by side as a table. */
class MultibandFace final : public DeviceFace
{
public:
    explicit MultibandFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 880, 560 }; }
    int dockedWidth() const override                    { return 620; }
    bool isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const override;
    void refresh() override;
    void paint (juce::Graphics&) override;

private:
    MultibandGraph graph { device };
    SidechainChoice sidechain { device };
    std::unique_ptr<MultibandPanel> panel;
    int shownBand = -1;
    Page shownPage = Page::docked;

    static constexpr int nameWidth = 64, tableTop = 112, rowStep = 22;

    juce::Rectangle<int> columnOf (int band) const;     // of the table
    void showPanel (Page);
    void layOut (Page, juce::Point<int>) override;
    void layOutTable();
};
}
