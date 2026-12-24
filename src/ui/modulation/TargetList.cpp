#include "TargetList.h"
#include "ui/devices/ParameterControls.h"

namespace daw::ui
{
namespace
{
ValueSpec percentSpec (const char* name, std::function<juce::String (double)> print)
{
    ValueSpec s;
    s.name = name;
    s.range = { -100.0, 100.0 };
    s.detent = 0.0;
    s.print = std::move (print);
    return s;
}
}

/** The name of what is moved, then how far, how the way bends, and a button to let go. */
class TargetList::Row final : public juce::Component
{
public:
    static constexpr int height = 44;

    Row (Workspace& w, int m, AutomationKey k)
        : key (std::move (k)), workspace (w), modulator (m),
          amount (percentSpec ("", [this] (double v) { return amountText (v, from); }), true),
          curve (percentSpec ("Bend", [] (double v) { return juce::String (juce::roundToInt (v)); }), true)
    {
        for (auto* c : std::initializer_list<juce::Component*> { &amount, &curve, &remove }) addAndMakeVisible (c);
        amount.setTooltip ("How far it moves, as a share of the whole knob.");
        curve.setTooltip ("Above 0 it starts slowly, below 0 fast.");
        remove.onClick = [this] { workspace.perform<commands::ModClear> ({ { modulator }, commands::PropertyRef { key.ref, key.property } }); };

        follow (amount, [this] (double v) { route (v, curve.getValue()); });
        follow (curve, [this] (double v) { route (amount.getValue(), v); });
    }

    const AutomationKey key;

    void show (const commands::Moved& moved, juce::String shownName)
    {
        from = moved.from() * 100.0;
        amount.setValue (moved.amount() * 100.0);
        curve.setValue (moved.curve() * 100.0);
        amount.repaint();                       // its text also depends on where it starts
        if (std::exchange (name, shownName) != shownName) repaint();
    }

    void resized() override
    {
        auto area = getLocalBounds().withTrimmedTop (16).withHeight (20);
        remove.setBounds (area.removeFromRight (20));
        area.removeFromRight (2);
        curve.setBounds (area.removeFromRight (area.getWidth() * 35 / 100));
        area.removeFromRight (size::gap);
        amount.setBounds (area);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (colour::text);
        drawText (g, name, TextStyle::small, getLocalBounds().withHeight (15));
    }

private:
    Workspace& workspace;
    const int modulator;
    juce::String name;
    double from = 0;
    SliderBar amount, curve;
    Button remove { "Stop moving it", Icon::cross };
    std::optional<ProjectDrag> drag;

    void follow (SliderBar& bar, std::function<void (double)> change)
    {
        bar.onBegin = [this] { if (! workspace.session.isInGesture()) drag.emplace (workspace, "Change movement"); };
        bar.onChange = std::move (change);
        bar.onEnd = [this] (bool shouldKeep)
        {
            if (drag && shouldKeep) drag->commit();
            drag.reset();
        };
    }

    void route (double newAmount, double newCurve)
    {
        if (! drag) return;
        const auto done = drag->update<commands::ModRoute> ({ { modulator }, { key.ref, key.property }, newAmount, {}, newCurve * 0.01, from });
        if (! done) workspace.report (done.error());
    }
};

TargetList::TargetList (Workspace& w, int m) : workspace (w), modulator (m)
{
    addAndMakeVisible (viewport);
    addAndMakeVisible (add);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    add.onClick = [this] { showChoices(); };
    update();
}

TargetList::~TargetList() = default;

void TargetList::update()
{
    auto* m = findModulator (workspace, modulator);
    if (m == nullptr) return;

    const auto& project = workspace.session.project();
    const auto list = commands::movedBy (project, *m);
    const auto keyOf = [] (const commands::Moved& moved) { return AutomationKey { moved.ref, moved.property.name }; };
    const bool isSame = std::equal (rows.begin(), rows.end(), list.begin(), list.end(), [&] (auto& row, auto& moved) { return row->key == keyOf (moved); });

    if (! isSame)
    {
        rows.clear();
        for (auto& moved : list)
        {
            rows.push_back (std::make_unique<Row> (workspace, modulator, keyOf (moved)));
            content.addAndMakeVisible (*rows.back());
        }
        resized();
        repaint();
    }

    const auto home = commands::channelOf (project, *m);
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        // Something on another track says which.
        const auto& ref = list[i].ref;
        auto name = automationName (project, rows[i]->key);
        const auto channel = ref.kind == Kind::device ? workspace.scene.channelOf (ref.number) : ref.kind == Kind::track ? ref.number : 0;
        if (const auto* t = workspace.scene.track (channel); t != nullptr && trackRef (channel) != home) name = t->name + ": " + name;
        rows[i]->show (list[i], name);
    }
}

void TargetList::showChoices()
{
    const auto* m = findModulator (workspace, modulator);
    if (m == nullptr) return;

    const auto home = commands::channelOf (workspace.session.project(), *m);
    const auto choices = automationChoices (workspace.session.project(), home.kind == Kind::master ? masterChannel : home.number);
    const auto addTo = [this] (juce::PopupMenu& menu, const std::vector<AutomationChoices::Choice>& list)
    {
        for (auto& choice : list) menu.addItem (choice.name, [this, key = choice.key] { routeTo (workspace, modulator, key); });
    };

    juce::PopupMenu menu;
    addTo (menu, choices.channel);
    if (! choices.devices.empty()) menu.addSeparator();
    for (auto& device : choices.devices)
    {
        juce::PopupMenu values;
        addTo (values, device.values);
        menu.addSubMenu (device.name, values);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (add).withMinimumWidth (180).withStandardItemHeight (24));
}

void TargetList::resized()
{
    auto area = getLocalBounds();
    add.setBounds (area.removeFromBottom (size::controlHeight).withWidth (juce::jmin (area.getWidth(), add.idealWidth())));
    area.removeFromBottom (size::gap);
    viewport.setBounds (area);

    const int height = (int) rows.size() * Row::height, width = area.getWidth() - (height > area.getHeight() ? 10 : 0);
    content.setSize (width, juce::jmax (1, height));
    for (std::size_t i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, (int) i * Row::height, width, Row::height);
}

void TargetList::paint (juce::Graphics& g)
{
    if (! rows.empty()) return;
    g.setColour (colour::text3);
    const auto lines = wrapText ("Moves nothing yet. Drag its name onto any knob.", TextStyle::body, getWidth(), 3);
    for (int i = 0; i < lines.size(); ++i) drawText (g, lines[i], TextStyle::body, { 0, i * 17, getWidth(), 17 });
}
}
