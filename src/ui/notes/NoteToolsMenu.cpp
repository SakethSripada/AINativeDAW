#include "NoteActions.h"
#include "model/MusicalKey.h"
#include "notation/NoteTools.h"

namespace daw::ui
{
namespace tools = notation::tools;
using notation::ticksPerBeat;

juce::PopupMenu NoteActions::toolsMenu()
{
    juce::PopupMenu menu;
    const auto* p = pattern();
    if (p == nullptr) return menu;

    const auto length = p->length, grid = juce::jmax<Ticks> (state.step (state.shown.bar()), ticksPerBeat / 16);
    const auto add = [this] (juce::PopupMenu& to, const juce::String& text, const juce::String& label, std::function<void (NoteList&)> edit)
    {
        to.addItem (text, [this, label, edit = std::move (edit)] { change (label, edit); });
    };

    juce::PopupMenu quantize, strum, flam, chop, legato, chord, humanize;

    for (int percent : { 25, 50, 75, 100 })
        add (quantize, juce::String (percent) + " %", "Quantize", [=] (NoteList& n) { tools::quantize (n, { .grid = grid, .strength = percent * 0.01 }, length); });
    quantize.addSeparator();
    add (quantize, "Lengths too", "Quantize", [=] (NoteList& n) { tools::quantize (n, { .grid = grid, .movesEnds = true }, length); });

    const std::pair<const char*, tools::Stroke> strokes[] { { "Up", tools::Stroke::up }, { "Down", tools::Stroke::down }, { "Up and down", tools::Stroke::alternate } };
    for (auto& [name, stroke] : strokes)
        for (auto& [speed, time] : { std::pair ("fast", ticksPerBeat / 16), std::pair ("slow", ticksPerBeat / 6) })
            add (strum, juce::String (name) + ", " + speed, "Strum", [this, stroke = stroke, time = time] (NoteList& n)
            {
                if (! tools::strum (n, time, stroke, 0.15)) workspace.report ({ "no notes start together, so there is no chord to strum; undo an earlier strum or quantize first" });
            });

    add (flam, "Flam", "Flam", [] (NoteList& n) { tools::flam (n, ticksPerBeat / 16, 1, 0.5); });
    add (flam, "Drag", "Drag", [] (NoteList& n) { tools::flam (n, ticksPerBeat / 16, 2, 0.5); });

    for (auto& [name, piece] : { std::pair ("1/8", ticksPerBeat / 2), std::pair ("1/16", ticksPerBeat / 4), std::pair ("1/16 triplets", ticksPerBeat / 6), std::pair ("1/32", ticksPerBeat / 8) })
        add (chop, name, "Chop", [piece = piece] (NoteList& n) { tools::chop (n, piece); });

    add (legato, "Up to the next note", "Legato", [=] (NoteList& n) { tools::legato (n, 0, length); });
    add (legato, "Overlapping", "Legato", [=] (NoteList& n) { tools::legato (n, -ticksPerBeat / 16, length); });
    add (legato, "With a gap", "Legato", [=] (NoteList& n) { tools::legato (n, ticksPerBeat / 8, length); });

    if (const auto key = state.key; key && key->scale().size() == 7)
    {
        for (auto* id : { "min", "m7", "m9" })
        {
            const auto& shape = *dsp::findChord (id);
            const juce::String name (shape.size == 3 ? "Triad in the key" : shape.size == 4 ? "Seventh in the key" : "Ninth in the key");
            add (chord, name, "Chords", [&shape, key] (NoteList& n) { tools::addChords (n, [&] (int pitch) { return chordIntervals (pitch, shape, key); }); });
        }

        chord.addSeparator();
    }

    juce::PopupMenu extended;
    for (auto& shape : dsp::chordShapes())
        add (shape.size > 3 ? extended : chord, juce::String (shape.name.data(), shape.name.size()), "Chords", [&shape] (NoteList& n) { tools::addChords (n, [&] (int pitch) { return chordIntervals (pitch, shape); }); });

    chord.addSeparator();
    chord.addSubMenu ("Sevenths and more", extended);

    for (auto& [name, amount] : { std::pair ("A little", 1), std::pair ("More", 2), std::pair ("Loose", 4) })
        add (humanize, name, "Humanize", [=, amount = amount] (NoteList& n)
        {
            // Another number each time, so that doing it again after an undo gives another take.
            const auto seed = (unsigned) juce::Random::getSystemRandom().nextInt (1 << 30);
            tools::humanize (n, { .time = amount * ticksPerBeat / 64, .velocity = 6 * amount, .length = 0.03 * amount, .seed = seed }, length);
        });

    menu.addSubMenu ("Quantize", quantize);
    menu.addSubMenu ("Humanize", humanize);
    menu.addSeparator();
    menu.addSubMenu ("Chord", chord);
    menu.addSubMenu ("Strum", strum);
    menu.addSubMenu ("Legato", legato);
    menu.addSeparator();
    menu.addSubMenu ("Chop", chop);
    menu.addSubMenu ("Flam", flam);

    juce::PopupMenu::Item slide (findAction (Action::slideNotes)->name);
    slide.shortcutKeyDescription = shortcutText (Action::slideNotes);
    slide.isEnabled = canPerform (Action::slideNotes);
    slide.isTicked = slide.isEnabled && std::ranges::all_of (edits::take (notes(), selected()).chosen, &Note::slide);
    slide.action = [this] { perform (Action::slideNotes); };
    menu.addSeparator();
    menu.addItem (std::move (slide));
    return menu;
}

juce::PopupMenu NoteActions::menu()
{
    juce::PopupMenu menu;
    const auto add = [&] (Action a)
    {
        juce::PopupMenu::Item item (findAction (a)->name);
        item.shortcutKeyDescription = shortcutText (a);
        item.isEnabled = canPerform (a);
        item.action = [this, a] { perform (a); };
        menu.addItem (std::move (item));
    };

    for (const auto a : { Action::cut, Action::copy, Action::paste, Action::duplicate, Action::remove }) add (a);
    menu.addSeparator();
    for (const auto a : { Action::muteSelection, Action::slideNotes, Action::quantize }) add (a);
    menu.addSubMenu ("Note tools", toolsMenu(), ! notes().empty());
    menu.addSeparator();
    for (const auto a : { Action::selectAll, Action::selectNone }) add (a);
    return menu;
}
}
