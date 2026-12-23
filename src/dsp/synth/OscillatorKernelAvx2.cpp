#include "dsp/synth/OscillatorKernelLoop.h"

// CMake compiles this file for AVX2 on x86. Elsewhere it is never called.
namespace daw::dsp
{
OscillatorKernel avx2OscillatorKernel();
OscillatorKernel avx2OscillatorKernel()         { return addOscillator; }
}
