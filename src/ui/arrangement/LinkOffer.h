#pragma once

#include "ui/controls/Button.h"
#include "ui/support/Motion.h"
#include "ui/support/Workspace.h"
#include <functional>
#include <set>

namespace daw::ui
{
/** After the first change of a clip that shares its notes, this says how many others changed with
    it and offers to leave those as they were. It lies over the timeline, at the clip. */
class LinkOffer final : public juce::Component, private Workspace::Listener, private Selection::Listener
{
public:
    explicit LinkOffer (Workspace&);
    ~LinkOffer() override;

    /** The clip it is about, or 0. */
    int clip() const                            { return offered; }
    void accept();
    void dismiss();

    /** Asked to be placed again. */
    std::function<void()> onChanged;

    /** Lets it come in, once a frame. */
    void frame (double seconds);

    void paint (juce::Graphics&) override;
    void resized() override;
    int idealWidth() const;
    static constexpr int height = 28;

private:
    Workspace& workspace;
    Button only { "Only this one", Icon::none, "Only this one", Button::Face::solid }, close { "Keep them linked", Icon::cross };
    juce::String text;
    motion::Glide presence;
    motion::Steps steps;

    /** The pattern in the editors as it was when it was chosen, or since the last change that isn't offered to be undone. */
    struct Known { int pattern = 0, edition = 0; Ticks length = 0; notation::ChannelNotes notes; };
    Known known;
    int offered = 0;
    std::set<int> answered;                     // clips that were offered this before

    void remember();
    void sceneChanged (int parts) override;
    void selectionChanged() override;
};
}
