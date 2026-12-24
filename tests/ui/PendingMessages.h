#pragma once

namespace daw::test
{
/** Handles the messages that wait. JUCE runs a message loop once or not at all, but slices and samples arrive as messages. */
void handlePendingMessages();

/** The same for a while, for what timers and other threads bring about. */
void handleMessagesFor (int milliseconds);
}
