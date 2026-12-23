#include <catch2/catch_session.hpp>
#include <juce_gui_basics/juce_gui_basics.h>

// The engine expects a JUCE message manager on the main thread.
int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI juce;
    return Catch::Session().run (argc, argv);
}
