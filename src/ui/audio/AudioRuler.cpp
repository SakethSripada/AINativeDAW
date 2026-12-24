#include "AudioRuler.h"
#include "ui/audio/AudioDrags.h"
#include "ui/support/TimeText.h"
#include "ui/support/timeline/OwnDrag.h"

namespace daw::ui
{
AudioRuler::AudioRuler (AudioCanvas& c) : canvas (c)
{
    setOpaque (true);
    setTitle ("Bars of the song");
}

void AudioRuler::setPlayhead (int x)
{
    if (x == playheadX) return;
    repaint (playheadX - 7, 0, 15, getHeight());
    playheadX = x;
    repaint (playheadX - 7, 0, 15, getHeight());
}

void AudioRuler::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    const auto& state = canvas.state;
    const float height = (float) getHeight();
    g.fillAll (color::recess);
    if (state.file.empty()) return;

    const auto& bars = state.workspace.scene.bars();
    const auto bar = state.workspace.scene.bar();
    int labelStep = 1;
    while (state.axis.pixels (labelStep * bar) < 60.0) labelStep *= 2;
    const bool showsBeats = state.axis.pixels (notation::ticksPerBeat) >= 14.0, labelsBeats = state.axis.pixels (notation::ticksPerBeat) >= 52.0;

    const auto last = state.axis.toTicks (visible.getRight()) + state.base;
    for (int number = bars.barAt (std::max<Ticks> (0, state.axis.toTicks (visible.getX() - 60) + state.base)); bars.startOf (number) <= last; ++number)
    {
        const auto start = bars.startOf (number);
        const bool isLabeled = (number - 1) % labelStep == 0;
        const auto line = [&] (Ticks t, float length, juce::Colour c) { g.setColour (c); g.fillRect ((float) state.axis.pixelAt (t - state.base), height - length, 1.0f, length); };
        line (start, isLabeled ? height - 9.0f : 5.0f, isLabeled ? color::thumb : color::outline);
        const auto label = [&] (Ticks t, juce::Colour c) { g.setColour (c); drawText (g, barText (bars, t), TextStyle::small, { state.axis.pixelAt (t - state.base) + 5, getHeight() - 21, 46, 12 }); };
        if (isLabeled) label (start, color::text2);

        if (showsBeats)
            for (Ticks t = start + notation::ticksPerBeat; t < bars.startOf (number + 1); t += notation::ticksPerBeat)
            {
                line (t, 6.0f, color::outline);
                if (labelsBeats) label (t, color::text3);
            }
    }

    // There is no song before bar 1.
    if (state.base < 0)
    {
        g.setColour (color::ground.withAlpha (0.45f));
        g.fillRect (0, 0, juce::roundToInt (state.axis.toX (-state.base)), getHeight());
    }

    if (playheadX >= 0)
    {
        juce::Path head;
        head.addTriangle ((float) playheadX - 5.0f, height - 9.0f, (float) playheadX + 6.5f, height - 9.0f, (float) playheadX + 0.75f, height - 1.0f);
        g.setColour (color::select);
        g.fillPath (head);
    }
}

void AudioRuler::locate (const juce::MouseEvent& e)
{
    const auto& state = canvas.state;
    const auto step = std::min (state.step (e.mods), notation::ticksPerBeat);
    const auto at = songTime (state, state.axis.origin + e.position.x * state.axis.ticksPerPixel);
    state.workspace.transport.setPosition (step > 0 ? state.workspace.scene.bars().snap (at, step) : at);
}

void AudioRuler::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || canvas.state.file.empty() || canvas.timeline.current() != nullptr) return;
    canvas.timeline.press (std::make_unique<OwnDrag> (OwnDrag::Parts { [this] (const juce::MouseEvent& at) { locate (at); }, [] {}, [] {}, [] { return CanvasDrag::Edges::sideways; } }), e);
}

Hint AudioRuler::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const auto& state = canvas.state;
    if (state.file.empty()) return {};
    return { "Bar " + barText (state.workspace.scene, songTime (state, state.axis.origin + p.x * state.axis.ticksPerPixel)), { { "Click", "Play from here" }, { "Drag", "Move the playhead" }, { "Ctrl wheel", "Zoom" } } };
}
}
