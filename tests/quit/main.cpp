#include "dsp/devices/convolution/ConvolutionDevice.h"
#include "dsp/synth/FactorySounds.h"
#include "dsp/synth/FactoryTables.h"
#include <chrono>
#include <cstdlib>
#include <thread>

/** Ends while workers still make spaces, sounds and tables, which must not need anything that has gone by then.
    The argument is how many milliseconds they get. */
int main (int argc, char** argv)
{
    using namespace daw::dsp;
    const int milliseconds = argc > 1 ? std::atoi (argv[1]) : 0;

    ConvolutionDevice device;
    device.prepare ({ 48000, 512 });
    device.setParameter (ConvolutionParameters::size, 60.0f + (float) (milliseconds % 40));
    (void) FactorySounds::shared().soundIfReady (0);
    (void) FactoryTables::shared().tableIfReady (0);
    std::this_thread::sleep_for (std::chrono::milliseconds (milliseconds));
    return 0;
}
