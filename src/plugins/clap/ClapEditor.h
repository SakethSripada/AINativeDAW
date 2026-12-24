#pragma once

#include "ClapInstance.h"
#include <juce_gui_extra/juce_gui_extra.h>

namespace daw::plugins::clap
{
/** The window that a plugin draws, inside one of ours. */
class ClapEditor final : public juce::AudioProcessorEditor, private ClapHost::Window, private juce::AsyncUpdater, private juce::ComponentPeer::ScaleFactorListener
{
public:
    static bool isPossible (const ClapHost&);

    /** Null if the plugin refuses. */
    static ClapEditor* create (ClapInstance&);

    ~ClapEditor() override;

    void resized() override;
    void parentHierarchyChanged() override                  { attach(); }
    void paint (juce::Graphics& g) override                 { g.fillAll (juce::Colours::black); }

private:
    explicit ClapEditor (ClapInstance&);

    /** Asks the plugin which sizes it accepts while the user drags the edge. */
    struct Constrainer final : juce::ComponentBoundsConstrainer
    {
        explicit Constrainer (ClapEditor& e) : editor (e) {}
        void checkBounds (juce::Rectangle<int>&, const juce::Rectangle<int>& old, const juce::Rectangle<int>& limits, bool, bool, bool, bool) override;
        ClapEditor& editor;
    };

    ClapHost& host;
    const clap_plugin_gui& gui;
    Constrainer constrainer { *this };
    bool isOpen = false, isAttached = false, isTakingSize = false;
    bool isScaleKnown = false;
    double scale = 1.0;                                     // of the plugin's pixels to ours
    juce::ComponentPeer* watched = nullptr;                 // for moves to a screen with another scale
    std::atomic<juce::uint64> wantedSize { 0 };             // width and height, from any thread

   #if JUCE_LINUX || JUCE_BSD
    juce::XEmbedComponent view { juce::XEmbedComponentOptions().withWantsKeyboardFocus (true).withAllowForeignWidgetToResizeComponent (false).withIgnoreXembedMapped (true) };
   #elif JUCE_MAC
    juce::NSViewComponent view;
   #elif JUCE_WINDOWS
    juce::HWNDComponent view;
   #endif

    bool open();
    void attach();
    void watchScale (juce::ComponentPeer*);
    void setPluginScale (double);
    void takeSizeFromPlugin();
    juce::Point<int> toPlugin (int width, int height) const;
    juce::Point<int> fromPlugin (int width, int height) const;

    bool resizeRequested (int width, int height) override;
    void windowClosed() override                            {}
    void handleAsyncUpdate() override;
    void nativeScaleFactorChanged (double) override;
};
}
