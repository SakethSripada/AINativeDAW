#include "PlayedNote.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
PlayedNote::PlayedNote (ShownDevice& d, float p) : DeviceDisplay (d), pitch (p) {}

std::vector<float> PlayedNote::levelsOf (const std::vector<float>& audio, std::size_t start)
{
    dsp::AlignedVector wave ((std::size_t) length), bins ((std::size_t) length);
    for (int i = 0; i < length; ++i)
        wave[(std::size_t) i] = audio[start + (std::size_t) i] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) length));
    fft.forward (wave.data(), bins.data());

    std::vector<float> levels ((std::size_t) length / 2);
    for (std::size_t i = 1; i < levels.size(); ++i)
        levels[i] = juce::Decibels::gainToDecibels (std::hypot (bins[2 * i], bins[2 * i + 1]) * 4.0f / (float) length, -120.0f);
    return levels;
}

void PlayedNote::valuesChanged()
{
    const auto* builtIn = device.builtIn();
    if (builtIn == nullptr || builtIn->type() == nullptr) return;

    if (spare == nullptr)
    {
        spare = builtIn->type()->create();
        spare->prepare ({ rate, 512 });
    }

    for (int i = 0; i < device.numParameters(); ++i) spare->setParameter ((std::size_t) i, device.value (i));
    spare->reset();

    std::vector<float> left ((std::size_t) (laterSeconds * rate) + (std::size_t) length + 512), right (left.size());
    const dsp::NoteEvent on { dsp::NoteEvent::Type::on, 0, 1, pitch, 0.8f };

    for (std::size_t start = 0; start + 512 <= left.size(); start += 512)
    {
        dsp::Block block { left.data() + start, right.data() + start, 512 };
        if (start == 0) block.events = { &on, 1 };
        spare->process (block);
    }

    attack = levelsOf (left, 0);
    later = levelsOf (left, (std::size_t) (laterSeconds * rate));
}

void PlayedNote::drawSpectrum (juce::Graphics& g, juce::Rectangle<float> area) const
{
    const FrequencyAxis axis { area.getWidth() };
    FrequencyAxis::drawGrid (g, area.toNearestInt());
    if (attack.empty()) return;

    const auto drawLines = [&] (const std::vector<float>& levels, juce::Colour tint, float thickness)
    {
        g.setColour (tint);
        const int width = juce::roundToInt (area.getWidth());

        // The loudest tone in every two pixels, if it stands out from what is around it.
        for (int x = 0; x < width; x += 2)
        {
            const auto binAt = [&] (float at) { return juce::jlimit (1, length / 2 - 2, (int) (axis.frequencyAt (at) * length / rate)); };
            const int from = binAt ((float) x), to = juce::jmax (from + 1, binAt ((float) x + 2.0f));
            float loudest = -120.0f;
            for (int i = from; i < to; ++i)
                if (levels[(std::size_t) i] >= levels[(std::size_t) i - 1] && levels[(std::size_t) i] > levels[(std::size_t) i + 1]) loudest = juce::jmax (loudest, levels[(std::size_t) i]);

            const float height = (loudest + 90.0f) / 90.0f * (area.getHeight() - 8.0f);
            if (height > 1.0f) g.fillRect (area.getX() + (float) x, area.getBottom() - height, thickness, height);
        }
    };

    drawLines (attack, color::text2.withAlpha (0.55f), 1.0f);
    drawLines (later, device.color(), 2.0f);
}
}
