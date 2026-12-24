#include "ArpFace.h"
#include "ui/devices/faces/ParameterTiles.h"
#include <cmath>

namespace daw::ui
{
using dsp::arp::Step;
using Kind = Step::Kind;

namespace
{
/** Which of five keys an order takes one after the other, from the lowest. Random ones have no order to show, so theirs is an example. */
constexpr std::array<std::array<int, 6>, 10> examples
{{
    { 0, 1, 2, 3, 4, 5 }, { 5, 4, 3, 2, 1, 0 }, { 0, 2, 4, 5, 3, 1 }, { 5, 3, 1, 0, 2, 4 }, { 1, 0, 3, 2, 5, 4 },
    { 0, 5, 1, 4, 2, 3 }, { 2, 3, 1, 4, 0, 5 }, { 3, 0, 4, 1, 5, 2 }, { 2, 5, 0, 4, 1, 3 }, { 2, 3, 2, 1, 2, 3 }
}};

void drawOrder (juce::Graphics& g, int order, juce::Point<float> center)
{
    for (std::size_t i = 0; i < 6; ++i)
        g.fillRoundedRectangle (juce::Rectangle<float> (4.6f, 2.6f).withCentre ({ center.x + ((float) i - 2.5f) * 5.6f, center.y + (2.5f - (float) examples[(std::size_t) order][i]) * 2.9f }), 1.0f);
}

/** The settings of a step in the order of the bars. */
std::array<double, 5> settingsOf (const Step& s)            { return { s.key + 1.0, (double) s.octave, s.velocity * 100.0, (double) s.times, s.chance * 100.0 }; }

ValueSpec whole (juce::String name, double low, double high, double initial, juce::String unit = {})
{
    ValueSpec spec;
    spec.name = std::move (name);
    spec.range = { low, high, 1.0 };
    spec.initial = initial;
    spec.print = [unit] (double v) { return juce::String (juce::roundToInt (v)) + unit; };
    return spec;
}
}

ArpStepRow::ArpStepRow (ShownDevice& d, ArpSteps& s)
    : device (d), steps (s), kinds ("What the step plays", { { Icon::none, "Next note", "Next note", {} }, { Icon::none, "Chord", "Chord", {} }, { Icon::none, "One key", "One key", {} }, { Icon::none, "Tie", "Tie", {} }, { Icon::none, "Rest", "Rest", {} } })
{
    addAndMakeVisible (kinds);
    kinds.setFillsWidth (true);
    kinds.setChosenFace (device.look().face());
    kinds.onChange = [this] (int kind) { steps.setChosen ([kind] (Step& step) { step.kind = (Kind) kind; }); };

    add (whole ("Key", 1, 16, 1), [] (Step& step, double v) { step.key = juce::roundToInt (v) - 1; });
    add (whole ("Octave", -3, 3, 0), [] (Step& step, double v) { step.octave = juce::roundToInt (v); });
    add (whole ("Velocity", 5, 127, 100, " %"), [] (Step& step, double v) { step.velocity = (float) v * 0.01f; });
    add (whole ("Strikes", 1, 8, 1), [] (Step& step, double v) { step.times = juce::roundToInt (v); });
    add (whole ("Chance", 1, 100, 100, " %"), [] (Step& step, double v) { step.chance = (float) v * 0.01f; });
}

void ArpStepRow::add (ValueSpec spec, void (*write) (Step&, double))
{
    auto bar = std::make_unique<SliderBar> (spec, spec.range.start < 0.0);
    bar->setTint (device.color());
    bar->onBegin = [this, name = spec.name] { device.begin ("Step " + name.toLowerCase()); };
    bar->onChange = [this, write] (double v) { steps.changeChosen ([=] (Step& step) { write (step, v); }); };
    bar->onEnd = [this] (bool shouldKeep) { device.end (shouldKeep); };
    addAndMakeVisible (*bar);
    bars.push_back (std::move (bar));
}

void ArpStepRow::refresh()
{
    if (steps.pattern().empty()) return;
    if (const int now = steps.chosen(); std::exchange (shown, now) != now) repaint();
    const auto& step = steps.pattern()[(std::size_t) shown];
    kinds.setSelected ((int) step.kind);

    const auto values = settingsOf (step);
    const bool isPlayed = step.kind != Kind::tie && step.kind != Kind::rest;
    for (std::size_t i = 0; i < bars.size(); ++i)
    {
        bars[i]->setValue (values[i]);
        bars[i]->setEnabled (i == 0 ? step.kind == Kind::key : isPlayed);
    }
}

void ArpStepRow::resized()
{
    auto area = getLocalBounds().withTrimmedLeft (64);
    kinds.setBounds (area.removeFromLeft (320).withSizeKeepingCentre (320, ParameterSegments::height));
    area.removeFromLeft (10);
    const int each = area.getWidth() / (int) bars.size();
    for (auto& b : bars) b->setBounds (area.removeFromLeft (each).withTrimmedRight (6).withSizeKeepingCentre (each - 6, ParameterSlider::height));
}

void ArpStepRow::paint (juce::Graphics& g)
{
    g.setColour (color::text);
    drawText (g, "Step " + juce::String (shown + 1), TextStyle::strong, getLocalBounds().withWidth (60));
}

//==============================================================================
ArpFace::ArpFace (std::unique_ptr<ShownDevice> d)
    : DeviceFace (std::move (d)), feel ("Feel", { { Icon::none, "Even", "Even", {} }, { Icon::none, "Dotted", "Dotted", {} }, { Icon::none, "Triplet", "Triplet", {} } })
{
    for (auto* c : std::initializer_list<juce::Component*> { &notes, &stepRow, &note, &freely, &feel, &orderMenu }) addAndMakeVisible (c);
    add (std::make_unique<ParameterTiles> (device, "order", 5, drawOrder));
    addChoice ("rate", "Rate");
    addSwitch ("free", "Free");
    addSwitch ("hold", "Hold");
    for (auto* id : { "free", "hold" }) dynamic_cast<ParameterSwitch&> (control (id)).setOnColor (device.color());
    addSlider ("speed", "Free speed");
    addSlider ("seed", "Seed");
    addChoice ("restart", "Restart");
    addChoice ("velocity", "Velocity");
    orderMenu.setLabelWidth (54);
    for (auto* id : { "rate", "restart", "velocity" }) dynamic_cast<ParameterChoice&> (control (id)).setLabelWidth (54);
    addKnobs ({ { "gate", "Note length" }, { "octaves", "Octaves" }, { "swing", "Swing" }, { "loudness", "Loudness" } });

    note.setArrowStep (3);
    feel.setFillsWidth (true);
    feel.onChange = [this] (int kind)
    {
        // Lengths come in threes: triplet, even and dotted.
        constexpr std::array places { 1, 2, 0 };
        const int now = device.choice ("rate"), wanted = now - now % 3 + places[(std::size_t) kind], longest = juce::roundToInt (device.info (device.indexOf ("rate")).max);
        device.set ("rate", (double) (wanted > longest ? wanted - 3 : wanted));
    };
}

void ArpFace::layOut (Page page, juce::Point<int> size)
{
    const bool isDocked = page == Page::docked;
    wasFree = device.isOn ("free");
    notes.setHasLabels (! isDocked);
    notes.pattern().setChoosing (page == Page::full);
    auto& speed = wasFree ? freely : note;
    knob ("gate").setLabel (isDocked ? "Length" : "Note length");

    if (isDocked)
    {
        const int more = size.y - 300;
        putComponent (notes, { 8, 38, size.x - 16, 160 + more });
        orderMenu.setLabelWidth (0);
        putComponent (orderMenu, { 8, 207 + more, 116, 22 });
        put ("hold", { 8, 235 + more, 116, 22 });
        put ("free", { 8, 263 + more, 116, 22 });
        putComponent (speed, { 132, 207 + more, 92, 78 });
        putKnobs ({ 230, 270 + more, size.x - 236, 0 }, Knob::Size::medium, { "gate", "octaves", "swing", "loudness" });
        return;
    }

    if (page == Page::simple)
    {
        putComponent (notes, { 12, 48, 856, 258 });
        put ("order", { 12, 318, 316, 114 });
        putComponent (speed, { 344, 318, 150, 82 });
        if (! wasFree) putComponent (feel, { 344, 408, 150, 24 });
        putKnobs ({ 502, 404, 274, 0 }, Knob::Size::large, { "gate", "octaves", "swing", "loudness" });
        put ("hold", { 784, 318, 84, 53 });
        put ("free", { 784, 379, 84, 53 });
        return;
    }

    putComponent (notes, { 12, 48, 856, 196 });
    putGroup ({ 12, 254, 856, 40 }, "");
    putComponent (stepRow, { 22, 254, 842, 40 });

    putGroup ({ 12, 304, 300, 130 }, "Order");
    orderMenu.setLabelWidth (54);
    putComponent (orderMenu, { 22, 330, 176, 22 });
    put ("restart", { 22, 360, 176, 22 });
    put ("velocity", { 22, 390, 176, 22 });
    put ("hold", { 206, 330, 98, 22 });
    put ("seed", { 206, 391, 98, ParameterSlider::height });
    putGroup ({ 322, 304, 330, 130 }, "Feel");
    putKnobs ({ 326, 387, 322, 0 }, Knob::Size::medium, { "gate", "octaves", "swing", "loudness" });
    putGroup ({ 662, 304, 206, 130 }, "Speed");
    put ("rate", { 672, 330, 186, 22 });
    put ("free", { 672, 360, 186, 22 });
    put ("speed", { 672, 391, 186, ParameterSlider::height });
}

void ArpFace::refresh()
{
    const bool isFree = device.isOn ("free");
    if (isFree != wasFree && getWidth() > 0) resized();
    DeviceFace::refresh();
    setUsed ("rate", ! isFree);
    setUsed ("speed", isFree);
    setUsed ("loudness", device.choice ("velocity") != 0);
    setUsed ("seed", device.choice ("order") >= 7 || std::ranges::any_of (notes.pattern().pattern(), [] (const Step& s) { return s.chance < 1.0f; }));

    if (orderMenu.isVisible()) orderMenu.refresh();
    if (stepRow.isVisible()) stepRow.refresh();
    if (feel.isVisible()) feel.setSelected (std::array { 2, 0, 1 }[(std::size_t) (device.choice ("rate") % 3)]);

    if (note.isVisible())
    {
        note.refresh();
        const double perBeat = ArpNotes::stepsPerBeat (device, 120.0);
        const auto count = perBeat >= 1.0 ? perBeat : 1.0 / perBeat;
        const auto number = std::abs (count - std::round (count)) < 0.01 ? juce::String (juce::roundToInt (count)) : juce::String (count, 1);
        note.setBelow (perBeat >= 1.0 ? number + (number == "1" ? " note per beat" : " notes per beat") : number + " beats per note");
    }
    if (freely.isVisible())
    {
        freely.refresh();
        freely.setBelow ("beside the song");
    }
}
}
