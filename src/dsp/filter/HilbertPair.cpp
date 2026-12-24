#include "HilbertPair.h"
#include "dsp/resample/HalfbandDesign.h"

namespace daw::dsp
{
void HilbertPair::prepare (double sampleRate)
{
    // A half-band filter splits the spectrum at a quarter of the sample rate. Turned round by
    // that quarter, it splits positive from negative frequencies instead.
    const auto coefficients = designHalfbandIir (0.25 - 10.0 / sampleRate, 65.0, 16);
    sections.clear();

    for (std::size_t i = 0; i + 1 < coefficients.size(); i += 2)
        sections.push_back ({ Double2 (coefficients[i], coefficients[i + 1]), {}, {} });

    reset();
}

void HilbertPair::reset()
{
    for (auto& s : sections)
    {
        s.inputs = {};
        s.outputs = {};
    }

    previous = 0;
    turn = 0;
}
}
