#include "dsp/devices/fm/FmKernel.h"
#include "dsp/core/CpuFeatures.h"
#include "dsp/devices/fm/FmKernelLoop.h"

namespace daw::dsp::fm
{
Kernels avx2Kernels();

Kernels baselineKernels()       { return { renderPass, renderLoop, addRamped }; }
Kernels fastestKernels()        { return hasAvx2() ? avx2Kernels() : baselineKernels(); }
}
