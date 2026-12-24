#pragma once

#include "ui/arrangement/ArrangementLayout.h"
#include "ui/support/Waveforms.h"
#include "ui/theme/TrackColors.h"
#include <map>
#include <tuple>

namespace daw::ui
{
/** The notes of a pattern as marks to draw small, in the pattern's own time. */
struct ClipOverview
{
    struct Mark
    {
        Ticks start = 0, end = 0;
        float y = 0, height = 0;        // fractions of the content's height
        int lane = 0;
        bool isHit = false;             // drums: only the start matters
    };

    std::vector<Mark> marks;            // by lane, then start
    int laneCount = 0;

    static ClipOverview of (const PatternItem&, int channel);
};

/** Draws clips. Overviews are kept until their pattern changes, waveforms are read in the background. */
class ClipPainter
{
public:
    static constexpr int widestName = 260;      // of a clip, in pixels

    struct Style { bool isSelected = false, isHovered = false, isLinked = false; float light = 0.0f; };       // the last is of the band, up to 1 under the pointer

    Waveforms waveforms;

    void paint (juce::Graphics&, const Scene&, const ArrangementLayout::Block&, juce::Rectangle<float>, const TimeAxis&, juce::Rectangle<int> visible, Style);

private:
    /** The chain of linked clips, which would take longer to draw than the rest of a clip. By pixels of the screen for one of ours. */
    std::map<std::pair<float, juce::uint32>, juce::Image> chains;
    void drawChain (juce::Graphics&, juce::Point<int> corner, juce::Colour);

    /** Names of clips. Looking up every letter takes longer than drawing all the rest. */
    struct Name
    {
        juce::String text;
        int width = 0, height = 0;
        float scale = 1.0f;
        juce::uint32 color = 0;

        bool operator< (const Name& n) const
        {
            if (const int order = text.compare (n.text); order != 0) return order < 0;
            return std::tie (width, height, scale, color) < std::tie (n.width, n.height, n.scale, n.color);
        }
    };

    std::map<Name, juce::Image> names;
    static constexpr std::size_t mostNames = 600;
    void drawName (juce::Graphics&, const juce::String&, juce::Rectangle<int> area, juce::Colour);

    struct Entry { int edition = 0; ClipOverview overview; };

    std::map<std::pair<int, int>, Entry> overviews;     // by pattern and channel
    juce::RectangleList<float> rectangles;              // reused, so that painting doesn't allocate
    std::vector<float> waveTops, waveBottoms;           // of each column of pixels
    std::vector<int> waveShades;

    const ClipOverview& overviewOf (const PatternItem&, int channel);
    void paintMarks (juce::Graphics&, const ClipOverview&, const ArrangementLayout::Block&, Ticks passLength,
                     juce::Rectangle<float> content, const TimeAxis&, juce::Rectangle<int> visible);
    void paintWaveform (juce::Graphics&, const AudioItem&, const Waveform&, const ArrangementLayout::Block&,
                        juce::Rectangle<float> content, const TimeAxis&, juce::Rectangle<int> visible, juce::Colour body, juce::Colour mark);
    void paintFades (juce::Graphics&, const AudioItem&, const ArrangementLayout::Block&, juce::Rectangle<float> area, juce::Rectangle<float> content, const TimeAxis&, bool showHandles);
    static void paintTakes (juce::Graphics&, const ArrangementLayout::Block&, juce::Rectangle<float> area, juce::Colour band, const TimeAxis&);
};
}
