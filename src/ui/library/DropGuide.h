#pragma once

#include "ui/library/LibraryItem.h"

namespace daw::ui
{
/** Shows where a drag from the library, or of files from outside, would go: the row, the gap or the clip is marked,
    and words beside the pointer say what will happen, or why nothing does. It lies over the whole window and lets the
    mouse through. */
class DropGuide final : public juce::Component
{
public:
    DropGuide()                             { setInterceptsMouseClicks (false, false); }

    /** Puts what was dropped into the project. False if it couldn't be done. */
    std::function<bool (const Drop&)> onDrop;

    /** Files that were dropped can't be used, all or some of them. */
    std::function<void (const juce::String&)> onProblem;

    /** The position is within the window. */
    void move (juce::Point<int>, const LibraryItems&);
    void end();
    bool drop (juce::Point<int>, const LibraryItems&);

    /** Files are looked into once, when they come over the window. */
    void moveFiles (juce::Point<int>, const juce::StringArray&);
    bool dropFiles (juce::Point<int>, const juce::StringArray&);

    /** The words beside the pointer. Empty while nothing is dragged. */
    const juce::String& words() const       { return text; }
    std::optional<juce::Rectangle<int>> target() const;

    void paint (juce::Graphics&) override;

private:
    std::optional<Drop> found;              // its area is within the window
    std::vector<juce::Rectangle<int>> strips;
    juce::Point<int> pointer;
    juce::String text;
    bool isDragging = false;
    juce::StringArray filesSeen;
    LibraryItems fileItems;

    std::optional<Drop> find (juce::Point<int>, const LibraryItems&) const;
    void findStrips (juce::Component&);
    const LibraryItems& itemsOf (const juce::StringArray&);
    juce::Rectangle<int> labelArea() const;
};

/** For JUCE's drags, which need a picture: nothing, as the guide has the words. */
juce::ScaledImage emptyDragImage();
}
