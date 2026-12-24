#pragma once

#include "dsp/impulse/Impulse.h"

namespace daw::devices
{
/** For dsp::ConvolutionDevice. Any thread but the audio thread. */
dsp::ImpulseAudio readImpulseFile (const std::string& path, std::string& error);
}
