#include "AudioState.h"
#include "commands/WarpCommands.h"
#include "model/Clips.h"

namespace daw::ui
{
using daw::audioclips::Timing;

bool AudioState::read (int number, Keep keep)
{
    const bool isOther = std::exchange (clip, number) != number;
    const auto found = daw::clips::find (workspace.session.project(), number);
    if (found.audio == nullptr || item() == nullptr || ! item()->audio) { file.clear(); return false; }

    const double held = file.empty() ? 0.0 : secondsAt (axis.origin);
    const auto baseBefore = base;
    reading = daw::audioclips::readingOf (*found.audio);
    fadeInCurve = found.audio->getFadeInType();
    fadeOutCurve = found.audio->getFadeOutType();
    total = daw::audioclips::fileSeconds (*found.audio);
    file = total > 0 ? daw::audioclips::timingOf (*found.audio).wholeFile() : std::vector<Timing::Line>();

    // The file can have been replaced, by another one or by another recording with its name.
    analysis = audio::knownAnalysis (daw::audioclips::fileOf (*found.audio));
    if (isOther || analysis != nullptr || item()->audio->file != asked) { problem.clear(); asked = juce::File(); }
    if (file.empty()) return false;

    // One more bar than the file needs, so that there is room to scroll before it.
    const auto& bars = workspace.scene.bars();
    const auto bar = bars.changes().front().meter.bar(), first = file.front().at;
    base = snap::down (first, bar) - bar;
    if (base > 0) base = bars.snapDown (base, bar);

    if (! isOther) axis.origin = std::max (0.0, keep == Keep::sound ? placeOf (held) : axis.origin + (double) (baseBefore - base));
    return true;
}

bool AudioState::listen()
{
    if (analysis != nullptr || problem.isNotEmpty() || file.empty() || item() == nullptr) return false;
    const auto source = item()->audio->file;
    if (std::exchange (asked, source) != source) audio::analyzeSoon (source);
    analysis = audio::knownAnalysis (source);
    if (analysis == nullptr) problem = audio::knownProblem (source);
    return analysis != nullptr || problem.isNotEmpty();
}

const ClipItem* AudioState::selectedClip (const Workspace& w)
{
    const auto& clips = w.selection.clips();
    const auto* clip = clips.size() == 1 ? w.scene.clip (clips.front()) : nullptr;
    return clip != nullptr && clip->audio ? clip : nullptr;
}

double AudioState::secondsAt (double place) const
{
    if (file.empty()) return 0;
    const double at = place + (double) base;
    const auto after = std::upper_bound (file.begin() + 1, file.end(), at, [] (double t, auto& line) { return t < (double) line.at; });
    const auto& line = *std::prev (after);
    return line.seconds + (at - (double) line.at) * line.perTick;
}

double AudioState::placeOf (double seconds) const
{
    if (file.empty()) return 0;
    const auto after = std::upper_bound (file.begin() + 1, file.end(), seconds, [] (double s, auto& line) { return s < line.seconds; });
    const auto& line = *std::prev (after);
    return (double) (line.at - base) + (seconds - line.seconds) / line.perTick;
}

std::pair<double, double> AudioState::part() const
{
    if (reading.loops) return daw::audioclips::loopOf (reading, total);
    const auto* c = item();
    return { reading.offset, c != nullptr ? std::min (total, secondsAt ((double) (c->end() - base))) : total };
}

std::vector<double> AudioState::attacks() const
{
    if (analysis == nullptr) return {};
    auto list = analysis->attacks;
    if (! reading.reversed) return list;
    for (auto& a : list) a = total - a;
    std::ranges::reverse (list);
    return list;
}

std::optional<double> AudioState::attackNear (double seconds, double reach) const
{
    std::optional<double> best;
    double least = reach;
    for (double a : attacks())
        if (const double away = std::abs (xOf (a) - xOf (seconds)); away < least) { least = away; best = a; }
    return best;
}

Ticks AudioState::step (juce::ModifierKeys mods) const
{
    return mods.isAltDown() ? 0 : gridAt (grid, axis, workspace.scene.bar(), finestGrid);
}

Ticks AudioState::snapped (double place, juce::ModifierKeys mods) const
{
    const auto at = (Ticks) std::llround (place) + base, by = step (mods);
    if (by <= 0) return at - base;
    return (at >= 0 ? workspace.scene.bars().snap (at, by) : snap::nearest (at, by)) - base;
}

daw::audioclips::Reading AudioState::counted() const
{
    const auto found = daw::clips::find (workspace.session.project(), clip);
    return reading.isTempoAssumed && analysis != nullptr && found.audio != nullptr ? commands::withFoundBeats (workspace.session.project(), *found.audio, reading) : reading;
}

double AudioState::tempo() const
{
    return reading.isTempoAssumed && analysis != nullptr && analysis->tempo > 0 ? analysis->tempo : reading.fileTempo;
}
}
