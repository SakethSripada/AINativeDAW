#include "NoteValues.h"
#include "ui/devices/ParameterControls.h"
#include "ui/support/NoteDrag.h"

namespace daw::ui
{
namespace
{
struct Field { const char* name; int Note::* value; int least, most, usual; const char* unit; };

constexpr Field fields[] { { "Velocity", &Note::velocity, 1, 127, 100, "" }, { "Chance", &Note::chance, 0, 100, 100, " %" },
                           { "Pan", &Note::pan, -100, 100, 0, "" }, { "Fine", &Note::fine, -100, 100, 0, " ct" } };

ValueSpec specFor (const Field& f)
{
    ValueSpec spec;
    spec.name = f.name;
    spec.range = { (double) f.least, (double) f.most, 1.0 };
    spec.initial = f.usual;
    spec.print = [f] (double v)
    {
        const int number = juce::roundToInt (v);
        if (f.value == &Note::pan) return number == 0 ? juce::String ("Center") : juce::String (std::abs (number)) + (number < 0 ? " left" : " right");
        return juce::String (number) + juce::String (f.unit);
    };
    return spec;
}

class NoteValues final : public juce::Component
{
public:
    static constexpr int rowHeight = 22, gap = 4, border = 8, width = 200;

    NoteValues (Workspace& w, const ShownNotes& s, const Note& n) : workspace (w), pattern (s.pattern()), track (s.track()), note (n), keys (s.selected())
    {
        if (! s.isSelected (n)) keys = { s.keyOf (n) };

        for (const auto& f : fields)
        {
            auto& bar = *bars.emplace_back (std::make_unique<SliderBar> (specFor (f), f.least < 0));
            bar.setValue (note.*f.value);
            bar.onBegin = [this, f] { change.emplace (workspace, pattern, "Note " + juce::String (f.name).toLowerCase()); };
            bar.onChange = [this, f] (double v) { set (f, juce::roundToInt (v)); };
            bar.onEnd = [this, f, &bar] (bool shouldKeep)
            {
                if (shouldKeep && change) { change->commit(); note.*f.value = juce::roundToInt (bar.getValue()); }
                change.reset();
                bar.setValue (note.*f.value);
            };
            addAndMakeVisible (bar);
        }

        setSize (width, 2 * border + (int) std::size (fields) * (rowHeight + gap) - gap);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (border);
        for (auto& bar : bars) { bar->setBounds (area.removeFromTop (rowHeight)); area.removeFromTop (gap); }
    }

private:
    Workspace& workspace;
    const int pattern, track;
    Note note;                                  // as it is without the change that is going on
    std::vector<NoteKey> keys;
    std::vector<std::unique_ptr<SliderBar>> bars;
    std::optional<NoteDrag> change;

    void set (const Field& f, int value)
    {
        if (! change) return;
        auto parts = edits::take (change->notesBefore (track), keys);
        const int by = value - note.*f.value;
        for (auto& n : parts.chosen) n.*f.value = std::clamp (n.*f.value + by, f.least, f.most);
        if (const auto status = change->update ({ { track, edits::join (std::move (parts)) } }); ! status) workspace.report (status.error());
    }
};
}

void showNoteValues (Workspace& w, const ShownNotes& shown, const Note& n, juce::Component& grid, juce::Rectangle<int> area)
{
    auto* window = grid.getTopLevelComponent();
    juce::CallOutBox::launchAsynchronously (std::make_unique<NoteValues> (w, shown, n), window->getLocalArea (&grid, area.getIntersection (grid.getLocalBounds())), window);
}
}
