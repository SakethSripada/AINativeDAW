#include "dsp/core/CpuFeatures.h"
#include "dsp/delay/LaneKernelLoop.h"

namespace daw::dsp
{
LaneKernels avx2LaneKernels();

LaneKernels LaneKernels::baseline()     { return { lanes::rotate, lanes::crossfade, lanes::interpolate }; }
LaneKernels LaneKernels::fastest()      { return hasAvx2() ? avx2LaneKernels() : baseline(); }
}
