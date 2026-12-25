#include "CrashNote.h"
#include <array>
#include <atomic>
#include <cstring>

#if JUCE_WINDOWS
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>
#else
 #include <csignal>
 #include <dlfcn.h>
 #include <execinfo.h>
 #include <fcntl.h>
 #include <unistd.h>
#endif

namespace daw::plugins::crashnote
{
namespace
{
constexpr std::array endings { ".vst3", ".component", ".clap", ".lv2" };
constexpr int deepest = 64, longest = 2048;
constexpr const char* namesOfNotes = "crashed-*.txt";

std::atomic_flag isWriting = ATOMIC_FLAG_INIT;

/** Where the plugin's own part of a path ends, or 0. A folder that is only called ".clap" is a place for plugins.
    Nothing here may allocate or lock: the crash may have happened while either was done. */
std::size_t endOfPlugin (const char* file)
{
    const auto isBetween = [] (char c) { return c == 0 || c == '/' || c == '\\'; };
    for (const char* ending : endings)
        for (const auto* at = std::strstr (file, ending); at != nullptr; at = std::strstr (at + 1, ending))
            if (const auto* end = at + std::strlen (ending); at != file && ! isBetween (at[-1]) && isBetween (*end)) return (std::size_t) (end - file);
    return 0;
}

/** Goes from the crash outward to the first code that is a plugin's or ours; the system's own in between says nothing.
    It starts with ours, which looks into this, up to where the system called it. */
template <class FileOf>
bool findPlugin (void* const* frames, int count, bool startsWithOurs, FileOf&& fileOf, char* file)
{
    bool isBeforeCrash = startsWithOurs;
    for (int i = 0; i < count; ++i)
    {
        const bool isOurs = fileOf (frames[i], file);
        if (isBeforeCrash) { if (isOurs) continue; isBeforeCrash = false; }
        if (isOurs) return false;
        if (endOfPlugin (file) > 0) return true;
    }
    return false;
}

#if JUCE_WINDOWS
wchar_t path[longest];
HMODULE ourselves = nullptr;
LPTOP_LEVEL_EXCEPTION_FILTER former = nullptr;

bool fileOf (void* address, char* file)
{
    file[0] = 0;
    HMODULE module = nullptr;
    if (! GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR) address, &module)) return false;
    wchar_t wide[longest];
    const auto length = GetModuleFileNameW (module, wide, longest);
    if (length == 0 || length >= longest || WideCharToMultiByte (CP_UTF8, 0, wide, -1, file, longest, nullptr, nullptr) == 0) file[0] = 0;
    return module == ourselves;
}

LONG WINAPI crashed (EXCEPTION_POINTERS* e)
{
    if (! isWriting.test_and_set())
    {
        static char file[longest];
        void* frames[deepest];
        const int count = CaptureStackBackTrace (0, deepest, frames, nullptr);
        if (findPlugin (&e->ExceptionRecord->ExceptionAddress, 1, false, fileOf, file) || findPlugin (frames, count, true, fileOf, file))
            if (const auto note = CreateFileW (path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr); note != INVALID_HANDLE_VALUE)
            {
                DWORD written = 0;
                WriteFile (note, file, (DWORD) std::strlen (file), &written, nullptr);
                CloseHandle (note);
            }
    }

    return former != nullptr ? former (e) : EXCEPTION_CONTINUE_SEARCH;
}
#else
constexpr std::array signals { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
char path[longest];
const void* ourselves = nullptr;
std::array<struct sigaction, signals.size()> former {};

bool fileOf (void* address, char* file)
{
    file[0] = 0;
    Dl_info info {};
    if (dladdr (address, &info) == 0 || info.dli_fname == nullptr) return false;
    std::strncpy (file, info.dli_fname, longest - 1);
    file[longest - 1] = 0;
    return info.dli_fbase == ourselves;
}

void crashed (int number, siginfo_t*, void*)
{
    if (! isWriting.test_and_set())
    {
        static char file[longest];
        void* frames[deepest];
        const int count = backtrace (frames, deepest);
        if (findPlugin (frames, count, true, fileOf, file))
            if (const int note = open (path, O_WRONLY | O_CREAT | O_TRUNC, 0600); note >= 0)
            {
                [[maybe_unused]] const auto written = write (note, file, std::strlen (file));
                close (note);
            }
    }

    // The fault happens again when this returns, and then the system deals with it.
    for (std::size_t i = 0; i < signals.size(); ++i) if (signals[i] == number) sigaction (number, &former[i], nullptr);
    if (number == SIGABRT) raise (number);
}
#endif
}

void watch (const juce::File& folder)
{
    if (! folder.createDirectory()) return;
    const auto note = folder.getChildFile ("crashed-" + juce::Uuid().toString() + ".txt").getFullPathName();

   #if JUCE_WINDOWS
    if (note.length() >= longest) return;
    note.copyToUTF16 (reinterpret_cast<juce::CharPointer_UTF16::CharType*> (path), sizeof (path));
    ourselves = GetModuleHandleW (nullptr);
    former = SetUnhandledExceptionFilter (crashed);
   #else
    if (note.getNumBytesAsUTF8() >= (std::size_t) longest) return;
    note.copyToUTF8 (path, sizeof (path));
    Dl_info info {};
    if (dladdr (reinterpret_cast<void*> (&crashed), &info) != 0) ourselves = info.dli_fbase;

    // The first look at a stack loads a library, which must not wait for a crash.
    void* frames[4];
    backtrace (frames, 4);

    struct sigaction action {};
    action.sa_sigaction = crashed;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset (&action.sa_mask);
    for (std::size_t i = 0; i < signals.size(); ++i) sigaction (signals[i], &action, &former[i]);
   #endif
}

juce::StringArray take (const juce::File& folder)
{
    juce::StringArray found;
    for (auto& note : folder.findChildFiles (juce::File::findFiles, false, namesOfNotes))
    {
        const auto file = note.loadFileAsString().trim();
        if (note.deleteFile() && file.isNotEmpty()) found.addIfNotAlreadyThere (file);
    }
    return found;
}

juce::String pluginOf (const juce::String& file)
{
    const auto* text = file.toRawUTF8();
    return juce::String::fromUTF8 (text, (int) endOfPlugin (text));
}
}
