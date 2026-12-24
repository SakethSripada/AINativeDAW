#include "WavetableView.h"
#include "dsp/devices/wavetable/Parameters.h"

namespace daw::ui
{
namespace wavetable = dsp::wavetable;

WavetableView::WavetableView (std::unique_ptr<ShownDevice> d)
    : SynthView (std::move (d), wavetable::parameterTable(), 440),
      oscillators { { "Oscillators", { { Icon::none, "Osc 1", "Oscillator 1", {} }, { Icon::none, "Osc 2", "Oscillator 2", {} }, { Icon::none, "Osc 3", "Oscillator 3", {} },
                                       { Icon::none, "Sample", "A recorded sound", {} }, { Icon::none, "Grains", "A recorded sound in grains", {} }, { Icon::none, "Sub, noise", "Sub and noise", {} } } }, {} }
{
    for (int i = 1; i <= wavetable::numOscillators; ++i) oscillators.pages.push_back (std::make_unique<OscillatorPage> (device, i));
    for (auto kind : { SoundDisplay::sample, SoundDisplay::grains }) oscillators.pages.push_back (std::make_unique<SoundPage> (device, kind));
    oscillators.pages.push_back (std::make_unique<SubAndNoisePage> (device));
    add (oscillators);
    attachKnobs();
}

void WavetableView::refresh()
{
    SynthView::refresh();
    oscillators.refresh();
}

void WavetableView::resized()
{
    SynthView::resized();
    oscillators.setBounds (ownArea());
}
}
