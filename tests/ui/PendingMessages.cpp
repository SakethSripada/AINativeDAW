#include "PendingMessages.h"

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
