#include "Modulation.h"
#include "ui/theme/Surface.h"
#include "ui/theme/TrackColours.h"

namespace daw::ui
{
namespace wavetable = dsp::wavetable;
namespace source = dsp::wavetable::source;

int ModulationMap::targetFor (std::string_view id)
{
    const auto& table = wavetable::parameterTable();
    for (std::size_t target = 1; target < table.destinationParameter.size(); ++target)
        if (const int p = table.destinationParameter[target]; p >= 0 && table.info[(std::size_t) p].id == id) return (int) target;
    return 0;
}

juce::Colour ModulationMap::colourOf (int s)
{
    if (s >= source::envelope && s < source::lfo) return trackPalette()[(std::size_t) (s - source::envelope)].colour;
    if (s >= source::lfo && s < source::macro) return trackPalette()[(std::size_t) (4 + s - source::lfo)].colour;
    return colour::on;
}

juce::String ModulationMap::nameOfSource (int s) const          { return toJuce (device.info (device.indexOf ("mod1.source")).choices[(std::size_t) s]); }

bool ModulationMap::update()
{
    if (! device.read (values)) return false;

    std::vector<Connection> now;
    for (int slot = 0; slot < wavetable::numModSlots; ++slot)
    {
        const auto at = [&] (wavetable::parameter::ModSlot p) { return values[(std::size_t) wavetable::parameter::of (slot, p)]; };
        const int from = juce::roundToInt (at (wavetable::parameter::source)), to = juce::roundToInt (at (wavetable::parameter::destination));
        if (from != source::none || to != wavetable::destination::none) now.push_back ({ slot, from, to, at (wavetable::parameter::amount) });
    }

    const bool isSame = std::equal (now.begin(), now.end(), connections.begin(), connections.end(), [] (auto& a, auto& b)
                                    { return a.slot == b.slot && a.source == b.source && a.target == b.target && a.amount == b.amount; });
    connections = std::move (now);
    return ! isSame;
}

void ModulationMap::connect (int from, int target)
{
    update();
    if (target == 0 || std::any_of (connections.begin(), connections.end(), [&] (auto& c) { return c.source == from && c.target == target; })) return;

    int slot = 0;
    for (auto& c : connections) if (c.slot == slot) ++slot;
    if (slot >= wavetable::numModSlots) return device.workspace.report (Error { "all 64 modulation slots are in use" });

    device.set ({ { idOf (slot, "source"), (double) from }, { idOf (slot, "target"), (double) target }, { idOf (slot, "amount"), 50.0 }, { idOf (slot, "curve"), 0.0 }, { idOf (slot, "via"), 0.0 } },
                "Add modulation");
}

void ModulationMap::remove (int slot)
{
    device.set ({ { idOf (slot, "source"), 0.0 }, { idOf (slot, "target"), 0.0 }, { idOf (slot, "amount"), 0.0 }, { idOf (slot, "curve"), 0.0 }, { idOf (slot, "via"), 0.0 } }, "Remove modulation");
}

void ModulationMap::attach (ParameterKnob& knob)
{
    const int target = targetFor (knob.id);
    if (target == 0) return;

    knob.extendMenu = [this, target] (juce::PopupMenu& menu)
    {
        juce::PopupMenu add;
        for (int s = source::envelope; s < source::count; ++s) add.addItem (nameOfSource (s), [this, s, target] { connect (s, target); });
        menu.addSeparator();
        menu.addSubMenu ("Modulate with", add);

        for (auto& c : connections)
            if (c.target == target)
                menu.addItem ("Remove " + nameOfSource (c.source) + ", " + juce::String (juce::roundToInt (c.amount)) + " %", [this, slot = c.slot] { remove (slot); });
    };
}

/** The ring goes as far as the strongest source takes the value. */
void ModulationMap::show (ParameterKnob& knob) const
{
    const int target = targetFor (knob.id);
    const Connection* strongest = nullptr;
    for (auto& c : connections)
        if (target != 0 && c.target == target && (strongest == nullptr || std::abs (c.amount) > std::abs (strongest->amount))) strongest = &c;

    if (strongest == nullptr) return knob.face().setModulation ({});
    const auto& range = knob.face().spec().range;
    knob.face().setModulation (Knob::Modulation { juce::jlimit (0.0, 1.0, range.convertTo0to1 (knob.face().getValue()) + strongest->amount * 0.01), {} });
}

//==============================================================================
SourceChip::SourceChip (int s, juce::String n) : source (s), name (std::move (n)) {}

void SourceChip::mouseDrag (const juce::MouseEvent& e)
{
    if (! isDragging && e.getDistanceFromDragStart() < size::dragThreshold) return;
    isDragging = true;
    if (onDrag) onDrag (e.getScreenPosition());
}

void SourceChip::mouseUp (const juce::MouseEvent&)
{
    if (std::exchange (isDragging, false) && onDrop) onDrop();
}

void SourceChip::paint (juce::Graphics& g)
{
    const auto tint = ModulationMap::colourOf (source);
    const auto style = isChosen ? TextStyle::smallStrong : TextStyle::small;
    auto area = getLocalBounds();
    if (isChosen)            drawRaised (g, area.toFloat(), tint == colour::on ? shade::onFace : shade::of (tint), size::radiusNote);
    else if (isMouseOver())  fillRounded (g, area.toFloat(), colour::control, size::radiusNote);

    // The dot and the name are centred together, closer to each other where there is little room.
    if (count > 0 && ! isChosen)
    {
        constexpr int dot = 6;
        const int width = juce::roundToInt (textWidth (name, style)), space = juce::jlimit (2, 5, getWidth() - dot - width - 2);
        area.removeFromLeft (juce::jmax (0, (getWidth() - dot - space - width) / 2));
        drawDot (g, area.removeFromLeft (dot).toFloat().getCentre(), (float) dot, tint);
        area.removeFromLeft (space);
        area.setWidth (juce::jmin (area.getWidth(), width + 1));
    }

    g.setColour (isChosen ? colour::ink : isMouseOver() || count > 0 ? colour::text : colour::text2);
    drawText (g, name, style, area, juce::Justification::centred);
}

Hint SourceChip::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    return { name + (count > 0 ? ", moves " + juce::String (count) : juce::String()), { { "Click", "Show" }, { "Drag onto a knob", "Modulate it" } } };
}

//==============================================================================
class ModulationList::Row final : public ControlGroup
{
public:
    static constexpr int height = 26;

    Row (ShownDevice& d, ModulationMap& map, int s) : ControlGroup (d), slot (s)
    {
        for (auto* p : { "source", "target", "via" }) addChoice (ModulationMap::idOf (slot, p));
        addSlider (ModulationMap::idOf (slot, "amount"), "");
        addSlider (ModulationMap::idOf (slot, "curve"), "Curve");
        addAndMakeVisible (remove);
        remove.onClick = [&map, s] { map.remove (s); };
    }

    const int slot;

    void resized() override
    {
        auto area = getLocalBounds().withTrimmedBottom (4);
        remove.setBounds (area.removeFromRight (20));
        const int width = area.getWidth();
        const auto next = [&] (const char* p, int percent, bool isBar = false)
        {
            const auto cell = area.removeFromLeft (width * percent / 100).withTrimmedRight (3);
            place (ModulationMap::idOf (slot, p), isBar ? cell.reduced (0, 1) : cell);
        };
        next ("source", 22);
        next ("target", 26);
        next ("amount", 16, true);
        next ("curve", 18, true);
        next ("via", 18);
    }

private:
    Button remove { "Remove", Icon::cross };
};

ModulationList::ModulationList (ShownDevice& d, ModulationMap& m) : device (d), map (m)
{
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
}

ModulationList::~ModulationList() = default;

void ModulationList::refresh()
{
    const auto& list = map.list();
    const bool isSame = rows.size() == list.size() && std::equal (rows.begin(), rows.end(), list.begin(), [] (auto& row, auto& c) { return row->slot == c.slot; });

    if (! isSame)
    {
        rows.clear();
        for (auto& c : list)
        {
            rows.push_back (std::make_unique<Row> (device, map, c.slot));
            content.addAndMakeVisible (*rows.back());
        }
        resized();
        repaint();
    }

    for (auto& row : rows) row->refresh();
}

void ModulationList::resized()
{
    viewport.setBounds (getLocalBounds().withTrimmedTop (18));
    const int width = getWidth() - ((int) rows.size() * Row::height > viewport.getHeight() ? 10 : 0);
    content.setSize (width, juce::jmax (1, (int) rows.size() * Row::height));
    for (std::size_t i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, (int) i * Row::height, width, Row::height);
}

void ModulationList::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    g.setColour (colour::text3);

    if (rows.empty()) return drawText (g, "Drag a source onto a knob to move it", TextStyle::body, getLocalBounds(), juce::Justification::centred);

    const int width = getWidth() - 20;
    drawText (g, "Source", TextStyle::small, { 0, 0, width * 22 / 100, 14 });
    drawText (g, "Moves", TextStyle::small, { width * 22 / 100, 0, width * 26 / 100, 14 });
    drawText (g, "Amount", TextStyle::small, { width * 48 / 100, 0, width * 16 / 100, 14 });
    drawText (g, "Scaled by", TextStyle::small, { width * 82 / 100, 0, width * 18 / 100, 14 });
}
}
