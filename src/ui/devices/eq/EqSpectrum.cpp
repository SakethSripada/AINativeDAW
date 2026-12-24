#include "EqSpectrum.h"

namespace daw::ui
{
void EqSpectrum::setActive (bool shouldBeActive)
{
    if (std::exchange (isActive, shouldBeActive) == shouldBeActive) return;
    if (shouldBeActive) return;                         // connected by the next update

    // The device may be gone by now, and its taps with it.
    if (device.processor<dsp::EqDevice>() != nullptr) { connect (lines[0], nullptr); connect (lines[1], nullptr); }
    if (other != nullptr && other->processor<dsp::EqDevice>() != nullptr) connect (lines[2], nullptr);
    for (auto& l : lines) l.tap = nullptr;
}

void EqSpectrum::compareWith (int number)
{
    if (number == comparedDevice()) return;
    if (other != nullptr && other->processor<dsp::EqDevice>() != nullptr) connect (lines[2], nullptr);
    lines[2].tap = nullptr;
    lines[2].levels = quiet();
    other = number != 0 ? std::make_unique<ShownDevice> (device.workspace, number) : nullptr;
}

void EqSpectrum::connect (Line& line, dsp::AudioTap* tap)
{
    if (line.tap == tap) return;
    if (line.tap != nullptr) line.tap->setActive (false);
    line.tap = tap;
    if (tap != nullptr) tap->setActive (true);
}

bool EqSpectrum::read (Line& line)
{
    if (line.tap == nullptr) return false;
    if (const double rate = device.sampleRate(); std::exchange (line.sampleRate, rate) != rate) line.analyzer.prepare (rate);

    frames.resize (4096);
    bool hasNew = false;
    while (const auto count = line.tap->take (frames))
    {
        line.analyzer.push ({ frames.data(), count });
        hasNew = true;
        if (count < frames.size()) break;
    }

    // When playback stops nothing arrives, so the line falls by itself instead of staying.
    const auto now = line.analyzer.levels();
    bool hasMoved = false;

    for (std::size_t i = 0; i < line.levels.size(); ++i)
    {
        const float next = juce::jmax (floor, hasNew ? now[i] : line.levels[i] - 1.5f);
        if (std::abs (next - line.levels[i]) < 0.2f && next > floor) continue;
        hasMoved = hasMoved || next != line.levels[i];
        line.levels[i] = next;
    }

    return hasMoved;
}

bool EqSpectrum::update()
{
    if (! isActive) return false;

    // Undo can replace a device. The taps of the old one went with it.
    const auto follow = [this] (Line& line, dsp::AudioTap* tap)
    {
        if (line.tap != tap || (tap != nullptr && ! tap->isActive())) line.tap = nullptr;
        connect (line, tap);
    };

    auto* own = device.processor<dsp::EqDevice>();
    auto* compared = other != nullptr ? other->processor<dsp::EqDevice>() : nullptr;
    follow (lines[0], own != nullptr ? &own->inputTap() : nullptr);
    follow (lines[1], own != nullptr ? &own->outputTap() : nullptr);
    follow (lines[2], compared != nullptr ? &compared->outputTap() : nullptr);

    bool hasMoved = false;
    for (auto& l : lines) hasMoved = read (l) || hasMoved;
    return hasMoved;
}
}
