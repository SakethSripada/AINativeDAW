#include "SwingButton.h"
#include "commands/GrooveCommands.h"

namespace daw::ui
{
namespace
{
constexpr Ref song { Kind::song, 0 };

juce::String valueOf (const Workspace& w, Ref ref, std::string_view property)
{
    return toJuce (commands::Registry::get().findProperty (ref.kind, property)->get (w.session.project(), ref));
}

/** Percentages of a property, and one that is set but not among them. */
void addAmounts (juce::PopupMenu& menu, Workspace& w, Ref ref, std::vector<int> amounts, const std::function<juce::String (int)>& name)
{
    const auto now = valueOf (w, ref, "swing");
    if (const int other = now.getIntValue(); now.endsWithChar ('%') && std::find (amounts.begin(), amounts.end(), other) == amounts.end())
        amounts.insert (std::upper_bound (amounts.begin(), amounts.end(), other), other);

    for (int amount : amounts)
        menu.addItem (name (amount), true, now == juce::String (amount) + "%", [&w, ref, amount] { w.setProperty (ref, "swing", juce::String (amount)); });
}

juce::String nameOf (int amount)
{
    return amount == 0 ? juce::String ("Straight") : juce::String (amount) + (amount == 67 ? " %, triplets" : " %");
}

juce::String labelFor (const juce::String& amount)      { return amount == "0%" ? juce::String ("Swing") : "Swing " + amount.dropLastCharacters (1) + " %"; }
}

SwingButton::SwingButton (Workspace& w, const ShownNotes& s) : Button ("Swing", Icon::none, "Swing", Face::solid), workspace (w), shown (s)
{
    setTooltip ("Swing\t\nPlays every second step late, without changing the notes");
    setReasonWhenDisabled ("Choose a track with a sound first");
    setMenu ([this] { return menu(); });
}

void SwingButton::update()
{
    const bool isOpen = shown.item() != nullptr;
    setEnabled (isOpen);
    if (! isOpen) return setLabel ("Swing");

    // A new clip will swing as the song does.
    const Ref pattern { Kind::pattern, shown.pattern() };
    if (pattern.number == newNumber) return setLabel (valueOf (workspace, song, "groove") != "none" ? juce::String ("Groove") : labelFor (valueOf (workspace, song, "swing")));
    const auto own = valueOf (workspace, pattern, "swing"), amount = own == "song" ? valueOf (workspace, song, "swing") : own;
    const bool hasGroove = valueOf (workspace, pattern, "groove") != "none" || (own == "song" && valueOf (workspace, song, "groove") != "none");
    setLabel (hasGroove ? juce::String ("Groove") : labelFor (amount));
}

juce::PopupMenu SwingButton::menu()
{
    juce::PopupMenu result;
    auto& w = workspace;
    const auto* p = shown.item();
    if (p == nullptr) return result;
    const Ref pattern { Kind::pattern, p->number };
    const bool isWritten = p->number != newNumber;

    juce::PopupMenu steps, ofPattern, ofTrack;
    result.addSectionHeader ("The whole song");
    addAmounts (result, w, song, { 0, 15, 30, 50, 67, 80 }, nameOf);
    for (auto* step : { "1/16", "1/8" })
        steps.addItem (juce::String (step) + " notes", true, valueOf (w, song, "swingStep") == step, [&w, step] { w.setProperty (song, "swingStep", step); });
    result.addSubMenu ("What swings", steps);
    result.addSeparator();

    if (isWritten) ofPattern.addItem ("As the song", true, valueOf (w, pattern, "swing") == "song", [&w, pattern] { w.setProperty (pattern, "swing", "song"); });
    if (isWritten) addAmounts (ofPattern, w, pattern, { 0, 15, 30, 50, 67, 80 }, nameOf);

    result.addSubMenu ("This pattern", ofPattern, isWritten);

    if (const auto* t = w.scene.track (shown.track()))
    {
        addAmounts (ofTrack, w, trackRef (t->number), { 0, 50, 100, 150 }, [] (int amount) { return amount == 0 ? juce::String ("None, stays on the grid") : amount == 100 ? juce::String ("All of it") : juce::String (amount) + " % of it"; });
        result.addSubMenu (t->name + " takes", ofTrack);
    }

    result.addSeparator();
    const bool hasNotes = std::any_of (p->notes.begin(), p->notes.end(), [] (auto& lane) { return ! lane.second.empty(); });
    result.addItem ("Play the song like this pattern", hasNotes, false, [&w, pattern] { w.perform<commands::GrooveTake> ({ .from = { pattern } }); });

    for (const auto ref : { song, pattern })
        if ((ref == song || isWritten) && valueOf (w, ref, "groove") != "none")
            result.addItem (ref == song ? "Remove the song's groove" : "Remove this pattern's groove", [&w, ref] { w.setProperty (ref, "groove", "none"); });
    return result;
}
}
