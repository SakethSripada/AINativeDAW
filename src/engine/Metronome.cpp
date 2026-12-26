#include "Metronome.h"

namespace daw::metronome
{
namespace te = tracktion;

namespace
{
constexpr std::array gains { 0.3f, 0.6f, 1.0f };
}

juce::AudioBuffer<float> makeClick (bool isFirstOfBar, double sampleRate)
{
    constexpr double length = 0.06, attack = 0.0006, decay = 0.011;
    const double pitch = isFirstOfBar ? 1760.0 : 1174.66;

    juce::AudioBuffer<float> click (2, juce::roundToInt (length * sampleRate));

    for (int n = 0; n < click.getNumSamples(); ++n)
    {
        const double t = n / sampleRate, phase = juce::MathConstants<double>::twoPi * pitch * t;
        const double level = std::min (1.0, t / attack) * std::exp (-t / decay) * std::min (1.0, (length - t) / 0.01);

        // A little of the third harmonic, gone sooner, makes it cut through a mix like a block of wood.
        const auto value = (float) (level * (std::sin (phase) + 0.35 * std::exp (-t / 0.003) * std::sin (3.0 * phase)));
        for (int c = 0; c < 2; ++c) click.setSample (c, n, value);
    }

    click.applyGain (peak / click.getMagnitude (0, click.getNumSamples()));
    return click;
}

Volume volume (te::Engine& engine)
{
    const float gain = engine.getPropertyStorage().getProperty (te::SettingID::lastClickTrackLevel, gains[1]);
    const auto closest = std::ranges::min_element (gains, {}, [&] (float g) { return std::abs (g - gain); });
    return (Volume) (closest - gains.begin());
}

void setVolume (te::Edit& edit, Volume v)       { edit.setClickTrackVolume (gains[(std::size_t) v]); }

void applyVolume (te::Edit& edit)               { setVolume (edit, volume (edit.engine)); }
}
