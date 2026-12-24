#include "ShownDevice.h"
#include "commands/ModulationCommands.h"
#include "commands/Values.h"

namespace daw::ui
{
ShownDevice::ShownDevice (Workspace& w, Ref r)
    : workspace (w), ref (r), number (r.number), ownLook (DeviceLook::of (r.kind == Kind::device && item() != nullptr ? std::string_view (item()->type) : std::string_view()))
{
    if (const auto* list = parameterList())
        for (auto* p : *list)
        {
            places[p->info.id] = (int) infos.size();
            infos.push_back (&p->info);
        }
}

te::Plugin* ShownDevice::plugin() const
{
    if (ref.kind != Kind::device) return nullptr;

    // One that was deleted by undo can live on in the engine's cache, outside of any chain.
    auto* known = found.get();
    if (known == nullptr || ! known->state.getParent().isValid()) found = known = workspace.session.project().device (number);
    return known;
}

modulation::Modulator* ShownDevice::modulator() const
{
    if (ref.kind != Kind::modulator) return nullptr;

    auto* known = foundModulator.get();
    if (known == nullptr || ! known->state.getParent().isValid()) foundModulator = known = workspace.session.project().modulator (number);
    return dynamic_cast<modulation::Modulator*> (known);
}

const std::vector<devices::DeviceParameter*>* ShownDevice::parameterList() const
{
    if (auto* m = modulator()) return &m->parameters();
    if (auto* device = builtIn()) return &device->parameters();
    return nullptr;
}

devices::DeviceParameter* ShownDevice::parameter (int index) const
{
    const auto* list = parameterList();
    return list != nullptr ? (*list)[(std::size_t) index] : nullptr;
}

juce::Colour ShownDevice::color() const
{
    if (ref.kind == Kind::device) return ownLook.accent;
    const auto* m = modulator();
    const auto* t = m != nullptr ? workspace.scene.track (commands::channelOf (workspace.session.project(), *m).number) : nullptr;
    return t != nullptr ? t->color : color::on;
}

double ShownDevice::sampleRate() const
{
    const double rate = workspace.session.project().edit().engine.getDeviceManager().getSampleRate();
    return rate > 0.0 ? rate : 48000.0;
}

int ShownDevice::indexOf (std::string_view id) const
{
    const auto place = places.find (id);
    jassert (place != places.end());
    return place != places.end() ? place->second : 0;
}

float ShownDevice::value (int index) const
{
    auto* p = parameter (index);
    return p != nullptr ? p->getCurrentBaseValue() : info (index).defaultValue;
}

bool ShownDevice::read (std::vector<float>& values) const
{
    const auto* source = parameterList();
    if (source == nullptr) return false;
    bool isNew = values.size() != infos.size();
    values.resize (infos.size());

    for (std::size_t i = 0; i < values.size(); ++i)
        if (const float now = (*source)[i]->getCurrentBaseValue(); isNew || now != values[i])
        {
            values[i] = now;
            isNew = true;
        }

    return isNew;
}

float ShownDevice::meter (std::size_t index) const
{
    auto* device = builtIn();
    return device != nullptr && device->processor() != nullptr ? device->processor()->meterValue (index) : 0.0f;
}

//==============================================================================
std::vector<commands::Session::PropertyValue> ShownDevice::toProperties (const std::vector<Value>& values) const
{
    std::vector<commands::Session::PropertyValue> result;

    for (auto& v : values)
    {
        const auto& p = info (indexOf (v.id));
        const auto limited = juce::jlimit ((double) p.min, (double) p.max, v.value);
        result.push_back ({ ref, v.id, p.choices.empty() ? commands::printNumber (limited) : std::string (p.choices[(std::size_t) juce::roundToInt (v.value)]) });
    }

    return result;
}

void ShownDevice::set (std::vector<Value> values, const juce::String& label)
{
    if (isChanging()) return;
    const auto properties = toProperties (values);
    if (properties.size() == 1) return setProperty (properties.front().property, toJuce (properties.front().value));

    begin (label);
    change (values);
    end (true);
}

void ShownDevice::begin (const juce::String& label)
{
    if (workspace.session.isInGesture()) return;
    drag.emplace (workspace, label);
}

void ShownDevice::changeProperties (const std::vector<commands::Session::PropertyValue>& values)
{
    if (! drag) return;
    if (const auto status = drag->update (values); ! status) workspace.report (status.error());
}

void ShownDevice::end (bool shouldKeep)
{
    if (drag && shouldKeep) drag->commit();
    drag.reset();
}
}
