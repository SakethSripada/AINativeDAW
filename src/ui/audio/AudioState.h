#pragma once

#include "audio/FileAnalysis.h"
#include "model/AudioClips.h"
#include "ui/support/Snap.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** What the parts of the audio editor share: the clip, and its whole file laid out along the song. Places on
    the axis are times of the song counted from `base`, because a file can begin before the song does. */
struct AudioState
{
    static constexpr double finest = 2.0;                       // ticks per pixel
    static constexpr Ticks finestGrid = notation::ticksPerBeat / 8;

    TimeAxis axis;
    double scrollY = 0.0;                                       // nothing scrolls down, but every timeline has a height
    Ticks grid = adaptiveGrid;

    Workspace& workspace;
    int clip = 0;
    Ticks base = 0;                                             // of the song, a whole number of bars
    daw::audioclips::Reading reading;
    te::AudioFadeCurve::Type fadeInCurve = te::AudioFadeCurve::linear, fadeOutCurve = te::AudioFadeCurve::linear;
    double total = 0;                                           // seconds of the file
    std::vector<daw::audioclips::Timing::Line> file;            // all of it, by time in the song
    std::shared_ptr<const audio::FileAnalysis> analysis;        // null until it is known
    juce::String problem;                                       // why it never will be

    explicit AudioState (Workspace& w) : workspace (w) {}

    /** What the view keeps in place when the file moves along the song. */
    enum class Keep { song, sound };

    /** Reads the clip again. False if it is gone or its file can't be read. */
    bool read (int number, Keep);

    /** Has the file analyzed while the view is shown. True once something new is known. */
    bool listen();

    /** The clip that the editors show if it is audio, else null. */
    static const ClipItem* selectedClip (const Workspace&);

    const ClipItem* item() const                                { return workspace.scene.clip (clip); }

    /** Seconds are those of the file as the clip reads it, turned around if it is reversed. */
    double secondsAt (double place) const;
    double placeOf (double seconds) const;
    double xOf (double seconds) const                           { return (placeOf (seconds) - axis.origin) / axis.ticksPerPixel; }
    double secondsAtX (double x) const                          { return secondsAt (axis.origin + x * axis.ticksPerPixel); }

    /** The part of the file that is heard, or gone around. */
    std::pair<double, double> part() const;

    /** Attacks in seconds, as the clip reads the file. */
    std::vector<double> attacks() const;
    std::optional<double> attackNear (double seconds, double reachInPixels) const;

    /** The distance of the grid here, or 0. */
    Ticks step (juce::ModifierKeys mods = {}) const;

    /** To the nearest line of the song's grid. Both are places on the axis. */
    Ticks snapped (double place, juce::ModifierKeys) const;

    /** Of the file by itself: what was found if nobody has said it. */
    double tempo() const;

    /** How the clip will read its file once a beat is pinned: with the beats that were found if nobody has said its tempo. */
    daw::audioclips::Reading counted() const;

private:
    juce::File asked;                                           // the last one that was given to the analysis
};
}
