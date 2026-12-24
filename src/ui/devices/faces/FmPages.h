#pragma once

#include "ui/devices/fm/OperatorDisplays.h"
#include "ui/devices/wavetable/Modulation.h"
#include "ui/devices/wavetable/WavetablePages.h"

/** The settings of the FM synth: of one operator, of all of them side by side, and of what they have in common. */
namespace daw::ui
{
/** The operator that is chosen in the picture, with what matters most. */
class OperatorPanel final : public PrefixedPage
{
public:
    OperatorPanel (ShownDevice&, int index);
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    const int index;
    const juce::Colour tint;
    OperatorWave wave;
    OperatorEnvelope envelope;

    juce::Colour knobColor() const override         { return tint; }
    void placeKnobRow (juce::Rectangle<int> row, Knob::Size, std::initializer_list<const char*> names);
    void showPitch();
};

/** Some settings of all operators: a column for each operator and a row for each setting. Above may stand a drawing
    of each. */
class OperatorTable final : public ControlGroup
{
public:
    enum class Drawing { wave, envelope, keys };
    struct Row { const char* name; const char* label; };

    OperatorTable (ShownDevice&, Drawing, std::vector<Row>);
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

    static std::unique_ptr<OperatorTable> ofTones (ShownDevice&);
    static std::unique_ptr<OperatorTable> ofEnvelopes (ShownDevice&);
    static std::unique_ptr<OperatorTable> ofKeys (ShownDevice&);

private:
    static constexpr int headerHeight = 20, labelWidth = 92, rowHeight = 20;
    const std::vector<Row> rows;
    std::vector<std::unique_ptr<DeviceDisplay>> drawings;

    juce::Rectangle<int> columnOf (int index) const;
    int rowsTop() const                             { return getHeight() - (int) rows.size() * rowHeight; }
};

/** How much every operator modulates every other, and on the diagonal itself. */
class MatrixPage final : public ControlGroup
{
public:
    explicit MatrixPage (ShownDevice&);
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

private:
    static constexpr int headerHeight = 40, labelWidth = 104;
    juce::Rectangle<int> cellOf (int to, int by) const;
};

/** What modulates what in the synth: a row for each connection, and the amount of each by its number, for automation. */
class ConnectionsPage final : public ControlGroup
{
public:
    ConnectionsPage (ShownDevice&, ModulationMap&);
    void refresh() override;
    void resized() override;

private:
    ModulationMap& map;
    ModulationList list;
};
}
