#pragma once

#include "commands/ModulationCommands.h"
#include "ui/support/Workspace.h"

/** What can be done with modulators, for every view that shows them or something they move. */
namespace daw::ui
{
inline Ref modulatorRef (int number)        { return { Kind::modulator, number }; }

/** Null if there is none any more. */
modulation::Modulator* findModulator (const Workspace&, int number);

/** Macros take the colour of anything active, and the others one of the tracks' colours by their number. */
juce::Colour colourOf (const modulation::Modulator&);

/** On a track or the master, in the order they were made. */
std::vector<modulation::Modulator*> modulatorsOn (const Workspace&, int channel);

/** Adds one and shows it. If there is something to move, it moves that in the same undo step. */
void addModulator (Workspace&, int channel, modulation::Type, const std::optional<AutomationKey>& target = {});

/** Rows for every type. `choose` is called with the chosen one. */
void addTypes (juce::PopupMenu&, std::function<void (modulation::Type)> choose);

/** How far a new route goes, in percent: enough to be heard at once, and to where there is room. */
double firstAmount (const Workspace&, const modulation::Modulator&, const AutomationKey&);

/** Lets a modulator move something, unless it does already, and shows it. */
void routeTo (Workspace&, int modulator, const AutomationKey&);

void stopMoving (Workspace&, int modulator, const AutomationKey&);

/** Rows for the menu of a control: what moves it, and moving it with something. */
void addMovementTo (juce::PopupMenu&, Workspace&, const AutomationKey&);

void renameModulator (Workspace&, int number, juce::Component& owner);
void showModulatorMenu (Workspace&, int number, juce::Component& owner);

/** "+25 %", or "-10 % to +30 %" for one that starts elsewhere than at the knob. In percent. */
juce::String amountText (double amount, double from);
}
