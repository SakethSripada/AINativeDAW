#include "NotesPlace.h"

namespace daw::ui
{
namespace
{
constexpr double leastStep = 14.0, rightMargin = 40.0;
constexpr int air = 2;                                  // rows above and below all notes

double centered (const NotesToShow& s, int pitch)
{
    while (! s.rows.isShown (pitch) && pitch > 0) --pitch;
    return s.rows.yOf (pitch) + (s.rows.height - s.height) / 2.0;
}

double limited (const NotesToShow& s, double y)        { return juce::jlimit (0.0, juce::jmax (0.0, (double) (s.rows.totalHeight() - s.height)), y); }

std::vector<int> pitchesOf (const NoteList& list, const PitchRows& rows, const TimeAxis& axis, int width)
{
    std::vector<int> inView, all;
    for (auto& n : list)
    {
        if (! rows.isShown (n.pitch)) continue;
        all.push_back (n.pitch);
        if (axis.toX (n.start) < width && axis.toX (n.start + n.length) > 0.0) inView.push_back (n.pitch);
    }

    auto& found = inView.empty() ? all : inView;
    std::sort (found.begin(), found.end());
    return found;
}

/** All of these pitches if they fit, or else the middle one. */
double heightFor (const NotesToShow& s, const std::vector<int>& pitches)
{
    const auto [low, high] = std::pair (pitches.front(), pitches.back());
    const bool allFit = s.rows.isShown (low) && s.rows.isShown (high) && s.rows.yOf (low) - s.rows.yOf (high) + (1 + 2 * air) * s.rows.height <= s.height;
    return limited (s, allFit ? (centered (s, low) + centered (s, high)) / 2.0 : centered (s, pitches[pitches.size() / 2]));
}
}

TimeRange wholeOf (const NotesToShow& s)
{
    const auto whole = std::max (s.length, s.bar);
    return { 0, std::max (whole, std::min (s.end, whole + whole / 4)) };
}

NotesPlace placeToFit (const NotesToShow& s, TimeRange time, const NoteList& notes)
{
    NotesPlace place = placeFor (s);
    place.axis.fit (time.start, time.end, juce::jmax (50.0, s.width - rightMargin), NotesState::finest, NotesState::coarsest);
    if (const auto pitches = pitchesOf (notes, s.rows, place.axis, s.width); ! pitches.empty()) place.scrollY = heightFor (s, pitches);
    return place;
}

NotesPlace placeFor (const NotesToShow& s)
{
    NotesPlace place;
    auto& axis = place.axis;
    const double room = juce::jmax (50.0, s.width - rightMargin), coarsest = (double) s.step / leastStep;
    const auto whole = std::max (s.length, s.bar);

    // A little of the repeats shows that they are there.
    axis.ticksPerPixel = std::max (NotesState::finest, (double) wholeOf (s).end / room);
    if (axis.ticksPerPixel > coarsest) axis.ticksPerPixel = std::max (NotesState::finest, (double) whole / room);

    const bool fits = axis.ticksPerPixel <= coarsest;
    if (! fits) axis.ticksPerPixel = coarsest;

    if (s.at && (! fits || axis.toX (*s.at) >= s.width))    axis.origin = std::max (0.0, (double) snap::down (*s.at, s.bar) - 0.25 * s.width * axis.ticksPerPixel);
    else if (! fits && ! s.notes.empty())                   axis.origin = (double) snap::down (s.notes.front().start, s.bar);

    auto pitches = pitchesOf (s.notes, s.rows, axis, s.width);
    if (pitches.empty() && s.others != nullptr)
    {
        NoteList all;
        for (auto& [track, list] : *s.others) all.insert (all.end(), list.begin(), list.end());
        pitches = pitchesOf (all, s.rows, axis, s.width);
    }
    if (pitches.empty()) pitches.push_back (s.root);

    place.scrollY = heightFor (s, pitches);
    return place;
}

std::pair<int, int> notesBeyond (const NotesToShow& s, NotesPlace now)
{
    std::pair<int, int> count;
    for (auto& n : s.notes)
    {
        if (! s.rows.isShown (n.pitch)) continue;
        const double y = s.rows.yOf (n.pitch) - now.scrollY;
        if (y + s.rows.height <= 1.0) ++count.first;
        else if (y >= s.height - 1.0) ++count.second;
    }
    return count;
}

NotesPlace placeBeyond (const NotesToShow& s, NotesPlace now, bool above)
{
    const Note* closest = nullptr;
    const double middle = now.axis.toTicks (s.width / 2.0);
    const auto distance = [&] (const Note& n) { return std::abs ((double) n.start - middle); };

    for (auto& n : s.notes)
    {
        const double y = s.rows.yOf (n.pitch) - now.scrollY;
        if (! s.rows.isShown (n.pitch) || (above ? y + s.rows.height > 1.0 : y < s.height - 1.0)) continue;
        const bool isCloser = closest == nullptr || (n.pitch != closest->pitch ? above == (n.pitch < closest->pitch) : distance (n) < distance (*closest));
        if (isCloser) closest = &n;
    }

    if (closest == nullptr) return now;
    now.scrollY = limited (s, centered (s, closest->pitch));
    if (const double x = now.axis.toX (closest->start); x < 0.0 || x > s.width - rightMargin) now.axis.origin = std::max (0.0, (double) closest->start - 0.25 * s.width * now.axis.ticksPerPixel);
    return now;
}
}
