#include "dsp/devices/wavetable/FilterKernelLoop.h"

// CMake compiles this file for AVX2 on x86. Elsewhere it is never called.
namespace daw::dsp::wavetable
{
FilterKernel avx2FilterKernel();
FilterKernel avx2FilterKernel()     { return runFilter; }
}
