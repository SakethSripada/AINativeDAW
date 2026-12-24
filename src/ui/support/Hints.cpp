#include "Hints.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
Hints::Hints (Workspace& w) : workspace (w), revisionAtStart (w.session.revision())     { workspace.clock.add (*this); }

Hints::~Hints()     { workspace.clock.remove (*this); }

const char* Hints::textOf (Topic t)
{
    switch (t)
    {
        case Topic::nothingToHear:  return "Nothing to hear yet. Click a square";
        case Topic::placeHits:      return "Click the squares to place hits";
        case Topic::addNote:        return "Click to add a note, drag to make it longer";
       #if JUCE_MAC
        case Topic::removeNote:     return "Press Delete to remove it";
       #else
        case Topic::removeNote:     return "Right-click or Delete removes it";
       #endif
        case Topic::spacePlays:     return "Space plays";
        case Topic::none:           break;
    }

    return "";
}

Hints::State Hints::read() const
{
    State s { workspace.selection.pattern(), workspace.currentLane(), workspace.transport.isPlaying() };
    s.wasEdited = workspace.session.revision() != revisionAtStart;
    const auto* p = workspace.scene.pattern (s.pattern);
    if (p == nullptr) return s;
    s.isPatternEmpty = std::all_of (p->notes.begin(), p->notes.end(), [] (auto& lane) { return lane.second.empty(); });
    const auto lane = p->notes.find (s.channel);
    s.isLaneEmpty = lane == p->notes.end() || lane->second.empty();
    return s;
}

bool Hints::applies (Topic t, const State& s) const
{
    const bool hasPattern = workspace.scene.pattern (s.pattern) != nullptr;

    switch (t)
    {
        case Topic::nothingToHear:  return hasPattern && isSeen (View::steps) && s.isPatternEmpty && s.isPlaying;
        case Topic::placeHits:      return hasPattern && isSeen (View::steps) && s.isPatternEmpty;
        case Topic::addNote:        return hasPattern && isSeen (View::notes) && s.isLaneEmpty;
        case Topic::removeNote:     return isSeen (View::notes) && clicked.second >= 2;

        // Only once something was made here. Whoever opens a song knows how to play it.
        case Topic::spacePlays:     return hasPattern && ! wasPlayed && ! s.isPatternEmpty && s.wasEdited;
        case Topic::none:           break;
    }

    return false;
}

void Hints::frame (double)
{
    const auto now = read();
    if (now == last && current == Topic::none) return;
    const auto before = std::exchange (last, now);

    // Filled, and not only left for another pattern.
    if (workspace.isSameClip (before.pattern, now.pattern))
    {
        if (before.isPatternEmpty && ! now.isPatternEmpty) finish (current == Topic::nothingToHear ? Topic::nothingToHear : Topic::placeHits);
        if (now.channel == before.channel && before.isLaneEmpty && ! now.isLaneEmpty) finish (Topic::addNote);
    }

    if (now.isPlaying && ! before.isPlaying)
    {
        finish (Topic::spacePlays);
        wasPlayed = true;
    }

    choose();
}

/** Counts it, if it was this hint that was followed. */
void Hints::finish (Topic t)
{
    if (current != t) return;
    ++followed[(std::size_t) t];
    if (onLearned) onLearned();
}

void Hints::choose()
{
    auto next = Topic::none;
    for (int i = count; --i >= 0;)
        if (followed[(std::size_t) i] < enough && applies ((Topic) i, last)) next = (Topic) i;

    if (std::exchange (current, next) != next) listeners.call ([] (Listener& l) { l.hintChanged(); });
}

void Hints::setViews (std::vector<View> v)
{
    views = std::move (v);
    last = read();
    choose();
}

void Hints::noteClicked (const NoteKey& key)
{
    clicked = { key, clicked.first == key ? clicked.second + 1 : 1 };
    choose();
}

void Hints::noteRemoved()
{
    finish (Topic::removeNote);
    clicked = {};
    choose();
}

void Hints::reset()
{
    followed = {};
    wasPlayed = false;
    if (onLearned) onLearned();
    choose();
}

juce::String Hints::learned() const
{
    juce::StringArray numbers;
    for (int n : followed) numbers.add (juce::String (n));
    return numbers.joinIntoString (" ");
}

void Hints::setLearned (const juce::String& text)
{
    const auto numbers = juce::StringArray::fromTokens (text, false);
    for (int i = 0; i < juce::jmin (count, numbers.size()); ++i) followed[(std::size_t) i] = juce::jmax (0, numbers[i].getIntValue());
}
}
