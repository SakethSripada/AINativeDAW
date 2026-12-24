#include "ClapHost.h"
#include <optional>
#include <tuple>

namespace daw::plugins::clap
{
namespace
{
thread_local const ClapHost* processing = nullptr;

bool isMessageThread()          { return juce::MessageManager::existsAndIsCurrentThread(); }
}

ClapHost::AudioThread::AudioThread (const ClapHost& h) : before (std::exchange (processing, &h)) {}
ClapHost::AudioThread::~AudioThread()       { processing = before; }

struct ClapHost::PluginTimer final : juce::Timer
{
    PluginTimer (ClapHost& h, clap_id i, int milliseconds) : owner (h), id (i)     { startTimer (milliseconds); }
    ~PluginTimer() override                 { stopTimer(); }
    void timerCallback() override           { owner.timerSupport->on_timer (owner.instance, id); }

    ClapHost& owner;
    const clap_id id;
};

struct ClapHost::Calls
{
    static ClapHost& owner (const clap_host* h)     { return *static_cast<ClapHost*> (h->host_data); }

    static void CLAP_ABI restart (const clap_host* h)       { owner (h).request (Request::restart); }
    static void CLAP_ABI process (const clap_host* h)       { owner (h).request (Request::process); }
    static void CLAP_ABI callback (const clap_host* h)      { owner (h).request (Request::callback); }

    //==============================================================================
    static void CLAP_ABI log (const clap_host* h, clap_log_severity severity, const char* text)
    {
        // Writing waits for the disk, which the audio thread must not.
        if (severity >= CLAP_LOG_WARNING && processing == nullptr)
            juce::Logger::writeToLog (juce::String (juce::CharPointer_UTF8 (owner (h).instance != nullptr ? owner (h).descriptor().name : "CLAP")) + ": " + juce::String (juce::CharPointer_UTF8 (text)));
    }

    static bool CLAP_ABI isMain (const clap_host*)          { return isMessageThread() && processing == nullptr; }
    static bool CLAP_ABI isAudio (const clap_host* h)       { return processing == &owner (h); }

    static void CLAP_ABI latencyChanged (const clap_host* h) { owner (h).request (Request::latencyChanged); }
    static void CLAP_ABI tailChanged (const clap_host*)     {}
    static void CLAP_ABI markDirty (const clap_host* h)     { owner (h).request (Request::stateChanged); }

    static void CLAP_ABI rescanParams (const clap_host* h, clap_param_rescan_flags flags)
    {
        if (flags & (CLAP_PARAM_RESCAN_ALL | CLAP_PARAM_RESCAN_INFO))   owner (h).request (Request::rescanAll);
        if (flags & CLAP_PARAM_RESCAN_VALUES)                           owner (h).request (Request::rescanValues);
        if (flags & CLAP_PARAM_RESCAN_TEXT)                             owner (h).request (Request::rescanTexts);
    }

    static void CLAP_ABI clearParam (const clap_host*, clap_id, clap_param_clear_flags) {}
    static void CLAP_ABI flushParams (const clap_host* h)   { owner (h).request (Request::flush); }

    static bool CLAP_ABI canRescanPorts (const clap_host*, std::uint32_t)   { return false; }
    static void CLAP_ABI rescanPorts (const clap_host*, std::uint32_t)      {}
    static std::uint32_t CLAP_ABI dialects (const clap_host*)               { return CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI | CLAP_NOTE_DIALECT_MIDI_MPE; }
    static void CLAP_ABI noteNamesChanged (const clap_host*)                {}

    //==============================================================================
    static void CLAP_ABI resizeHintsChanged (const clap_host*) {}
    static bool CLAP_ABI resize (const clap_host* h, std::uint32_t width, std::uint32_t height)
    {
        auto* window = owner (h).window.load();
        return window != nullptr && window->resizeRequested ((int) width, (int) height);
    }

    static bool CLAP_ABI show (const clap_host*)            { return false; }
    static bool CLAP_ABI hide (const clap_host*)            { return false; }
    static void CLAP_ABI windowClosed (const clap_host* h, bool)    { if (auto* window = owner (h).window.load()) window->windowClosed(); }

    //==============================================================================
    static bool CLAP_ABI addTimer (const clap_host* h, std::uint32_t milliseconds, clap_id* id)
    {
        auto& o = owner (h);
        o.timerSupport = static_cast<const clap_plugin_timer_support*> (o.instance->get_extension (o.instance, CLAP_EXT_TIMER_SUPPORT));
        if (! isMessageThread() || o.timerSupport == nullptr) return false;
        *id = ++o.lastTimer;
        o.timers.push_back (std::make_unique<PluginTimer> (o, *id, juce::jmax (1, (int) milliseconds)));
        return true;
    }

    static bool CLAP_ABI removeTimer (const clap_host* h, clap_id id)
    {
        auto& o = owner (h);
        const auto place = std::find_if (o.timers.begin(), o.timers.end(), [&] (auto& t) { return t->id == id; });
        if (place == o.timers.end()) return false;

        // A plugin may do this while its timer calls it.
        (*place)->stopTimer();
        juce::MessageManager::callAsync ([timer = std::shared_ptr<PluginTimer> (std::move (*place))] {});
        o.timers.erase (place);
        return true;
    }

   #if JUCE_LINUX || JUCE_BSD
    static bool CLAP_ABI addFile (const clap_host* h, int file, clap_posix_fd_flags_t flags)
    {
        auto& o = owner (h);
        o.fdSupport = static_cast<const clap_plugin_posix_fd_support*> (o.instance->get_extension (o.instance, CLAP_EXT_POSIX_FD_SUPPORT));
        if (o.fdSupport == nullptr) return false;
        short events = 0;
        if (flags & CLAP_POSIX_FD_READ)  events |= 1;       // POLLIN
        if (flags & CLAP_POSIX_FD_WRITE) events |= 4;       // POLLOUT
        juce::LinuxEventLoop::registerFdCallback (file, [&o, flags] (int fd) { o.fdSupport->on_fd (o.instance, fd, flags); }, events);
        o.watchedFiles.push_back (file);
        return true;
    }

    static bool CLAP_ABI removeFile (const clap_host* h, int file)
    {
        if (std::erase (owner (h).watchedFiles, file) == 0) return false;
        juce::LinuxEventLoop::unregisterFdCallback (file);
        return true;
    }

    static bool CLAP_ABI changeFile (const clap_host* h, int file, clap_posix_fd_flags_t flags)     { return removeFile (h, file) && addFile (h, file, flags); }
   #endif

    //==============================================================================
    static const void* CLAP_ABI extension (const clap_host*, const char* id)
    {
        static constexpr clap_host_log logs { log };
        static constexpr clap_host_thread_check threads { isMain, isAudio };
        static constexpr clap_host_latency latency { latencyChanged };
        static constexpr clap_host_tail tail { tailChanged };
        static constexpr clap_host_state state { markDirty };
        static constexpr clap_host_params params { rescanParams, clearParam, flushParams };
        static constexpr clap_host_audio_ports audioPorts { canRescanPorts, rescanPorts };
        static constexpr clap_host_note_ports notePorts { dialects, rescanPorts };
        static constexpr clap_host_note_name noteNames { noteNamesChanged };
        static constexpr clap_host_gui gui { resizeHintsChanged, resize, show, hide, windowClosed };
        static constexpr clap_host_timer_support timers { addTimer, removeTimer };

        const std::string_view name (id);
        if (name == CLAP_EXT_LOG)               return &logs;
        if (name == CLAP_EXT_THREAD_CHECK)      return &threads;
        if (name == CLAP_EXT_LATENCY)           return &latency;
        if (name == CLAP_EXT_TAIL)              return &tail;
        if (name == CLAP_EXT_STATE)             return &state;
        if (name == CLAP_EXT_PARAMS)            return &params;
        if (name == CLAP_EXT_AUDIO_PORTS)       return &audioPorts;
        if (name == CLAP_EXT_NOTE_PORTS)        return &notePorts;
        if (name == CLAP_EXT_NOTE_NAME)         return &noteNames;
        if (name == CLAP_EXT_GUI)               return &gui;
        if (name == CLAP_EXT_TIMER_SUPPORT)     return &timers;

       #if JUCE_LINUX || JUCE_BSD
        static constexpr clap_host_posix_fd_support files { addFile, changeFile, removeFile };
        if (name == CLAP_EXT_POSIX_FD_SUPPORT)  return &files;
       #endif

        return nullptr;
    }
};

//==============================================================================
ClapHost::ClapHost (std::shared_ptr<ClapLibrary> l) : library (std::move (l))
{
    host = { CLAP_VERSION_INIT, this, "AINativeDAW", "AINativeDAW", "", "1", Calls::extension, Calls::restart, Calls::process, Calls::callback };
}

std::unique_ptr<ClapHost> ClapHost::create (std::shared_ptr<ClapLibrary> library, const clap_plugin_descriptor& descriptor, juce::String& error)
{
    std::unique_ptr<ClapHost> made (new ClapHost (std::move (library)));
    return made->start (descriptor, error) ? std::move (made) : nullptr;
}

bool ClapHost::start (const clap_plugin_descriptor& descriptor, juce::String& error)
{
    auto& factory = library->factory();
    instance = factory.create_plugin (&factory, &host, descriptor.id);

    if (instance == nullptr || ! instance->init (instance))
    {
        error = juce::String (juce::CharPointer_UTF8 (descriptor.name)) + " could not be started";
        return false;
    }

    const auto find = [this] (auto*& place, const char* id) { place = static_cast<std::remove_reference_t<decltype (place)>> (instance->get_extension (instance, id)); };
    find (params, CLAP_EXT_PARAMS);
    find (state, CLAP_EXT_STATE);
    find (audioPorts, CLAP_EXT_AUDIO_PORTS);
    find (notePorts, CLAP_EXT_NOTE_PORTS);
    find (latency, CLAP_EXT_LATENCY);
    find (tail, CLAP_EXT_TAIL);
    find (render, CLAP_EXT_RENDER);
    find (gui, CLAP_EXT_GUI);
    find (noteNames, CLAP_EXT_NOTE_NAME);
    chooseLayout();
    return true;
}

void ClapHost::chooseLayout()
{
    const auto* layouts = static_cast<const clap_plugin_audio_ports_config*> (instance->get_extension (instance, CLAP_EXT_AUDIO_PORTS_CONFIG));
    if (layouts == nullptr) return;

    using Merit = std::tuple<bool, bool, std::uint32_t, std::uint32_t>;
    std::optional<std::pair<Merit, clap_id>> best;

    for (std::uint32_t i = 0; i < layouts->count (instance); ++i)
        if (clap_audio_ports_config layout {}; layouts->get (instance, i, &layout))
        {
            const Merit merit { layout.has_main_output && layout.main_output_channel_count == 2,
                                ! layout.has_main_input || layout.main_input_channel_count == 2,
                                layout.input_port_count, layout.output_port_count };
            if (! best || merit > best->first) best = { merit, layout.id };
        }

    if (best) layouts->select (instance, best->second);
}

ClapHost::~ClapHost()
{
    timers.clear();
    if (instance != nullptr) instance->destroy (instance);
   #if JUCE_LINUX || JUCE_BSD
    for (int file : watchedFiles) juce::LinuxEventLoop::unregisterFdCallback (file);
   #endif
}
}
