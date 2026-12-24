#pragma once

#include "ClapLibrary.h"
#include <juce_events/juce_events.h>
#include <atomic>

namespace daw::plugins::clap
{
/** A plugin together with what it may ask of the application. The plugin calls from its own threads
    too, so most requests only set a flag, and whoever uses this looks at the flags on the message thread. */
class ClapHost
{
public:
    /** Null, with the reason, if the plugin can't be made. Message thread. */
    static std::unique_ptr<ClapHost> create (std::shared_ptr<ClapLibrary>, const clap_plugin_descriptor&, juce::String& error);

    ~ClapHost();

    const clap_plugin* plugin() const                       { return instance; }
    const clap_plugin_descriptor& descriptor() const        { return *instance->desc; }

    /** What the plugin offers. Null for what it doesn't. */
    const clap_plugin_params* params = nullptr;
    const clap_plugin_state* state = nullptr;
    const clap_plugin_audio_ports* audioPorts = nullptr;
    const clap_plugin_note_ports* notePorts = nullptr;
    const clap_plugin_latency* latency = nullptr;
    const clap_plugin_tail* tail = nullptr;
    const clap_plugin_render* render = nullptr;
    const clap_plugin_gui* gui = nullptr;
    const clap_plugin_note_name* noteNames = nullptr;

    /** What the plugin has asked for since it was last looked at. */
    enum Request
    {
        restart         = 1,
        callback        = 2,
        flush           = 4,
        rescanValues    = 8,
        rescanTexts     = 16,
        rescanAll       = 32,
        latencyChanged  = 64,
        stateChanged    = 128,
        process         = 256
    };

    int takeRequests()                                      { return requests.exchange (0); }
    void request (int what)                                 { requests.fetch_or (what); }
    bool isAsking (int what) const                          { return (requests.load() & what) != 0; }

    /** Marks the calling thread as the one that processes audio, as long as this exists. */
    struct AudioThread
    {
        explicit AudioThread (const ClapHost&);
        ~AudioThread();
        const ClapHost* before;
    };

    /** The window, while there is one. */
    struct Window
    {
        virtual ~Window() = default;
        virtual bool resizeRequested (int width, int height) = 0;       // from any thread
        virtual void windowClosed() = 0;
    };

    std::atomic<Window*> window { nullptr };

private:
    explicit ClapHost (std::shared_ptr<ClapLibrary>);

    /** Stereo first, then the layout with the most inputs and outputs besides, so that all can be used. */
    void chooseLayout();

    struct Calls;                       // the functions the plugin gets
    struct PluginTimer;

    std::shared_ptr<ClapLibrary> library;
    clap_host host {};
    const clap_plugin* instance = nullptr;
    const clap_plugin_timer_support* timerSupport = nullptr;
    std::atomic<int> requests { 0 };
    std::vector<std::unique_ptr<PluginTimer>> timers;
    clap_id lastTimer = 0;

   #if JUCE_LINUX || JUCE_BSD
    const clap_plugin_posix_fd_support* fdSupport = nullptr;
    std::vector<int> watchedFiles;
   #endif

    bool start (const clap_plugin_descriptor&, juce::String& error);
};
}
