#pragma once

#include "commands/Session.h"

namespace daw::ui
{
/** Turns what is done in a plugin's own window into steps of the history. While the window is open it
    listens to the plugin. When a knob is let go, that knob becomes a step; when the plugin says that
    more than its knobs changed, or many of them at once, all its settings do. */
class PluginEdits final : private juce::AudioProcessorListener, private commands::Session::Listener, private juce::Timer
{
public:
    PluginEdits (commands::Session&, te::ExternalPlugin&);
    ~PluginEdits() override;

    /** Makes a step of what has changed. Otherwise that happens as soon as the plugin rests. */
    void finish();

private:
    commands::Session& session;
    te::ExternalPlugin& plugin;
    juce::AudioPluginInstance* const instance;

    std::map<juce::String, float> values;               // of the parameters by their ids, as the history knows them
    juce::MemoryBlock settings;
    bool isSteady = false;                              // two looks at the settings give the same bytes

    std::atomic<int> gestures { 0 };
    std::atomic<bool> hasMoved { false }, hasOtherNews { false };
    std::atomic<juce::uint32> lastNews { 0 };
    juce::uint32 ignoredUntil = 0;

    static constexpr juce::uint32 restTime = 350, settlingTime = 1200;
    static constexpr std::size_t mostKnobs = 12;

    void remember();
    void ignoreForAWhile();
    std::vector<te::AutomatableParameter*> movedParameters() const;

    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override;
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override;
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override;
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override;
    void projectChanged (const commands::Step&) override;
    void aboutToUndo() override                         { finish(); }
    void timerCallback() override;
};
}
