#include "ShownNotes.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
void ShownNotes::update()
{
    const auto& scene = workspace.scene;
    const auto& selection = workspace.selection;
    patternNumber = scene.pattern (selection.pattern()) != nullptr ? selection.pattern() : 0;
    trackNumber = workspace.currentLane();

    // The selected clip, or else the one that was shown, or else the one at the playhead or the last before it.
    const auto playsIt = [&] (int number) { const auto* c = scene.clip (number); return c != nullptr && c->pattern == patternNumber; };
    const auto& chosen = selection.clips();
    if (patternNumber == 0) { clipNumber = 0; return; }
    if (const auto c = std::find_if (chosen.begin(), chosen.end(), playsIt); c != chosen.end()) { clipNumber = *c; return; }
    if (playsIt (clipNumber)) return;

    clipNumber = 0;
    for (auto& c : scene.clipList())
        if (c.pattern == patternNumber && (clipNumber == 0 || c.start <= workspace.transport.position())) clipNumber = c.number;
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

Ticks ShownNotes::end() const
{
    const auto* c = workspace.scene.clip (clipNumber);
    return c != nullptr ? std::max (length(), c->offset + c->length) : length();
}

Result<Growth> ShownNotes::growthTo (Ticks at) const
{
    const auto before = length(), clipEnd = end();
    Growth g { edits::lengthToReach (at, before, clipEnd) };
    const auto* c = workspace.scene.clip (clipNumber);

    if (at < clipEnd)
    {
        const auto bar = this->bar();
        const auto first = before / bar + 1, last = g.length / bar;
        g.text = before % bar != 0 ? juce::String ("Write the repeats separately") : first == last ? "Write bar " + juce::String (last) + " separately"
                                   : "Write bars " + juce::String (first) + " to " + juce::String (last) + " separately";
        return g;
    }

    const auto longer = g.length - (c != nullptr ? c->offset : 0);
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
