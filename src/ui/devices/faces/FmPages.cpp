#include "FmPages.h"
#include "ui/devices/fm/AlgorithmDisplay.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
namespace fm = dsp::fm;

namespace
{
std::string idOf (int index, const char* name)      { return "op" + std::to_string (index + 1) + "." + name; }
std::string amountId (int to, int by)               { return to == by ? idOf (to, "feedback") : idOf (to, "from") + std::to_string (by + 1); }
bool isFixed (const ShownDevice& d, int index)      { return d.choice (idOf (index, "tuning")) == (int) fm::Tuning::fixed; }
}

OperatorPanel::OperatorPanel (ShownDevice& d, int i)
    : PrefixedPage (d, "op" + std::to_string (i + 1) + "."), index (i), tint (AlgorithmDisplay::colorOf (i)), wave (d, i, tint), envelope (d, prefix, tint)
{
    addAndMakeVisible (wave);
    addAndMakeVisible (envelope);
    addSwitch (id ("on"), "On");
    auto& button = dynamic_cast<ParameterSwitch&> (control (id ("on")));
    button.setOnColor (tint);
    button.setSaysState();
    addChoice (id ("wave"));
    addChoice (id ("tuning"));
    for (auto [name, label] : { std::pair { "ratio", "Ratio" }, std::pair { "hertz", "Frequency" }, std::pair { "detune", "Detune" }, std::pair { "level", "Level" },
                                std::pair { "output", "Heard" }, std::pair { "feedback", "Feedback" }, std::pair { "velocity", "Velocity" }, std::pair { "attack", "Attack" },
                                std::pair { "decay", "Decay" }, std::pair { "break", "Break" }, std::pair { "slope", "Slope" }, std::pair { "sustain", "Sustain" }, std::pair { "release", "Release" } }) addKnob (name, label);
    showPitch();
}

void OperatorPanel::refresh()
{
    ControlGroup::refresh();
    for (auto* display : std::initializer_list<DeviceDisplay*> { &wave, &envelope }) if (display->isVisible()) display->refresh();
    showPitch();
}

/** One knob for the pitch: beside the note's, or fixed. */
void OperatorPanel::showPitch()
{
    const bool fixed = isFixed (device, index);
    control (id ("ratio")).setVisible (! fixed);
    control (id ("hertz")).setVisible (fixed);
}

void OperatorPanel::placeKnobRow (juce::Rectangle<int> row, Knob::Size size, std::initializer_list<const char*> names)
{
    const int step = row.getWidth(), count = (int) names.size();
    int i = 0;
    for (auto* name : names)
    {
        knob (id (name)).setFaceSize (size);
        place (id (name), juce::Rectangle<int>::leftTopRightBottom (row.getX() + i * step / count, row.getY(), row.getX() + (i + 1) * step / count, row.getY() + ParameterKnob::heightFor (size)));
        ++i;
    }
}

void OperatorPanel::resized()
{
    auto area = getLocalBounds();
    const bool isLarge = area.getHeight() > 300;
    auto top = area.removeFromTop (size::controlHeight).withTrimmedLeft (86);
    place (id ("on"), top.removeFromLeft (36));
    top.removeFromLeft (size::gap);
    place (id ("tuning"), top.removeFromRight (78));
    top.removeFromRight (size::gap);
    place (id ("wave"), top);
    area.removeFromTop (8);

    const auto knobs = isLarge ? Knob::Size::medium : Knob::Size::normal;
    const int height = ParameterKnob::heightFor (knobs);
    placeKnobRow (area.removeFromBottom (height), knobs, { "attack", "decay", "break", "slope", "sustain", "release" });
    area.removeFromBottom (isLarge ? 8 : 4);
    if (isLarge)
    {
        envelope.setBounds (area.removeFromBottom ((area.getHeight() - ParameterKnob::heightFor (Knob::Size::large) - 24) * 55 / 100));
        area.removeFromBottom (12);
        auto row = area.removeFromBottom (ParameterKnob::heightFor (Knob::Size::large));
        placeKnobRow (row.removeFromLeft (row.getWidth() * 2 / 5), Knob::Size::large, { "ratio", "level" });
        placeKnobRow (row.withTrimmedTop (ParameterKnob::nameLine (Knob::Size::large) - ParameterKnob::nameLine (knobs)), knobs, { "output", "feedback", "detune", "velocity" });
        area.removeFromBottom (12);
        wave.setBounds (area);
    }
    else
    {
        placeKnobRow (area.removeFromBottom (height), knobs, { "ratio", "level", "output", "feedback", "detune", "velocity" });
        area.removeFromBottom (6);
        wave.setBounds (area.removeFromLeft (area.getWidth() * 36 / 100));
        area.removeFromLeft (6);
        envelope.setBounds (area);
    }

    auto& hertz = knob (id ("hertz"));
    auto& ratio = knob (id ("ratio"));
    hertz.setFaceSize (isLarge ? Knob::Size::large : knobs);
    hertz.setBounds (ratio.getBounds());
}

void OperatorPanel::paint (juce::Graphics& g)
{
    ControlGroup::paint (g);
    drawDot (g, { 6.0f, (float) size::controlHeight * 0.5f }, 11.0f, tint);
    g.setColour (color::text);
    drawText (g, "Operator " + juce::String (index + 1), TextStyle::strong, { 16, 0, 70, size::controlHeight });
}

//==============================================================================
std::unique_ptr<OperatorTable> OperatorTable::ofTones (ShownDevice& d)
{
    return std::make_unique<OperatorTable> (d, Drawing::wave, std::vector<Row> { { "on", "On" }, { "wave", "Wave" }, { "tuning", "Pitch" }, { "ratio", "Ratio" }, { "hertz", "Fixed frequency" },
        { "detune", "Detune" }, { "offset", "Offset" }, { "level", "Level" }, { "output", "Heard" }, { "pan", "Pan" }, { "route", "Goes to" }, { "phase", "Phase" }, { "randomPhase", "Random phase" } });
}

std::unique_ptr<OperatorTable> OperatorTable::ofEnvelopes (ShownDevice& d)
{
    return std::make_unique<OperatorTable> (d, Drawing::envelope, std::vector<Row> { { "start", "Start level" }, { "delay", "Delay" }, { "attack", "Attack" }, { "hold", "Hold" }, { "decay", "Decay" },
        { "break", "Break level" }, { "slope", "Slope" }, { "sustain", "Sustain" }, { "release", "Release" }, { "attackCurve", "Attack curve" }, { "decayCurve", "Decay curve" }, { "loop", "Loop" } });
}

std::unique_ptr<OperatorTable> OperatorTable::ofKeys (ShownDevice& d)
{
    return std::make_unique<OperatorTable> (d, Drawing::keys, std::vector<Row> { { "keyCenter", "Center" }, { "keyBelow", "Octave below" }, { "keyAbove", "Octave above" },
        { "keyTimes", "Faster up high" }, { "velocity", "Velocity" } });
}

OperatorTable::OperatorTable (ShownDevice& d, Drawing kind, std::vector<Row> r) : ControlGroup (d), rows (std::move (r))
{
    for (int i = 0; i < fm::numOperators; ++i)
    {
        const auto tint = AlgorithmDisplay::colorOf (i);
        const auto prefix = idOf (i, "");
        if (kind == Drawing::wave)          drawings.push_back (std::make_unique<OperatorWave> (device, i, tint));
        else if (kind == Drawing::envelope) drawings.push_back (std::make_unique<OperatorEnvelope> (device, prefix, tint));
        else                                drawings.push_back (std::make_unique<KeyScaling> (device, prefix, tint));
        addAndMakeVisible (*drawings.back());

        for (auto& row : rows)
        {
            const auto id = idOf (i, row.name);
            const auto& choices = device.info (device.indexOf (id)).choices;
            if (choices.empty())
            {
                addSlider (id, "");
                dynamic_cast<ParameterSlider&> (control (id)).setTint (tint);
            }
            else if (choices.size() == 2 && choices[1] == "On")
            {
                addSwitch (id, "On");
                auto& button = dynamic_cast<ParameterSwitch&> (control (id));
                button.setOnColor (tint);
                button.setSaysState();
            }
            else addChoice (id);
        }
    }
}

juce::Rectangle<int> OperatorTable::columnOf (int index) const
{
    const int width = getWidth() - labelWidth, from = labelWidth + index * width / fm::numOperators;
    return { from, 0, labelWidth + (index + 1) * width / fm::numOperators - from, getHeight() };
}

void OperatorTable::refresh()
{
    ControlGroup::refresh();
    for (auto& d : drawings) d->refresh();
    for (int i = 0; i < fm::numOperators; ++i)
        for (auto& row : rows)
        {
            const std::string_view name (row.name);
            const bool fixed = isFixed (device, i), isHeard = device.value (idOf (i, "output")) > 0.0f;
            const bool applies = name == "ratio" ? ! fixed : name == "hertz" ? fixed : name == "pan" || name == "route" ? isHeard : true;
            setUsed (idOf (i, row.name), name == "on" || (device.isOn (idOf (i, "on")) && applies));
        }
}

void OperatorTable::resized()
{
    for (int i = 0; i < fm::numOperators; ++i)
    {
        const auto column = columnOf (i).withTrimmedRight (4);
        drawings[(std::size_t) i]->setBounds (column.withY (headerHeight).withBottom (rowsTop() - 6));
        for (std::size_t r = 0; r < rows.size(); ++r) place (idOf (i, rows[r].name), { column.getX(), rowsTop() + (int) r * rowHeight, column.getWidth(), rowHeight - 2 });
    }
}

void OperatorTable::paint (juce::Graphics& g)
{
    for (int i = 0; i < fm::numOperators; ++i)
    {
        const auto head = columnOf (i).withHeight (headerHeight);
        drawDot (g, { (float) head.getX() + 7.0f, (float) head.getCentreY() - 1.0f }, 9.0f, AlgorithmDisplay::colorOf (i));
        g.setColour (device.isOn (idOf (i, "on")) ? color::text : color::text3);
        drawText (g, "Operator " + juce::String (i + 1), TextStyle::smallStrong, head.withTrimmedLeft (16).withTrimmedBottom (2));
    }

    for (std::size_t r = 0; r < rows.size(); ++r)
    {
        const juce::Rectangle<int> row (0, rowsTop() + (int) r * rowHeight, getWidth(), rowHeight);
        g.setColour (juce::Colours::black.withAlpha (0.13f));
        if (r % 2 == 1) g.fillRect (row.translated (0, -1));
        g.setColour (color::text2);
        drawText (g, rows[r].label, TextStyle::small, row.withWidth (labelWidth - 4).withTrimmedLeft (4).withTrimmedBottom (2));
    }
}

//==============================================================================
MatrixPage::MatrixPage (ShownDevice& d) : ControlGroup (d)
{
    for (int to = 0; to < fm::numOperators; ++to)
        for (int by = 0; by < fm::numOperators; ++by)
        {
            const auto id = amountId (to, by);
            addSlider (id, "");
            dynamic_cast<ParameterSlider&> (control (id)).setTint (AlgorithmDisplay::colorOf (by));
        }
    addKnobs ({ { "brightness", "Brightness" }, { "times", "Times" }, { "unison", "Unison" }, { "unisonDetune", "Detune" }, { "unisonBlend", "Blend" }, { "unisonSpread", "Spread" } });
}

juce::Rectangle<int> MatrixPage::cellOf (int to, int by) const
{
    const int width = getWidth() - labelWidth - 150, height = getHeight() - headerHeight;
    const auto at = [] (int length, int i) { return i * length / fm::numOperators; };
    return juce::Rectangle<int>::leftTopRightBottom (labelWidth + at (width, by), headerHeight + at (height, to), labelWidth + at (width, by + 1) - 3, headerHeight + at (height, to + 1) - 3);
}

void MatrixPage::refresh()
{
    ControlGroup::refresh();
    for (int to = 0; to < fm::numOperators; ++to)
        for (int by = 0; by < fm::numOperators; ++by) setUsed (amountId (to, by), device.isOn (idOf (to, "on")) && device.isOn (idOf (by, "on")));
    for (auto* id : { "unisonDetune", "unisonBlend", "unisonSpread" }) setUsed (id, device.value ("unison") > 1.5f);
}

void MatrixPage::resized()
{
    for (int to = 0; to < fm::numOperators; ++to)
        for (int by = 0; by < fm::numOperators; ++by) place (amountId (to, by), cellOf (to, by));

    auto right = getLocalBounds().removeFromRight (136);
    const int each = right.getHeight() / 3;
    for (auto ids : { std::array { "brightness", "times" }, std::array { "unison", "unisonDetune" }, std::array { "unisonBlend", "unisonSpread" } })
    {
        auto row = right.removeFromTop (each).withSizeKeepingCentre (right.getWidth(), ParameterKnob::heightFor (Knob::Size::large));
        for (auto* id : ids)
        {
            knob (id).setFaceSize (Knob::Size::large);
            place (id, row.removeFromLeft (68));
        }
    }
}

void MatrixPage::paint (juce::Graphics& g)
{
    g.setColour (device.look().heading());
    drawText (g, "Is modulated by", TextStyle::smallStrong, { labelWidth, 0, 200, 16 });

    for (int i = 0; i < fm::numOperators; ++i)
    {
        const auto tint = AlgorithmDisplay::colorOf (i);
        const auto head = cellOf (0, i).withY (18).withHeight (18), side = cellOf (i, 0).withX (0).withWidth (labelWidth - 8);
        const bool on = device.isOn (idOf (i, "on"));
        drawDot (g, { (float) head.getX() + 7.0f, (float) head.getCentreY() }, 9.0f, tint);
        drawDot (g, { 8.0f, (float) side.getCentreY() }, 9.0f, tint);
        g.setColour (on ? color::text : color::text3);
        drawText (g, juce::String (i + 1), TextStyle::strong, head.withTrimmedLeft (17));
        drawText (g, "Operator " + juce::String (i + 1), TextStyle::small, side.withTrimmedLeft (18));

        // The diagonal is feedback.
        g.setColour (tint.withAlpha (0.55f));
        g.drawRoundedRectangle (cellOf (i, i).toFloat().expanded (1.0f), size::radiusItem + 1.0f, 1.0f);
    }
}

//==============================================================================
ConnectionsPage::ConnectionsPage (ShownDevice& d, ModulationMap& m) : ControlGroup (d), map (m), list (d, m)
{
    addAndMakeVisible (list);
    for (int i = 0; i < dsp::polysynth::numModSlots; ++i) addSlider (ModulationMap::scaleId (i), std::to_string (i + 1).c_str());
}

void ConnectionsPage::refresh()
{
    ControlGroup::refresh();
    list.refresh();
    for (int i = 0; i < dsp::polysynth::numModSlots; ++i) setUsed (ModulationMap::scaleId (i), std::ranges::any_of (map.list(), [i] (auto& used) { return used.slot == i; }));
}

void ConnectionsPage::resized()
{
    clearHeadings();
    auto area = getLocalBounds();
    constexpr int perRow = 8, numRows = dsp::polysynth::numModSlots / perRow, rowHeight = 21;
    auto amounts = area.removeFromBottom (numRows * rowHeight + headingHeight + 4);
    area.removeFromBottom (8);
    addHeading ("Amount of each connection, by its number", amounts.removeFromTop (headingHeight));
    amounts.removeFromTop (4);
    for (int r = 0; r < numRows; ++r)
    {
        std::vector<std::string> ids;
        for (int i = 0; i < perRow; ++i) ids.push_back (ModulationMap::scaleId (r * perRow + i));
        shareRow (amounts.removeFromTop (rowHeight).withTrimmedBottom (3), ids);
    }

    addHeading ("Connections", area.removeFromTop (headingHeight));
    list.setBounds (area.withTrimmedTop (4));
}
}
