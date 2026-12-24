#include "PluginView.h"
#include "plugins/PluginParameters.h"
#include "ui/devices/DeviceActions.h"
#include "ui/modulation/ModulationActions.h"

namespace daw::ui
{
PluginView::PluginView (std::unique_ptr<ShownDevice> d)
    : DeviceView (std::move (d)), changes (device.workspace.session.project().edit().getParameterChangeHandler())
{
    addAndMakeVisible (open);
    if (const auto* p = plugin(); p == nullptr || p->getAudioPluginInstance() == nullptr || ! p->getAudioPluginInstance()->hasEditor()) open.setEnabled (false);
    open.onClick = [this] { openDevice (device.workspace, device.number); };

    addAndMakeVisible (presets);
    presets.setEnabled (plugin() != nullptr && plugin()->getAudioPluginInstance() != nullptr);
    presets.onClick = [this] { showPluginPresets (device.workspace, device.number, presets); };

    if (auto* p = plugin())
        for (auto* parameter : p->getAutomatableParameters())
        {
            if ((int) pinned.size() == shownAtOnce) break;

            // The engine's own two for how much of the plugin is heard are not the plugin's.
            if (plugins::isEngines (*p, parameter)) continue;
            pinned.push_back ({ parameter->paramID });
            bars.emplace_back();
            showParameter ((int) bars.size() - 1, *parameter);
        }

    changes.addListener (*this);
}

PluginView::~PluginView()                   { changes.removeListener (*this); }

void PluginView::showParameter (int index, te::AutomatableParameter& parameter)
{
    const auto name = parameter.getParameterName();
    const auto find = [this, id = parameter.paramID]() -> te::AutomatableParameter*
    {
        auto* p = plugin();
        return p != nullptr ? p->getAutomatableParameterByID (id).get() : nullptr;
    };

    ValueSpec spec;
    spec.name = name;
    spec.initial = parameter.getDefaultValue().value_or (0.0f);
    spec.print = [this, find] (double v) { auto* target = find(); return target != nullptr ? toJuce (plugins::displayedValue (*plugin(), *target, (float) v)) : juce::String(); };
    spec.read = [this, find] (const juce::String& text) -> std::optional<double>
    {
        auto* target = find();
        if (target == nullptr) return {};
        const auto position = plugins::positionFor (*plugin(), *target, text.toStdString());
        return position ? std::optional<double> (*position) : std::nullopt;
    };

    // A position is exact for every plugin, also for those that can't read their own text.
    const auto change = [this, name] (double v) { return commands::Session::PropertyValue { deviceRef (device.number), name.toStdString(), "@" + juce::String (v, 6).toStdString() }; };

    auto& bar = bars[(std::size_t) index] = std::make_unique<Bar> (std::move (spec), AutomationKey { device.ref, name.toStdString() });
    bar->onBegin = [this, name] { device.begin (name); };
    bar->onChange = [this, change] (double v) { device.changeProperties ({ change (v) }); };
    bar->onEnd = [this] (bool shouldKeep) { device.end (shouldKeep); };
    bar->onMenu = [this, index, name]
    {
        juce::PopupMenu menu;
        menu.addItem ("Type value", [this, index] { bars[(std::size_t) index]->showEditor(); });
        menu.addItem ("Show automation", [this, index] { if (auto& show = device.workspace.onShowAutomation) show (bars[(std::size_t) index]->key); });
        addMovementTo (menu, device.workspace, bars[(std::size_t) index]->key);
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24));
    };
    addAndMakeVisible (*bar);
}

void PluginView::refresh()
{
    DeviceView::refresh();
    auto* p = plugin();
    if (p == nullptr) return;

    for (std::size_t i = 0; i < bars.size(); ++i)
        if (const auto parameter = p->getAutomatableParameterByID (pinned[i].id))
        {
            bars[i]->setValue (parameter->getCurrentBaseValue());
            showMovement (*bars[i], parameter.get());
        }
}

/** Comes from the message thread unless the parameter follows automation. */
void PluginView::pluginParameterChanged (te::AutomatableParameter& parameter, bool isFollowingAutomation)
{
    auto* p = plugin();
    if (isFollowingAutomation || p == nullptr || parameter.getPlugin() != p || pinned.empty()) return;
    if (plugins::isEngines (*p, &parameter)) return;

    auto place = std::find_if (pinned.begin(), pinned.end(), [&] (auto& known) { return known.id == parameter.paramID; });

    if (place == pinned.end())
    {
        // A bar that is being dragged has to stay.
        if (device.isChanging()) return;
        place = std::min_element (pinned.begin(), pinned.end(), [] (auto& a, auto& b) { return a.touched < b.touched; });
        place->id = parameter.paramID;
        showParameter ((int) (place - pinned.begin()), parameter);
        resized();
    }

    place->touched = ++touches;
}

juce::StringArray PluginView::shownParameters() const
{
    juce::StringArray names;
    for (auto& b : bars) names.add (b->spec().name);
    return names;
}

void PluginView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto buttons = area.removeFromTop (size::controlHeight);
    open.setBounds (buttons.removeFromLeft (open.idealWidth()));
    presets.setBounds (buttons.withTrimmedLeft (4).withWidth (presets.idealWidth()));
    area.removeFromTop (28);
    for (auto& b : bars)
    {
        b->setBounds (area.removeFromTop (ParameterSlider::height));
        area.removeFromTop (4);
    }
}

void PluginView::paint (juce::Graphics& g)
{
    DeviceView::paint (g);
    g.setColour (color::text2);
    drawText (g, bars.empty() ? "This plugin has no parameters to show" : "Parameters. Move one in the window and it comes here", TextStyle::small,
              getLocalBounds().reduced (margin).withTrimmedTop (size::controlHeight + 8).withHeight (16));
}
}
