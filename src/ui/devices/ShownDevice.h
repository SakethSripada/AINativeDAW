#pragma once

#include "ui/modulation/Movement.h"
#include "ui/support/Workspace.h"
#include "ui/theme/DeviceLook.h"

namespace daw::ui
{
/** A device or a modulator as its view sees it: reads the engine's object, and changes it through the session. */
class ShownDevice
{
public:
    ShownDevice (Workspace& w, int deviceNumber)            : ShownDevice (w, deviceRef (deviceNumber)) {}
    ShownDevice (Workspace&, Ref);

    Workspace& workspace;
    const Ref ref;
    const int number;

    /** Undo can put a new object in the place of an old one, so ask again each time. Null for
        a moment while the device is being deleted, and for a modulator. */
    te::Plugin* plugin() const;
    modulation::Modulator* modulator() const;
    devices::DevicePlugin* builtIn() const                  { return dynamic_cast<devices::DevicePlugin*> (plugin()); }

    template <class Processor>
    Processor* processor() const
    {
        auto* device = builtIn();
        return device != nullptr ? dynamic_cast<Processor*> (device->processor()) : nullptr;
    }

    const DeviceItem* item() const                          { return workspace.scene.device (number); }
    /** Its face. A modulator has none of its own and takes the color of its track. */
    const DeviceLook& look() const                          { return ownLook; }
    juce::Colour color() const;                             // of its arcs, curves and lights
    double sampleRate() const;

    //==============================================================================
    /** Parameters are known by their place in the device's table, which never changes. */
    int indexOf (std::string_view id) const;
    const dsp::ParameterInfo& info (int index) const        { return *infos[(std::size_t) index]; }
    int numParameters() const                               { return (int) infos.size(); }

    /** Where it is set, or where automation has it. What modulators add is in movement(). */
    float value (int index) const;
    float value (std::string_view id) const                 { return value (indexOf (id)); }
    int choice (std::string_view id) const                  { return juce::roundToInt (value (id)); }
    bool isOn (std::string_view id) const                   { return value (id) > 0.5f; }

    /** Null if there is no device just now. */
    devices::DeviceParameter* parameter (int index) const;
    bool isMoved (std::string_view id) const                { return ui::isMoved (parameter (indexOf (id))); }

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
    void setProperty (std::string_view name, const juce::String& text)      { workspace.setProperty (ref, name, text); }

    /** A drag. Each change replaces the one before, so give everything that the drag has moved. */
    void begin (const juce::String& label);
    void change (const std::vector<Value>& values)          { changeProperties (toProperties (values)); }
    void changeProperties (const std::vector<commands::Session::PropertyValue>&);
    void end (bool shouldKeep);
    bool isChanging() const                                 { return drag.has_value(); }

private:
    mutable te::SafeSelectable<te::Plugin> found;
    mutable te::SafeSelectable<te::Modifier> foundModulator;
    std::vector<const dsp::ParameterInfo*> infos;
    const DeviceLook& ownLook;
    std::unordered_map<std::string_view, int> places;
    std::optional<ProjectDrag> drag;

    const std::vector<devices::DeviceParameter*>* parameterList() const;
    std::vector<commands::Session::PropertyValue> toProperties (const std::vector<Value>&) const;
};
}
