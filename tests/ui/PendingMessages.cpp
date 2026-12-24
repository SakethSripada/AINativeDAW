#include "PendingMessages.h"
#include <chrono>
#include <thread>

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>

void daw::test::handlePendingMessages()
{
    while (CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0, true) == kCFRunLoopRunHandledSource) {}
}
#else
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }

void daw::test::handlePendingMessages()
{
    while (juce::detail::dispatchNextMessageOnSystemQueue (true)) {}
}
#endif

void daw::test::handleMessagesFor (int milliseconds)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds (milliseconds);
    do
    {
        handlePendingMessages();
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    }
    while (std::chrono::steady_clock::now() < end);
}

bool daw::test::handleMessagesUntil (const std::function<bool()>& hasHappened)
{
    for (int waited = 0; waited < 10000 && ! hasHappened(); waited += 20) handleMessagesFor (20);
    return hasHappened();
}
