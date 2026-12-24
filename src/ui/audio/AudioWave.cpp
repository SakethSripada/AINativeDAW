#include "AudioWave.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
AudioWave::AudioWave (Workspace& w) : timeline (*this, axis, scrollY, 1.0, 1.0e9), workspace (w)
{
    setTitle ("Audio file");
    waveforms.onLoaded = [this] { updateLimits(); repaint(); };
    timeline.onMoved = [this] { repaint(); };
}

/** Another clip is shown whole; the same one stays where it was looked at. */
void AudioWave::setClip (const ClipItem* c)
{
    const int number = c != nullptr ? c->number : 0;
    if (std::exchange (shownClip, number) != number) length = 0.0;
    updateLimits();
    repaint();
}

void AudioWave::resized()       { updateLimits(); }

void AudioWave::updateLimits()
{
    const auto* c = clip();
    const auto entry = c != nullptr && c->audio ? waveforms.get (c->audio->file) : Waveforms::Entry();
    if (entry.waveform == nullptr || getWidth() <= 0) return;

    auto& view = timeline.view;
    const double total = entry.waveform->seconds() * ticksPerSecond, whole = total / getWidth();
    const bool isWhole = std::exchange (length, total) != total || axis.ticksPerPixel >= view.coarsest;
    view.finest = std::min (whole, 8.0);
    view.coarsest = whole;
    view.end = ViewMotion::End { total, 0.0, (double) getWidth() };
    if (isWhole) view.set (0.0, whole, 0.0);
    else if (! view.isMoving()) view.stop();        // within the new limits
}

std::optional<double> AudioWave::placeInFile() const
{
    const auto* c = clip();
    const auto now = workspace.transport.position();
    if (c == nullptr || ! c->audio || now < c->start || now >= c->end()) return {};
    const auto& lines = c->audio->lines;
    const auto after = std::upper_bound (lines.begin(), lines.end(), now, [] (Ticks t, auto& line) { return t < line.at; });
    if (after == lines.begin()) return {};
    const auto& line = *std::prev (after);
    return (line.seconds + line.perTick * (double) (now - line.at)) * ticksPerSecond;
}

void AudioWave::frame (double seconds)
{
    const auto placeOf = [this] { const auto at = placeInFile(); return at ? std::optional ((*at - axis.origin) / axis.ticksPerPixel) : std::nullopt; };
    timeline.follow (placeOf(), workspace.transport.isPlaying());
    timeline.frame (seconds);

    const auto place = placeOf();
    const int x = place ? juce::roundToInt (*place) : -1;
    if (x == playheadX) return;
    repaint (playheadX - 1, 0, 4, getHeight());
    playheadX = x;
    repaint (playheadX - 1, 0, 4, getHeight());
}

void AudioWave::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    drawSunk (g, area, size::radiusControl);
    const auto* c = clip();
    if (c == nullptr || ! c->audio) return;
    const auto& audio = *c->audio;
    const auto entry = waveforms.get (audio.file);

    if (entry.waveform == nullptr)
    {
        g.setColour (colour::text2);
        const bool isLoading = entry.state == Waveforms::State::loading;
        return drawText (g, isLoading ? "Reading the file" : "The file is missing or can't be read. Use Replace to find it", TextStyle::body, getLocalBounds(), juce::Justification::centred);
    }

    const auto& waveform = *entry.waveform;
    const double total = waveform.seconds();
    const auto secondsAt = [&] (int x) { return (axis.origin + x * axis.ticksPerPixel) / ticksPerSecond; };
    const auto* track = workspace.scene.track (c->owner);

    // A clip that loops goes over parts of the file more than once.
    std::vector<bool> isPlayed ((std::size_t) getWidth(), false);

    for (std::size_t i = 0; i < audio.lines.size(); ++i)
    {
        const auto& line = audio.lines[i];
        const auto until = i + 1 < audio.lines.size() ? audio.lines[i + 1].at : c->end();
        const auto columnOf = [&] (double seconds) { return juce::roundToInt (juce::jlimit (0.0, (double) getWidth(), (seconds * ticksPerSecond - axis.origin) / axis.ticksPerPixel)); };
        for (int x = columnOf (line.seconds), end = columnOf (line.seconds + line.perTick * (double) (until - line.at)); x < end; ++x) isPlayed[(std::size_t) x] = true;
    }

    const auto visible = g.getClipBounds();
    juce::RectangleList<float> on, off;

    for (int x = juce::jmax (0, visible.getX()); x < juce::jmin (getWidth(), visible.getRight()); ++x)
    {
        const double at = secondsAt (x), next = secondsAt (x + 1);
        if (at >= total) break;
        const auto peak = audio.reversed ? waveform.between (total - next, total - at) : waveform.between (at, next);
        const float half = area.getHeight() / 2.0f - 3.0f;
        const float top = (float) peak.high / 127.0f * half, bottom = (float) peak.low / 127.0f * half;

        (isPlayed[(std::size_t) x] ? on : off).addWithoutMerging ({ (float) x, area.getCentreY() - top - 0.25f, 1.0f, juce::jmax (0.5f, top - bottom + 0.5f) });
    }

    g.setColour (colour::thumb);
    g.fillRectList (off);
    g.setColour (track != nullptr ? track->colour : colour::text);
    g.fillRectList (on);

    if (playheadX >= 0)
    {
        g.setColour (colour::select);
        g.fillRect ((float) playheadX, 2.0f, 1.5f, area.getHeight() - 4.0f);
    }
}

Hint AudioWave::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (length <= 0.0) return { "Audio file", {} };
    return { juce::String ((axis.origin + p.x * axis.ticksPerPixel) / ticksPerSecond, 2) + " s", { { "Wheel", "Scroll" }, { "Ctrl wheel", "Zoom" }, { "Drag", "Scroll" } } };
}
}
