#include "ShownDevice.h"
#include "commands/Values.h"

namespace daw::ui
{
ShownDevice::ShownDevice (Workspace& w, int n) : workspace (w), number (n)
{
    if (auto* device = builtIn())
        for (auto* p : device->parameters())
        {
            places[p->info.id] = (int) infos.size();
            infos.push_back (&p->info);
        }
}

te::Plugin* ShownDevice::plugin() const
{
    // One that was deleted by undo can live on in the engine's cache, outside of any chain.
    auto* known = found.get();
    if (known == nullptr || ! known->state.getParent().isValid()) found = known = workspace.session.project().device (number);
    return known;
}

juce::Colour ShownDevice::colour() const
{
    const auto* t = workspace.scene.track (workspace.scene.channelOf (number));
    return t != nullptr ? t->colour : colour::on;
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
    auto* device = builtIn();
    return device != nullptr ? device->parameters()[(std::size_t) index]->getCurrentValue() : info (index).defaultValue;
}

bool ShownDevice::read (std::vector<float>& values) const
{
    auto* source = builtIn();
    if (source == nullptr) return false;
    bool isNew = values.size() != infos.size();
    values.resize (infos.size());

    for (std::size_t i = 0; i < values.size(); ++i)
        if (const float now = source->parameters()[i]->getCurrentValue(); isNew || now != values[i])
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
        result.push_back ({ deviceRef (number), v.id, p.choices.empty() ? commands::printNumber (limited) : std::string (p.choices[(std::size_t) juce::roundToInt (v.value)]) });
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
