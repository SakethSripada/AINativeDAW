#pragma once

#include "ui/devices/DeviceView.h"

namespace daw::ui
{
/** A third-party plugin in the chain: eight of its parameters, its presets, and a button for its own window.
    The first eight are shown until others are moved, which take the place of those that haven't
    been touched for longest. */
class PluginView final : public DeviceView, private te::ParameterChangeHandler::Listener
{
public:
    static constexpr int shownAtOnce = 8;

    explicit PluginView (std::unique_ptr<ShownDevice>);
    ~PluginView() override;

    int idealWidth() const override         { return 300; }
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;

    juce::StringArray shownParameters() const;
    SliderBar* bar (int index) const        { return bars[(std::size_t) index].get(); }

private:
    struct Pinned { juce::String id; int touched = 0; };

    struct Bar final : public SliderBar, public ModulationTarget
    {
        Bar (ValueSpec s, AutomationKey k) : SliderBar (std::move (s)), key (std::move (k)) {}
        std::optional<AutomationKey> modulationKey() const override     { return key; }
        const AutomationKey key;
    };

    te::ParameterChangeHandler& changes;
    Button open { "Open window", Icon::openWindow, "Open window", Button::Face::solid };
    Button presets { "Presets", Icon::none, "Presets", Button::Face::solid };
    std::vector<Pinned> pinned;
    std::vector<std::unique_ptr<Bar>> bars;
    int touches = 0;

    te::ExternalPlugin* plugin() const      { return dynamic_cast<te::ExternalPlugin*> (device.plugin()); }
    void showParameter (int index, te::AutomatableParameter&);
    void pluginParameterChanged (te::AutomatableParameter&, bool isFollowingAutomation) override;
};
}
