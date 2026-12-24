#pragma once

#include "commands/PhraseFit.h"
#include "ui/library/Placing.h"
#include "ui/library/SoundRows.h"
#include "ui/support/PickerRequest.h"

namespace daw::ui
{
/** What the picker is open for: what it calls itself, where it starts, where a sound can go and what adding it does.
    Works without a window. */
class PickerGoal
{
public:
    using What = PickerRequest::What;

    PickerGoal (const Workspace&, const PickerRequest&);

    What what() const                       { return request.what; }
    juce::String title() const;

    /** Where the list starts. For a new sound that is the kind the song lacks, or the one picked from last. */
    SoundRows::Query start (const std::string& lastPlace) const;

    /** What plays now, to start on it. Empty for something new. */
    std::string current() const;

    /** One of our own that plays now and can be kept as a preset, or 0. */
    int deviceToSave() const;

    bool isForEffects() const               { return request.what == What::effect || ! device.empty(); }
    bool isChange() const                   { return request.what == What::changeSound || request.drum.has_value(); }
    bool keepsView() const                  { return request.keepsView; }

    /** The first one is what is meant without choosing. */
    enum class Target { newTrack, drums, track };
    struct Choice { Target target; juce::String name; };
    std::vector<Choice> targetsFor (const LibraryItem&) const;

    /** "Add", "Add to Drums" or "Use". */
    juce::String verbFor (Target) const;

    /** What adding does. With a fit, a new track gets an example in it as its first clip. */
    placing::Plan planFor (const LibraryItem&, Target, const commands::PhraseFit* phrase = nullptr) const;
    bool canHavePhrase (const LibraryItem&, Target) const;

private:
    const Workspace& workspace;
    const PickerRequest request;
    std::string device;                     // the type of an effect whose presets are listed
    int drums = 0;                          // the Drums that single drums join

    int changedTrack() const                { return request.drum ? request.drum->track : request.track; }
    juce::String nameOf (int track) const;
    juce::String phraseClip (const LibraryItem&, const commands::PhraseFit&) const;
};
}
