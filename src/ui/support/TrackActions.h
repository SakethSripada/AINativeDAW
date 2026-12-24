#pragma once

#include "ui/support/Workspace.h"

/** What can be done to one track or to several at once. Each is one undo step. */
namespace daw::ui::trackactions
{
/** All selected tracks if this is one of them, or else only this one. In the order of the list, without the master. */
std::vector<int> chosen (const Workspace&, int track);

/** Without those that are in a group which is also among them, and go wherever that goes. */
std::vector<int> outermost (const Scene&, const std::vector<int>&);

/** Whether all of them are, for example, muted. Only then does toggling turn it off. */
bool areAll (const Scene&, const std::vector<int>&, bool TrackItem::* property);
void set (Workspace&, const std::vector<int>&, const char* property, const juce::String& value, const juce::String& label);
void toggleMute (Workspace&, const std::vector<int>&);
void toggleSolo (Workspace&, const std::vector<int>&);

void group (Workspace&, const std::vector<int>&);
void ungroup (Workspace&, const std::vector<int>&);
void duplicate (Workspace&, const std::vector<int>&);
void remove (Workspace&, const std::vector<int>&);

/** Playing them from a recording of themselves, and recording them together into a clip on a new track. */
bool canFreeze (const Scene&, const std::vector<int>&);           // not groups
bool areFrozen (const Workspace&, const std::vector<int>&);
void toggleFreeze (Workspace&, const std::vector<int>&);
void render (Workspace&, const std::vector<int>&);

/** Hears only these, and the second time what was heard before. */
void isolate (Workspace&, const std::vector<int>&);
void unsoloAll (Workspace&);
bool isAnySoloed (const Scene&);
}
