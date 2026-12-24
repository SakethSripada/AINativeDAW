#include "ScanProcess.h"
#include "plugins/PluginFormats.h"
#include "plugins/PluginCode.h"
#include <condition_variable>
#include <csignal>
#include <mutex>
#include <thread>

#if JUCE_WINDOWS
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>
#else
 #include <sys/wait.h>
 #include <unistd.h>
#endif

namespace daw::plugins
{
namespace
{
constexpr const char* commandLineId = "PluginScan";
const juce::String startedTag ("STARTED"), examineTag ("EXAMINE"), foundTag ("FOUND");

juce::MemoryBlock toMessage (const juce::XmlElement& xml)
{
    const auto text = xml.toString (juce::XmlElement::TextFormat().withoutHeader().singleLine());
    return { text.toRawUTF8(), text.getNumBytesAsUTF8() };
}

/** Without this the system shows a box for each plugin that crashes, and waits for somebody to close it. */
void crashQuietly()
{
   #if JUCE_WINDOWS
    SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    SetUnhandledExceptionFilter ([] (EXCEPTION_POINTERS*) -> LONG { TerminateProcess (GetCurrentProcess(), 1); return EXCEPTION_EXECUTE_HANDLER; });
   #else
    for (const int signal : { SIGFPE, SIGILL, SIGSEGV, SIGBUS, SIGABRT }) std::signal (signal, [] (int) { _exit (1); });
   #endif
}

/** JUCE takes each byte of an LV2 plugin's texts for a letter, which breaks every accent. */
juce::String readAgain (const juce::String& text)
{
    std::string bytes;
    for (auto c = text.getCharPointer(); ! c.isEmpty(); ++c)
    {
        if (*c > 0xff) return text;
        bytes += (char) *c;
    }

    return juce::CharPointer_UTF8::isValidString (bytes.c_str(), (int) bytes.size()) ? juce::String::fromUTF8 (bytes.c_str(), (int) bytes.size()) : text;
}

int processNumber()
{
   #if JUCE_WINDOWS
    return (int) GetCurrentProcessId();
   #else
    return (int) getpid();
   #endif
}

/** The connection only notices after seconds that nobody is at its other end. */
bool hasChildEnded (int number)
{
   #if JUCE_WINDOWS
    const auto process = OpenProcess (SYNCHRONIZE, FALSE, (DWORD) number);
    if (process == nullptr) return true;
    const bool hasEnded = WaitForSingleObject (process, 0) == WAIT_OBJECT_0;
    CloseHandle (process);
    return hasEnded;
   #else
    // Leaves it for JUCE to collect.
    siginfo_t info {};
    return waitid (P_PID, (id_t) number, &info, WEXITED | WNOHANG | WNOWAIT) != 0 || info.si_pid != 0;
   #endif
}

/** Ends the process if a plugin takes too long, for example because it asks for a license and waits. */
class Watchdog
{
public:
    explicit Watchdog (std::chrono::milliseconds limit)
        : thread ([this, limit]
        {
            std::unique_lock hold (mutex);
            if (! hasEnded.wait_for (hold, limit, [this] { return isDone; })) juce::Process::terminate();
        })
    {}

    ~Watchdog()
    {
        { const std::scoped_lock hold (mutex); isDone = true; }
        hasEnded.notify_all();
        thread.join();
    }

private:
    std::mutex mutex;
    std::condition_variable hasEnded;
    bool isDone = false;
    std::thread thread;
};

//==============================================================================
class ScanWorker final : public juce::ChildProcessWorker, private juce::AsyncUpdater, private juce::DeletedAtShutdown
{
public:
    explicit ScanWorker (const juce::String& commandLine)
        : pipe (commandLine.fromFirstOccurrenceOf (juce::String (commandLineId) + ":", false, false).upToFirstOccurrenceOf (" ", false, false)) {}

    ~ScanWorker() override                      { cancelPendingUpdate(); }

    void handleConnectionLost() override        { std::_Exit (0); }

    void handleConnectionMade() override
    {
        juce::XmlElement message (startedTag);
        message.setAttribute ("process", processNumber());
        message.setAttribute ("pipe", pipe);
        sendMessageToCoordinator (toMessage (message));
    }

private:
    const juce::String pipe;
    std::mutex mutex;
    std::vector<std::unique_ptr<juce::XmlElement>> waiting;
    std::map<juce::String, std::unique_ptr<juce::AudioPluginFormat>> formats;

    void handleMessageFromCoordinator (const juce::MemoryBlock& message) override
    {
        if (auto xml = juce::parseXML (message.toString()); xml != nullptr && xml->hasTagName (examineTag))
        {
            { const std::scoped_lock hold (mutex); waiting.push_back (std::move (xml)); }
            triggerAsyncUpdate();
        }
    }

    void handleAsyncUpdate() override
    {
        std::vector<std::unique_ptr<juce::XmlElement>> now;
        { const std::scoped_lock hold (mutex); now.swap (waiting); }
        for (auto& request : now) examine (*request);
    }

    void examine (const juce::XmlElement& request)
    {
        auto watchdog = std::make_shared<Watchdog> (std::chrono::milliseconds (request.getIntAttribute ("limit")));
        const auto file = request.getStringAttribute ("file");
        auto& format = formats[request.getStringAttribute ("format")];
        if (format == nullptr) format = createFormat (request.getStringAttribute ("format"));

        const auto look = [this, watchdog, file, id = request.getIntAttribute ("id"), examined = format.get()]
        {
            juce::OwnedArray<juce::PluginDescription> found;
            if (examined != nullptr) examined->findAllTypesForFile (found, file);
            juce::XmlElement answer (foundTag);
            answer.setAttribute ("id", id);
            if (examined != nullptr && found.isEmpty()) answer.setAttribute ("detail", whyNothingIn (*examined, file));
            for (auto* d : found)
            {
                if (d->pluginFormatName == "LV2") d->manufacturerName = readAgain (d->manufacturerName);
                answer.addChildElement (d->createXml().release());
            }

            sendMessageToCoordinator (toMessage (answer));
        };

        juce::PluginDescription description;
        description.fileOrIdentifier = file;

        // Audio Units of version 3 load while the message loop runs, so waiting for them here would last for ever.
        if (format != nullptr && format->requiresUnblockedMessageThreadDuringCreation (description)) std::thread (look).detach();
        else                                                                                        look();
    }
};
}

bool becomeScanProcess (const juce::String& commandLine)
{
    auto worker = std::make_unique<ScanWorker> (commandLine);
    if (! worker->initialiseFromCommandLine (commandLine, commandLineId)) return false;

    crashQuietly();
   #if JUCE_MAC
    juce::Process::setDockIconVisible (false);
   #endif

    worker.release();       // JUCE deletes it when the process ends
    return true;
}

//==============================================================================
class Examiner::Process final : private juce::ChildProcessCoordinator
{
public:
    ~Process() override
    {
       #if JUCE_WINDOWS
        // JUCE says goodbye to the other process. If that has crashed, the pipe first waits for somebody
        // else to connect, for all of its eight seconds, so somebody does.
        juce::NamedPipe listener;
        if (child != 0 && hasChildEnded (child)) listener.openExisting (pipe);
       #endif

        killWorkerProcess();
    }

    bool start()                            { return launchWorkerProcess (juce::File::getSpecialLocation (juce::File::currentExecutableFile), commandLineId, 0, 0); }

    Answer examine (const juce::String& format, const juce::String& file, std::chrono::milliseconds limit, const std::function<bool()>& shouldStop)
    {
        const int id = ++lastId;
        juce::XmlElement request (examineTag);
        request.setAttribute ("id", id);
        request.setAttribute ("format", format);
        request.setAttribute ("file", file);
        request.setAttribute ("limit", (int) limit.count() + 5000);       // only in case nobody here is left to end it
        if (! sendMessageToWorker (toMessage (request))) return { Outcome::crashed, {} };

        // While the computer sleeps the clock goes on, but the plugin doesn't.
        constexpr std::chrono::milliseconds pause (20), mostPerPause (200);
        std::chrono::milliseconds waited (0);
        std::unique_lock hold (mutex);

        for (;;)
        {
            if (answer != nullptr && answer->getIntAttribute ("id") == id) return read (*std::exchange (answer, nullptr));
            if (waited >= limit)                return { Outcome::hung, {} };
            if (isLost || (child != 0 && hasChildEnded (child))) return { Outcome::crashed, {} };
            if (shouldStop && shouldStop())     return { Outcome::stopped, {} };

            const auto before = std::chrono::steady_clock::now();
            news.wait_for (hold, pause);
            waited += std::min (mostPerPause, std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::steady_clock::now() - before));
        }
    }

private:
    std::mutex mutex;
    std::condition_variable news;
    std::unique_ptr<juce::XmlElement> answer;
    bool isLost = false;
    int lastId = 0, child = 0;
    juce::String pipe;

    static Answer read (const juce::XmlElement& xml)
    {
        Answer result;
        result.detail = xml.getStringAttribute ("detail");
        for (auto* e : xml.getChildIterator())
            if (juce::PluginDescription d; d.loadFromXml (*e)) result.found.push_back (d);
        return result;
    }

    void handleMessageFromWorker (const juce::MemoryBlock& message) override
    {
        auto xml = juce::parseXML (message.toString());
        if (xml == nullptr) return;

        {
            const std::scoped_lock hold (mutex);

            if (xml->hasTagName (startedTag))
            {
                child = xml->getIntAttribute ("process");
                pipe = xml->getStringAttribute ("pipe");
            }
            else if (xml->hasTagName (foundTag))
            {
                answer = std::move (xml);
            }
        }

        news.notify_all();
    }

    void handleConnectionLost() override
    {
        { const std::scoped_lock hold (mutex); isLost = true; }
        news.notify_all();
    }
};

Examiner::Examiner() = default;
Examiner::~Examiner() = default;

Examiner::Answer Examiner::examine (const juce::String& format, const juce::String& file, std::chrono::milliseconds limit, const std::function<bool()>& shouldStop)
{
    for (;;)
    {
        if (process == nullptr)
        {
            process = std::make_unique<Process>();
            hasExaminedOthers = false;
            if (! process->start()) { process.reset(); return { Outcome::notStarted, {} }; }
        }

        auto answer = process->examine (format, file, limit, shouldStop);
        if (answer.outcome == Outcome::examined) { hasExaminedOthers = true; return answer; }

        process.reset();
        if (answer.outcome != Outcome::crashed || ! hasExaminedOthers) return answer;
    }
}
}
