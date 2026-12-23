#include "plugins/PluginLibrary.h"
#include <catch2/catch_session.hpp>

// The engine expects a JUCE message manager on the main thread.
int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juce;

    if (daw::plugins::startScanProcess (juce::StringArray (argv + 1, argc - 1).joinIntoString (" ")))
    {
        juce::MessageManager::getInstance()->runDispatchLoop();
        return 0;
    }

    return Catch::Session().run (argc, argv);
}
