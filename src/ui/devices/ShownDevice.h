#pragma once

#include "devices/DevicePlugin.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** A device as its view sees it: reads the engine's object, and changes it through the session. */
class ShownDevice
{
public:
    ShownDevice (Workspace&, int number);

    Workspace& workspace;
    const int number;

    /** Undo can put a new object in the place of an old one, so ask again each time. Null for
        a moment while the device is being deleted. */
    te::Plugin* plugin() const;
    devices::DevicePlugin* builtIn() const                  { return dynamic_cast<devices::DevicePlugin*> (plugin()); }

    template <class Processor>
    Processor* processor() const
    {
        auto* device = builtIn();
        return device != nullptr ? dynamic_cast<Processor*> (device->processor()) : nullptr;
    }

    const DeviceItem* item() const                          { return workspace.scene.device (number); }
    juce::Colour colour() const;                            // of its track
    double sampleRate() const;

    //==============================================================================
    /** Parameters are known by their place in the device's table, which never changes. */
    int indexOf (std::string_view id) const;
    const dsp::ParameterInfo& info (int index) const        { return *infos[(std::size_t) index]; }
    int numParameters() const                               { return (int) infos.size(); }

    float value (int index) const;                          // as it is heard, with automation
    float value (std::string_view id) const                 { return value (indexOf (id)); }
    int choice (std::string_view id) const                  { return juce::roundToInt (value (id)); }
    bool isOn (std::string_view id) const                   { return value (id) > 0.5f; }

    /** Every parameter in table order. True if any differs from what is in `values`, which this
        fills; an empty one counts as different. */
    bool read (std::vector<float>& values) const;

    /** Something that the device publishes for display, such as gain reduction. */
    float meter (std::size_t index) const;

    //==============================================================================
    struct Value { std::string id; double value = 0; };

    /** One change as one undo step. */
    void set (std::vector<Value>, const juce::String& label);
    void set (std::string_view id, double v)                { set ({ { std::string (id), v } }, juce::String()); }
    void setProperty (std::string_view name, const juce::String& text)      { workspace.setProperty (deviceRef (number), name, text); }

    /** A drag. Each change replaces the one before, so give everything that the drag has moved. */
    void begin (const juce::String& label);
    void change (const std::vector<Value>& values)          { changeProperties (toProperties (values)); }
    void changeProperties (const std::vector<commands::Session::PropertyValue>&);
    void end (bool shouldKeep);
    bool isChanging() const                                 { return drag.has_value(); }

private:
    mutable te::SafeSelectable<te::Plugin> found;
    std::vector<const dsp::ParameterInfo*> infos;
    std::unordered_map<std::string_view, int> places;
    std::optional<ProjectDrag> drag;

    std::vector<commands::Session::PropertyValue> toProperties (const std::vector<Value>&) const;
};
}
