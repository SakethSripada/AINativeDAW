#include "ModulatorPanel.h"
#include "ui/devices/DevicePanel.h"
#include "ui/modulation/ShapeView.h"

namespace daw::ui
{
using modulation::Type;

namespace
{
constexpr int settingsWidth = 290, targetsWidth = 230, columnSpace = 18;
constexpr int stepCounts[] { 2, 3, 4, 6, 8, 12, 16, 24, 32, 64 };
}

/** The picture on top and the controls of the type below. */
class ModulatorPanel::Settings final : public DeviceView
{
public:
    Settings (std::unique_ptr<ShownDevice> d, Type t) : DeviceView (std::move (d)), type (t), shape (device)
    {
        addAndMakeVisible (shape);

        switch (type)
        {
            case Type::lfo:
                for (auto* id : { "shape", "length", "start", "polarity" }) addChoice (id);
                addSwitch ("sync", "Sync");
                addSlider ("rate", "Rate");
                addSlider ("seed", "Seed");
                addKnobs ({ { "phase", "Phase" }, { "swing", "Swing" }, { "smooth", "Smooth" }, { "delay", "Delay" }, { "rise", "Rise" } });
                break;

            case Type::steps:
                for (auto* id : { "length", "start" }) addChoice (id);
                addKnobs ({ { "glide", "Glide" } });
                addAndMakeVisible (count);
                for (int n : stepCounts) counts.push_back ({ n, juce::String (n) + " steps" });
                count.setItems (counts);
                count.onChange = [this] (int n) { shape.setNumSteps (n); };
                break;

            case Type::envelope:
                addKnobs ({ { "delay", "Delay" }, { "attack", "Attack" }, { "hold", "Hold" }, { "decay", "Decay" }, { "sustain", "Sustain" }, { "release", "Release" } });
                addSwitch ("retrigger", "Start again at every note");
                break;

            case Type::follower:
                addChoice ("mode");
                addKnobs ({ { "gain", "Gain" }, { "attack", "Attack" }, { "hold", "Hold" }, { "release", "Release" }, { "lowCut", "Low cut" }, { "highCut", "High cut" } });
                break;

            case Type::random:
                for (auto* id : { "length", "polarity" }) addChoice (id);
                addSwitch ("sync", "Sync");
                addSlider ("rate", "Rate");
                addSlider ("seed", "Seed");
                addKnobs ({ { "smooth", "Smooth" }, { "chance", "Chance" }, { "levels", "Levels" } });
                break;

            case Type::notes:
                addChoice ("follow");
                addKnobs ({ { "low", "Low" }, { "high", "High" }, { "count", "Count" }, { "glide", "Glide" } });
                break;

            case Type::macro:
                addKnobs ({ { "value", "Value" } });
                break;
        }

        if (hasSource())
        {
            addAndMakeVisible (source);
            source.onChange = [this] (int id) { device.setProperty ("source", id == own ? "own" : toJuce (trackRef (id).toString())); };
        }
    }

    int idealWidth() const override         { return settingsWidth; }

    void refresh() override
    {
        DeviceView::refresh();
        shape.refresh();
        auto* m = device.modulator();
        if (m == nullptr) return;

        if (type == Type::lfo || type == Type::random)
        {
            const bool isSynced = device.isOn ("sync");
            control ("length").setVisible (isSynced);
            control ("rate").setVisible (! isSynced);
        }

        if (type == Type::lfo)
        {
            const auto now = (modulation::LfoShape) device.choice ("shape");
            setUsed ("seed", now == modulation::LfoShape::random || now == modulation::LfoShape::smoothRandom);
        }

        if (type == Type::notes)
        {
            const auto follow = (modulation::NotesFollow) device.choice ("follow");
            for (auto* id : { "low", "high" }) setUsed (id, follow == modulation::NotesFollow::pitch);
            setUsed ("count", follow == modulation::NotesFollow::count);
        }

        if (type == Type::steps) showCount ((int) shape.steps().size());
        if (hasSource()) showSources (*m);
    }

    void resized() override
    {
        auto area = getLocalBounds();
        const auto knobs = [&] (std::initializer_list<std::string_view> ids) { placeKnobs (area.removeFromTop (ParameterKnob::cellHeight), ids); area.removeFromTop (6); };
        const auto row = [&] { auto r = area.removeFromTop (size::controlHeight); area.removeFromTop (6); return r; };
        const auto halves = [] (juce::Rectangle<int> r) { return std::pair { r.withWidth ((r.getWidth() - 6) / 2), r.withTrimmedLeft ((r.getWidth() - 6) / 2 + 6) }; };

        const int rows = type == Type::lfo ? 3 : type == Type::envelope || type == Type::notes || type == Type::follower || type == Type::steps ? 2 : 3;
        shape.setBounds (area.removeFromTop (juce::jmax (60, area.getHeight() - rows * (size::controlHeight + 6) - ParameterKnob::cellHeight - 8)));
        area.removeFromTop (8);

        switch (type)
        {
            case Type::lfo:
            {
                const auto [left, right] = halves (row());
                place ("shape", left);
                placeSpeed (right);
                const auto [start, polarity] = halves (row());
                place ("start", start);
                place ("polarity", polarity);
                knobs ({ "phase", "swing", "smooth", "delay", "rise" });
                const auto [notes, seed] = halves (row());
                source.setBounds (notes);
                place ("seed", seed.withHeight (ParameterSlider::height));
                break;
            }

            case Type::steps:
            {
                const auto [left, right] = halves (row());
                count.setBounds (left);
                place ("length", right);
                const auto [start, notes] = halves (row());
                place ("start", start);
                source.setBounds (notes);
                knobs ({ "glide", "", "", "" });
                break;
            }

            case Type::envelope:
                knobs ({ "delay", "attack", "hold", "decay", "sustain", "release" });
                source.setBounds (row());
                place ("retrigger", row().withWidth (190));
                break;

            case Type::follower:
                knobs ({ "gain", "attack", "hold", "release", "lowCut", "highCut" });
                source.setBounds (row());
                place ("mode", row());
                break;

            case Type::random:
            {
                const auto [left, right] = halves (row());
                placeSpeed (left);
                place ("polarity", right);
                knobs ({ "smooth", "chance", "levels", "" });
                place ("seed", halves (row()).first.withHeight (ParameterSlider::height));
                break;
            }

            case Type::notes:
                knobs ({ "low", "high", "count", "glide" });
                source.setBounds (row());
                place ("follow", row());
                break;

            case Type::macro:
                knobs ({ "value", "", "" });
                break;
        }
    }

private:
    static constexpr int own = -1;

    const Type type;
    ShapeView shape;
    Dropdown source { "Listens to" }, count { "Number of steps" };
    std::vector<Dropdown::Item> counts, sources;

    bool hasSource() const                  { return type != Type::macro && type != Type::random; }

    /** The note length, or the rate if it isn't synced, with the switch beside it. */
    void placeSpeed (juce::Rectangle<int> area)
    {
        place ("sync", area.removeFromRight (44));
        area.removeFromRight (size::gap);
        place ("length", area);
        place ("rate", area.withHeight (ParameterSlider::height));
    }

    /** One that was written by hand can have any number of steps. */
    void showCount (int now)
    {
        if (std::ranges::none_of (counts, [&] (auto& c) { return c.id == now; }))
        {
            counts.insert (std::ranges::find_if (counts, [&] (auto& c) { return c.id > now; }), { now, juce::String (now) + (now == 1 ? " step" : " steps") });
            count.setItems (counts);
        }

        count.setSelected (now);
    }

    void showSources (const modulation::Modulator& m)
    {
        const auto& scene = device.workspace.scene;
        std::vector<Dropdown::Item> now { { own, type == Type::follower ? "Hears this track" : "Notes of this track" } };
        for (auto& t : scene.trackList())
            if (trackRef (t.number) != commands::channelOf (device.workspace.session.project(), m))
                now.push_back ({ t.number, (type == Type::follower ? "Hears " : "Notes of ") + t.name, t.color, now.size() == 1, t.depth });

        const bool isSame = std::equal (now.begin(), now.end(), sources.begin(), sources.end(), [] (auto& a, auto& b) { return a.id == b.id && a.text == b.text && a.depth == b.depth; });
        if (! isSame) source.setItems (sources = std::move (now));

        const auto id = te::EditItemID::fromProperty (m.state, te::IDs::source);
        const auto* track = id.isValid() ? te::findTrackForID (m.edit, id) : nullptr;
        source.setSelected (track != nullptr ? Project::numberOf (track->state) : (int) own);
        if (type == Type::lfo || type == Type::steps) source.setEnabled (device.choice ("start") == 1);
    }
};

//==============================================================================
ModulatorPanel::ModulatorPanel (Workspace& w, int n) : number (n), workspace (w), list (w, n)
{
    auto shown = std::make_unique<ShownDevice> (w, modulatorRef (n));
    const auto type = shown->modulator()->type();
    isMacro = type == Type::macro;
    body = std::make_unique<Settings> (std::move (shown), type);

    addChildComponent (*body);
    addAndMakeVisible (list);
    addChildComponent (page);
    for (auto* b : { &menu, &close }) { addAndMakeVisible (b); b->setIconSize (12.0f); }
    page.setQuiet (true);
    page.onChange = [this] (int) { resized(); };
    menu.onClick = [this] { showModulatorMenu (workspace, number, menu); };
    close.onClick = [this] { if (onClose) onClose(); };
    update();
}

ModulatorPanel::~ModulatorPanel() = default;

void ModulatorPanel::refresh()
{
    if (body->isVisible()) body->refresh();
}

void ModulatorPanel::update()
{
    list.update();
    const auto* m = findModulator (workspace, number);
    if (m == nullptr) return;
    name = m->getName();
    tint = colorOf (*m);
    repaint (getLocalBounds().withHeight (DevicePanel::headerHeight));
}

bool ModulatorPanel::cancelDrag()           { return drag.cancel() || body->cancelDrag(); }

int ModulatorPanel::idealWidth (bool narrow) const
{
    const int margins = 2 * DeviceView::margin;
    return isMacro ? targetsWidth + margins : narrow ? settingsWidth + margins : settingsWidth + columnSpace + targetsWidth + margins;
}

void ModulatorPanel::setNarrow (bool n)     { if (std::exchange (isNarrow, n) != n) resized(); }

void ModulatorPanel::resized()
{
    auto header = getLocalBounds().removeFromTop (DevicePanel::headerHeight).reduced (4, 2);
    close.setBounds (header.removeFromRight (24));
    menu.setBounds (header.removeFromRight (24));

    const bool hasPages = isNarrow && ! isMacro;
    page.setVisible (hasPages);
    body->setVisible (! isMacro && (! hasPages || page.getSelected() == 0));
    list.setVisible (! hasPages || page.getSelected() == 1);

    auto area = getLocalBounds().withTrimmedTop (DevicePanel::headerHeight).reduced (DeviceView::margin);
    if (hasPages)
    {
        page.setBounds (area.removeFromTop (size::controlHeight).withWidth (juce::jmin (area.getWidth(), page.idealWidth())));
        area.removeFromTop (6);
        body->setBounds (area);
        list.setBounds (area);
        return;
    }

    if (! isMacro) body->setBounds (area.removeFromLeft (settingsWidth));
    list.setBounds (area.removeFromRight (targetsWidth));
}

void ModulatorPanel::paint (juce::Graphics& g)
{
    auto header = getLocalBounds().removeFromTop (DevicePanel::headerHeight);
    g.setColour (color::panel);
    g.fillRect (getLocalBounds().withTrimmedTop (DevicePanel::headerHeight));
    drawRaised (g, header.toFloat(), shade::header, size::radiusSheet, topCorners);
    drawDot (g, { 14.0f, (float) header.getCentreY() }, 8.0f, tint);
    g.setColour (color::text);
    drawText (g, name, TextStyle::strong, header.withTrimmedLeft (24).withRight (menu.getX()));
}

void ModulatorPanel::paintOverChildren (juce::Graphics& g)      { drawSheetCorners (g, getLocalBounds(), color::recess); }

void ModulatorPanel::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mouseDownPosition.y < DevicePanel::headerHeight && drag.move (isRealDrag (e)) && onDrag) onDrag (e.getScreenPosition());
}

void ModulatorPanel::mouseUp (const juce::MouseEvent&)          { if (drag.release() == HeldDrag::End::drop && onDrop) onDrop(); }

void ModulatorPanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.y < DevicePanel::headerHeight) renameModulator (workspace, number, *this);
}

Hint ModulatorPanel::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (p.y >= DevicePanel::headerHeight) return { name, {} };
    return { name, { { "Drag onto a knob", "Move it" }, { "Double click", "Rename" } } };
}
}
