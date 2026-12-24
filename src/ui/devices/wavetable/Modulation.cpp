#include "Modulation.h"
#include "ui/theme/Surface.h"
#include "ui/theme/TrackColours.h"

namespace daw::ui
{
namespace wavetable = dsp::wavetable;
namespace polysynth = dsp::polysynth;
namespace source = dsp::wavetable::source;

int ModulationMap::targetFor (std::string_view id)
{
    const auto& table = wavetable::parameterTable();
    for (std::size_t target = 1; target < table.destinations.size(); ++target)
        if (const int p = table.destinations[target].parameter; p >= 0 && table.info[(std::size_t) p].id == id) return (int) target;
    return 0;
}

juce::Colour ModulationMap::colourOf (int s)
{
    if (s >= source::envelope && s < source::lfo) return trackPalette()[(std::size_t) (s - source::envelope)].colour;
    if (s >= source::lfo && s < source::macro) return trackPalette()[(std::size_t) (4 + s - source::lfo)].colour;
    return colour::on;
}

juce::String ModulationMap::nameOfSource (int s)                { return toJuce (wavetable::parameterTable().sourceNames[(std::size_t) s]); }
juce::String ModulationMap::nameOfTarget (int t)                { return t == 0 ? juce::String ("None") : toJuce (wavetable::parameterTable().destinations[(std::size_t) t].name); }

juce::String ModulationMap::amountText (const Connection& c)
{
    if (c.destination == 0) return {};
    const auto scale = polysynth::amountScale (wavetable::parameterTable(), c.destination);
    const double amount = scale.amountOf (c.amount);
    const auto number = juce::String (amount, std::abs (amount) < 0.995 ? 2 : std::abs (amount) < 9.95 ? 1 : 0);
    return scale.isFactor() ? juce::String (juce::CharPointer_UTF8 ("\xc3\x97 ")) + number : (amount > 0 ? "+" : "") + number + " " + toJuce (scale.unit);
}

bool ModulationMap::update()
{
    auto* builtIn = device.builtIn();
    if (builtIn == nullptr) return false;

    bool isNew = false;
    if (auto now = builtIn->dataText (polysynth::text::connections); now != text)
    {
        text = std::move (now);
        const auto parsed = polysynth::parseConnections (wavetable::parameterTable(), text);
        connections = parsed.list != nullptr ? *parsed.list : polysynth::ConnectionList();
        isNew = true;
    }

    std::vector<Used> now;
    for (std::size_t slot = 0; slot < connections.slots.size(); ++slot)
        if (connections.slots[slot].isUsed())
            now.push_back ({ (int) slot, connections.slots[slot], device.value (wavetable::parameter::amounts + (int) slot) * 0.01f });

    isNew = isNew || ! std::equal (now.begin(), now.end(), used.begin(), used.end(), [] (auto& a, auto& b) { return a.scale == b.scale; });
    used = std::move (now);
    return isNew;
}

void ModulationMap::change (int slot, const Connection& c)
{
    update();
    auto changed = connections;
    changed.slots[(std::size_t) slot] = c;
    device.changeProperties ({ { deviceRef (device.number), "connections", polysynth::printConnections (wavetable::parameterTable(), changed) } });
}

void ModulationMap::set (int slot, const Connection& c, const juce::String& label)
{
    if (device.isChanging()) return;
    device.begin (label);
    change (slot, c);
    device.end (true);
}

/** How far a new connection goes, so that it is heard at once without being too much. */
void ModulationMap::connect (int from, int target)
{
    update();
    if (target == 0 || std::any_of (used.begin(), used.end(), [&] (auto& u) { return u.connection.source == from && u.connection.destination == target; })) return;

    const auto slot = connections.freeSlot();
    if (! slot) return device.workspace.report (Error { "all 64 connections are in use" });

    const auto scale = polysynth::amountScale (wavetable::parameterTable(), target);
    const double amount = scale.unit == "oct" ? 2.0 : scale.unit == "x" ? 4.0 : scale.unit == "%" ? 0.5 * scale.full : 12.0;
    set (*slot, { from, target, source::none, (float) juce::jmin (1.0, scale.shareOf (amount)), 0.0f }, "Add modulation");
}

void ModulationMap::remove (int slot)       { set (slot, {}, "Remove modulation"); }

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

        for (auto& u : used)
            if (u.connection.destination == target)
                menu.addItem ("Remove " + nameOfSource (u.connection.source) + ", " + amountText (u.connection), [this, slot = u.slot] { remove (slot); });
    };
}

/** The ring goes as far as the strongest source takes the value. */
void ModulationMap::show (ParameterKnob& knob) const
{
    const int target = targetFor (knob.id);
    float strongest = 0.0f;
    for (auto& u : used)
        if (const float amount = u.connection.amount * u.scale; target != 0 && u.connection.destination == target && std::abs (amount) > std::abs (strongest)) strongest = amount;

    if (strongest == 0.0f) return knob.face().setModulation ({});
    const auto& range = knob.face().spec().range;
    knob.face().setModulation (Knob::Modulation { juce::jlimit (0.0, 1.0, range.convertTo0to1 (knob.face().getValue()) + strongest), {} });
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
class ModulationList::Row final : public juce::Component
{
public:
    static constexpr int height = 26;

    Row (ShownDevice& d, ModulationMap& m, int s) : slot (s), device (d), map (m), amount (amountSpec()), curve (curveSpec())
    {
        std::vector<Dropdown::Item> sources, targets;
        const auto& table = wavetable::parameterTable();
        for (int i = 1; i < source::count; ++i)                         sources.push_back ({ i, ModulationMap::nameOfSource (i) });
        for (int i = 1; i < (int) table.destinations.size(); ++i)       targets.push_back ({ i, ModulationMap::nameOfTarget (i) });
        from.setItems (sources);
        to.setItems (std::move (targets));
        sources.insert (sources.begin(), { none, "None" });
        via.setItems (std::move (sources));

        for (auto* c : std::initializer_list<juce::Component*> { &from, &to, &amount, &curve, &via, &remove }) addAndMakeVisible (c);
        from.onChange = [this] (int id) { edit ("Change modulation", [id] (auto& c) { c.source = id; }); };
        via.onChange = [this] (int id)  { edit ("Change modulation", [id] (auto& c) { c.via = id == none ? 0 : id; }); };
        to.onChange = [this] (int id)   { edit ("Change modulation", [id] (auto& c) { c.destination = id; }); };
        remove.onClick = [this]         { map.remove (slot); };

        follow (amount, "Modulation amount", [] (auto& c, double v) { c.amount = (float) v; });
        follow (curve, "Modulation curve", [] (auto& c, double v) { c.curve = (float) v; });
        amount.setTooltip ("How far the source moves it. The right mouse button shows the scale of this connection, which can be automated.");
        curve.setTooltip ("Above 0 most of the movement comes early, below 0 late.");
        amount.onMenu = [this]
        {
            parameterMenu (device, device.indexOf (ModulationMap::scaleId (slot)), [this] { amount.showEditor(); })
                .showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
        };
    }

    const int slot;

    void refresh (const ModulationMap::Used& u)
    {
        const bool isNew = now.connection != u.connection || now.scale != u.scale;
        now = u;
        if (! isNew) return;
        from.setSelected (u.connection.source);
        to.setSelected (u.connection.destination);
        via.setSelected (u.connection.via == 0 ? (int) none : u.connection.via);
        amount.setValue (u.connection.amount);
        curve.setValue (u.connection.curve);
        amount.repaint();                       // its text has the unit of the target
    }

    void resized() override
    {
        auto area = getLocalBounds().withTrimmedBottom (4);
        remove.setBounds (area.removeFromRight (20));
        const int width = area.getWidth();
        const auto next = [&] (juce::Component& c, int percent, bool isBar = false)
        {
            const auto cell = area.removeFromLeft (width * percent / 100).withTrimmedRight (3);
            c.setBounds (isBar ? cell.reduced (0, 1) : cell);
        };
        next (from, 21);
        next (to, 30);
        next (amount, 16, true);
        next (curve, 14, true);
        next (via, 19);
    }

private:
    static constexpr int none = 1000;           // a menu has no item 0

    ShownDevice& device;
    ModulationMap& map;
    ModulationMap::Used now;
    Dropdown from { "Source" }, to { "Moves" }, via { "Scaled by" };
    SliderBar amount, curve;
    Button remove { "Remove", Icon::cross };

    ValueSpec amountSpec()
    {
        ValueSpec s;
        s.range = { -1.0, 1.0 };
        s.detent = 0.0;
        s.print = [this] (double v)
        {
            auto c = now.connection;
            c.amount = (float) v;
            const auto scale = juce::roundToInt (now.scale * 100.0f);
            return ModulationMap::amountText (c) + (scale == 100 ? juce::String() : ", " + juce::String (scale) + " %");
        };
        s.read = [this] (const juce::String& typed) -> std::optional<double>
        {
            const auto& table = wavetable::parameterTable();
            const auto scale = polysynth::amountScale (table, now.connection.destination);
            auto written = typed.removeCharacters (" +").upToFirstOccurrenceOf (",", false, false);
            if (written.isNotEmpty() && written.containsOnly ("-.0123456789")) written = scale.isFactor() ? "x" + written : written + toJuce (scale.unit);
            const auto parsed = polysynth::parseAmount (table, now.connection.destination, written.toStdString());
            return parsed.error.empty() ? std::optional ((double) parsed.share) : std::nullopt;
        };
        return s;
    }

    static ValueSpec curveSpec()
    {
        ValueSpec s;
        s.name = "Curve";
        s.range = { -100.0, 100.0, 1.0 };
        s.detent = 0.0;
        s.print = [] (double v) { return juce::String (juce::roundToInt (v)) + " %"; };
        return s;
    }

    template <class Change>
    void edit (const char* label, Change change)
    {
        auto c = now.connection;
        change (c);
        map.set (slot, c, label);
    }

    template <class Change>
    void follow (SliderBar& bar, const char* label, Change change)
    {
        bar.onBegin = [this, label] { device.begin (label); };
        bar.onChange = [this, change] (double v) { auto c = now.connection; change (c, v); map.change (slot, c); };
        bar.onEnd = [this] (bool shouldKeep) { device.end (shouldKeep); };
    }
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

    for (std::size_t i = 0; i < rows.size(); ++i) rows[i]->refresh (list[i]);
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
    drawText (g, "Source", TextStyle::small, { 0, 0, width * 21 / 100, 14 });
    drawText (g, "Moves", TextStyle::small, { width * 21 / 100, 0, width * 30 / 100, 14 });
    drawText (g, "Amount", TextStyle::small, { width * 51 / 100, 0, width * 16 / 100, 14 });
    drawText (g, "Curve", TextStyle::small, { width * 67 / 100, 0, width * 14 / 100, 14 });
    drawText (g, "Scaled by", TextStyle::small, { width * 81 / 100, 0, width * 19 / 100, 14 });
}
}
