#include "ShownNotes.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
void ShownNotes::update()
{
    const auto& target = workspace.target();
    patternNumber = target.pattern;
    trackNumber = workspace.currentLane();
    clipNumber = target.clip;
}

const NoteList& ShownNotes::notes() const
{
    static const NoteList none;
    const auto* p = item();
    if (p == nullptr) return none;
    const auto lane = p->notes.find (trackNumber);
    return lane != p->notes.end() ? lane->second : none;
}

Ticks ShownNotes::length() const
{
    const auto* p = item();
    return p != nullptr ? p->length : 0;
}

Ticks ShownNotes::playedTo() const
{
    const auto* c = workspace.scene.clip (clipNumber);
    return c != nullptr ? c->offset + c->length : length();
}

bool ShownNotes::isPlayed (Ticks at) const
{
    if (at >= length()) return false;
    if (at < playedTo()) return true;
    const auto& clips = workspace.scene.clipList();
    return std::any_of (clips.begin(), clips.end(), [&] (auto& c) { return c.pattern == patternNumber && (at < c.offset ? at + length() : at) < c.offset + c.length; });
}

Result<Growth> ShownNotes::growthTo (Ticks at) const
{
    const auto before = length(), clipEnd = playedTo();
    Growth g { edits::lengthToReach (at, before, clipEnd) };
    const auto* c = workspace.scene.clip (clipNumber);

    if (at >= before && at < clipEnd)
    {
        const auto bar = this->bar();
        const auto first = before / bar + 1, last = g.length / bar;
        g.text = before % bar != 0 ? juce::String ("Write the repeats separately") : first == last ? "Write bar " + juce::String (last) + " separately"
                                   : "Write bars " + juce::String (first) + " to " + juce::String (last) + " separately";
        return g;
    }

    // Where the pattern goes on behind a shorter clip, only the clip is doubled, up to the whole pattern.
    const auto offset = c != nullptr ? c->offset : 0;
    if (c != nullptr && at < before) g.length = std::min (before, offset + edits::lengthToReach (at - offset, c->length, before - offset));
    const auto longer = g.length - offset;
    g.length = std::max (g.length, before);
    g.text = juce::String (c != nullptr ? "Make the clip " : "Make the pattern ") + lengthText (bars(), longer) + " long";
    if (c == nullptr) return g;

    g.clip = c->number;
    g.clipEnd = c->start + longer;
    for (auto& other : workspace.scene.clipList())
        if (other.owner == c->owner && other.number != c->number && other.start >= c->end() && other.start < g.clipEnd)
            return Error { "the next clip on this track is in the way" };
    return g;
}
}
