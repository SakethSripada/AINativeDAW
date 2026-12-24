#include "EqSpectrum.h"
#include <cmath>

namespace daw::ui
{
EqSpectrum::EqSpectrum (ShownDevice& d) : device (d) {}

void EqSpectrum::listen (Line& line, const ShownDevice& to, bool toInput)
{
    if (line.tap == nullptr) line.tap = std::make_unique<TapReader> ([&to, toInput] () -> dsp::AudioTap*
    {
        auto* eq = to.processor<dsp::EqDevice>();
        return eq == nullptr ? nullptr : toInput ? &eq->inputTap() : &eq->outputTap();
    });
}

void EqSpectrum::stop()                                 { for (auto& l : lines) l.tap = nullptr; }

void EqSpectrum::compareWith (int number, juce::Colour trackColor)
{
    otherColor = trackColor;
    if (number == comparedDevice()) return;
    lines[2].tap = nullptr;
    lines[2].levels = quiet();
    other = number != 0 ? std::make_unique<ShownDevice> (device.workspace, number) : nullptr;
}

bool EqSpectrum::read (Line& line)
{
    if (line.tap == nullptr) return false;
    if (const double rate = device.sampleRate(); std::exchange (line.sampleRate, rate) != rate) line.analyzer.prepare (rate);

    const auto frames = line.tap->take();
    const bool hasNew = ! frames.empty();
    line.analyzer.push (frames);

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
    listen (lines[0], device, true);
    listen (lines[1], device, false);
    if (other != nullptr) listen (lines[2], *other, false);

    bool hasMoved = false;
    for (auto& l : lines) hasMoved = read (l) || hasMoved;
    return hasMoved;
}
}
