#include "ModulationActions.h"
#include "base/Text.h"
#include "commands/Properties.h"
#include "ui/modulation/Movement.h"
#include "ui/support/KnobMenu.h"
#include "ui/support/PointerMenu.h"
#include "ui/support/Prompt.h"
#include "ui/theme/TrackColors.h"

namespace daw::ui
{
using modulation::Modulator;
using modulation::Type;

namespace
{
juce::String nameFor (const AutomationKey& key)     { return toJuce (key.ref.toString() + "." + quoteUnlessWord (key.property)); }

/** The track that something belongs to, or the master. */
int channelFor (const Workspace& w, Ref ref)
{
    if (ref.kind == Kind::device) return w.scene.channelOf (ref.number);
    if (ref.kind == Kind::modulator)
        if (const auto* m = findModulator (w, ref.number)) ref = commands::channelOf (w.session.project(), *m);
    return ref.kind == Kind::master ? masterChannel : ref.number;
}

te::AutomatableParameter* parameterFor (const Workspace& w, const AutomationKey& key)
{
    const auto property = commands::findProperty (w.session.project(), key.ref, key.property);
    return property ? commands::parameterOf (w.session.project(), key.ref, *property) : nullptr;
}

/** Of a parameter that goes to both sides, or only up from the knob where there is room for it. */
double amountFor (float position, bool goesBothWays)
{
    if (goesBothWays) return 25.0;
    return position > 0.8f ? -40.0 : 40.0;
}

bool goesBothWays (Type type)       { return type == Type::lfo || type == Type::steps || type == Type::random; }

float positionOf (const te::AutomatableParameter& p)    { return p.valueRange.convertTo0to1 (p.getCurrentExplicitValue()); }

int numberOf (const Modulator& m)   { return Project::numberOf (m.state); }

void show (Workspace& w, int modulator, const std::optional<AutomationKey>& moved = {})
{
    if (w.onShowModulator) w.onShowModulator (modulator, moved);
}
}

Modulator* findModulator (const Workspace& w, int number)   { return dynamic_cast<Modulator*> (w.session.project().modulator (number)); }

juce::Colour colorOf (const Modulator& m)
{
    return m.type() == Type::macro ? color::on : trackPalette()[(std::size_t) (numberOf (m) * 5 % 12)].color;
}

std::vector<Modulator*> modulatorsOn (const Workspace& w, int channel)
{
    std::vector<Modulator*> result;
    if (channel != 0)
        for (auto* m : w.session.project().modulatorsOn (channelRef (channel)))
            if (auto* known = dynamic_cast<Modulator*> (m)) result.push_back (known);
    return result;
}

void addModulator (Workspace& w, int channel, Type type, const std::optional<AutomationKey>& target)
{
    const auto& info = modulation::infoFor (type);
    juce::String name (toJuce (info.name));
    int same = 1;
    for (auto* m : modulatorsOn (w, channel)) same += m->type() == type;
    name << " " << same;

    auto script = "m = mod.add(" + toJuce (channelRef (channel).toString()) + ", " + toJuce (info.id) + ", name=" + toJuce (quoteText (name.toStdString())) + ")";
    if (type == Type::steps) script << "\nm.values = '100 0 50 -50 100 0 -100 50'";        // so that there is something to hear and to change
    if (target)
        if (const auto* p = parameterFor (w, *target))
            script << "\nmod.route(m, " << nameFor (*target) << ", " << amountFor (positionOf (*p), goesBothWays (type)) << "%)";

    if (const auto done = w.run ("Add " + toJuce (info.name), script))
        if (const auto made = done->bindings.find ("m"); made != done->bindings.end()) show (w, made->second.number, target);
}

void addTypes (juce::PopupMenu& menu, std::function<void (Type)> choose)
{
    for (auto& t : modulation::types())
    {
        juce::PopupMenu::Item item (toJuce (t.name));
        item.shortcutKeyDescription = toJuce (t.description);
        item.action = [choose, type = t.type] { choose (type); };
        menu.addItem (std::move (item));
    }
}

double firstAmount (const Workspace& w, const Modulator& m, const AutomationKey& key)
{
    const auto* p = parameterFor (w, key);
    return amountFor (p != nullptr ? positionOf (*p) : 0.0f, reachOf (m).getStart() < 0.0f);
}

void routeTo (Workspace& w, int number, const AutomationKey& key)
{
    const auto* m = findModulator (w, number);
    const auto* p = parameterFor (w, key);
    if (m == nullptr || p == nullptr) return;
    if (commands::assignmentOf (*p, *m) == nullptr)
    {
        commands::ModRoute::Args args { { number }, { key.ref, key.property }, firstAmount (w, *m, key), {}, 0, 0 };
        if (! w.perform<commands::ModRoute> (args, "Move " + automationName (w.session.project(), key) + " with " + m->getName())) return;
    }

    show (w, number, key);
}

void stopMoving (Workspace& w, int number, const AutomationKey& key)
{
    if (const auto* m = findModulator (w, number))
        w.perform<commands::ModClear> ({ { number }, commands::PropertyRef { key.ref, key.property } }, "Stop " + m->getName() + " moving " + automationName (w.session.project(), key));
}

void addMovementTo (juce::PopupMenu& menu, Workspace& w, const AutomationKey& key)
{
    const auto* p = parameterFor (w, key);
    if (p == nullptr) return;

    const int channel = channelFor (w, key.ref);
    juce::PopupMenu with, fresh;
    for (auto* m : modulatorsOn (w, channel))
        if (modulatorRef (numberOf (*m)) != key.ref)
            with.addItem (m->getName(), [&w, key, number = numberOf (*m)] { routeTo (w, number, key); });

    addTypes (fresh, [&w, key, channel] (Type type) { addModulator (w, channel, type, key); });
    if (with.getNumItems() > 0) with.addSeparator();
    with.addSubMenu ("New", fresh);
    menu.addSeparator();
    menu.addSubMenu ("Move with", with);

    for (auto& m : modulation::modulatorsOf (*p))
    {
        juce::PopupMenu one;
        one.addItem ("Show", [&w, key, number = numberOf (*m)] { show (w, number, key); });
        one.addItem ("Remove", [&w, key, number = numberOf (*m)] { stopMoving (w, number, key); });
        menu.addSubMenu ("Moved by " + m->getName(), one);
    }

    addKnobTo (menu, w, key);
}

void renameModulator (Workspace& w, int number, juce::Component& owner)
{
    if (const auto* m = findModulator (w, number))
        askForText (owner, "Name", m->getName(), [&w, number] (juce::String name) { w.setProperty (modulatorRef (number), "name", name); });
}

void showModulatorMenu (Workspace& w, int number, juce::Component& owner)
{
    const auto* m = findModulator (w, number);
    if (m == nullptr) return;
    const auto name = m->getName();
    juce::PopupMenu menu;
    menu.addItem ("Rename...", [&w, number, safe = juce::Component::SafePointer (&owner)] { if (safe != nullptr) renameModulator (w, number, *safe); });
    menu.addItem ("Stop moving anything", [&w, number, name] { w.perform<commands::ModClear> ({ { number }, {} }, "Stop " + name + " moving anything"); });
    menu.addItem ("Delete", [&w, number, name] { w.perform<commands::ModDelete> ({ { { number } } }, "Delete " + name); });
    menu.showMenuAsync (menuAtPointer().withMinimumWidth (180).withStandardItemHeight (24));
}

juce::String amountText (double amount, double from)
{
    const auto print = [] (double v) { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " %"; };
    return std::abs (from) < 0.5 ? print (amount) : print (from) + " to " + print (amount);
}
}
