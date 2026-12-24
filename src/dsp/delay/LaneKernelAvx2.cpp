#include "dsp/delay/LaneKernelLoop.h"

// CMake compiles this file for AVX2 on x86. Elsewhere it is never called.
namespace daw::dsp
{
LaneKernels avx2LaneKernels();
LaneKernels avx2LaneKernels()           { return { lanes::rotate, lanes::crossfade, lanes::interpolate }; }
}
