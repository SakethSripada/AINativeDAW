#include "dsp/devices/fm/FmKernelLoop.h"

// CMake compiles this file for AVX2 on x86. Elsewhere it is never called.
namespace daw::dsp::fm
{
Kernels avx2Kernels();
Kernels avx2Kernels()           { return { renderPass, renderLoop, addRamped }; }
}
