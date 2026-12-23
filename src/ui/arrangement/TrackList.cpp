#include "TrackList.h"
#include "commands/TrackCommands.h"
#include "ui/controls/Fader.h"
#include "ui/theme/Text.h"
#include "ui/theme/TrackColours.h"

namespace daw::ui
{
namespace
{
constexpr int colourBar = 5, meterWidth = 7, toggleWidth = 18, toggleHeight = 16;
}

Icon iconFor (const TrackItem& t)
{
    const auto name = t.name.toLowerCase();
    const auto has = [&] (std::initializer_list<const char*> words) { return std::any_of (words.begin(), words.end(), [&] (auto* w) { return name.contains (w); }); };
    if (has ({ "beat", "drum", "kick", "snare", "clap", "hat", "perc", "rim", "tom", "crash", "ride" })) return Icon::drum;
    if (has ({ "vox", "vocal", "voice", "adlib", "ad-lib", "double" }))                                  return Icon::mic;
    if (has ({ "piano", "keys", "chord", "rhodes", "organ", "pad" }))                                    return Icon::piano;
    if (has ({ "808", "bass", "sub", "lead", "synth", "arp", "pluck" }))                                 return Icon::waveform;
    return t.isGroup ? Icon::folder : Icon::music;
}

TrackList::Places::Places (const ArrangementLayout::Row& r, const TrackItem& t, int scrollY, int width)
    : row (0, r.y - scrollY, width, r.height - 1)
{
    auto content = row;
    meter = content.removeFromRight (meterWidth);
    content.removeFromRight (5);
    content.removeFromLeft (12 + juce::jmin (t.depth, 4) * 10);

    const bool isShort = r.height < 40;
    auto top = isShort ? content : content.withTrimmedTop (4).withHeight (22);
    icon = top.removeFromLeft (14);
    top.removeFromLeft (7);
    solo = top.removeFromRight (20);
    mute = top.removeFromRight (20);
    if (! t.isGroup) arm = top.removeFromRight (20);
    name = top.withTrimmedRight (4);
    if (isShort) return;

    auto below = content.withTrimmedTop (26).withHeight (14).withTrimmedLeft (21);
    level = below.removeFromRight (34);
    fader = below.withTrimmedRight (6);
    automation = juce::Rectangle<int> (icon.getX() - 1, below.getY() - 1, 16, 16);
    if (t.isGroup) fold = r.height >= 62 ? content.withTrimmedTop (44).withHeight (16).withTrimmedLeft (21) : icon;
}

TrackList::Part TrackList::Places::at (juce::Point<int> p) const
{
    if (! row.contains (p))                             return Part::none;
    if (p.y >= row.getBottom() - 3)                     return Part::edge;
    if (arm.contains (p))                               return Part::arm;
    if (mute.contains (p))                              return Part::mute;
    if (solo.contains (p))                              return Part::solo;
    if (fader.expanded (2, 2).contains (p))             return Part::fader;
    if (automation.contains (p))                        return Part::automation;
    if (fold.contains (p))                              return Part::fold;
    return Part::name;
}

//==============================================================================
TrackList::TrackList (Workspace& w, ArrangementState& s, ArrangementLayout& l, const LaneValues& v) : workspace (w), state (s), layout (l), values (v)
{
    setOpaque (true);
    setTitle ("Tracks");
    workspace.clock.add (*this);
    workspace.addListener (this);
}

TrackList::~TrackList()
{
    workspace.removeListener (this);
    workspace.clock.remove (*this);
}

TrackList::Hovered TrackList::find (juce::Point<int> p) const
{
    const auto* row = layout.rowAt (p.y + state.scrollY);
    const auto* track = row != nullptr ? workspace.scene.track (row->track) : nullptr;
    if (track == nullptr) return {};
    return { track->number, Places (*row, *track, state.scrollY, getWidth()).at (p) };
}

void TrackList::frame (double)
{
    const auto visible = getLocalBounds();

    for (auto& row : layout.rows())
    {
        const juce::Rectangle<int> meter (getWidth() - meterWidth, row.y - state.scrollY, meterWidth, row.height - 1);
        if (! meter.intersects (visible)) continue;

        const auto& levels = workspace.levels.track (row.track);
        const std::pair now (meterPixels (juce::jmax (levels.left.level, levels.left.peak), meter.getHeight()) * 1000 + meterPixels (levels.left.level, meter.getHeight()),
                             meterPixels (juce::jmax (levels.right.level, levels.right.peak), meter.getHeight()) * 1000 + meterPixels (levels.right.level, meter.getHeight()));
        auto& drawn = drawnMeters[row.track];
        if (now == drawn) continue;

        // Only from the lower of the two levels up to the higher peak.
        const int low = juce::jmin (now.first % 1000, now.second % 1000, drawn.first % 1000, drawn.second % 1000);
        const int high = juce::jmax (now.first / 1000, now.second / 1000, drawn.first / 1000, drawn.second / 1000);
        drawn = now;
        repaint (meter.withTop (meter.getBottom() - high - 2).withBottom (meter.getBottom() - low + 1));
    }

    for (auto& lane : layout.lanes())
    {
        const auto area = areaOf (lane);
        const auto* value = area.intersects (visible) ? values.find (lane.key) : nullptr;
        if (value == nullptr) continue;
        auto text = value->textFor (value->level());
        if (auto& drawn = drawnValues[lane.y]; std::exchange (drawn, text) != text) repaint (area);
    }
}

//==============================================================================
void TrackList::paint (juce::Graphics& g)
{
    const auto visible = g.getClipBounds();
    g.fillAll (colour::panel);

    for (auto& row : layout.rows())
    {
        if (row.end() - state.scrollY <= visible.getY()) continue;
        if (row.y - state.scrollY >= visible.getBottom()) break;
        if (const auto* track = workspace.scene.track (row.track)) paintTrack (g, *track, Places (row, *track, state.scrollY, getWidth()));
        else paintMaster (g, row);
    }

    for (auto& lane : layout.lanes()) if (areaOf (lane).intersects (visible)) paintLane (g, lane);

    if (insertionY >= 0)
    {
        g.setColour (colour::select);
        g.fillRect (0, insertionY - state.scrollY - 1, getWidth(), 2);
    }
}

void TrackList::paintTrack (juce::Graphics& g, const TrackItem& t, const Places& p)
{
    const bool isCurrent = workspace.selection.hasTrack (t.number);
    const auto partHovered = [&] (Part part) { return hovered == Hovered { t.number, part } || pressed == Hovered { t.number, part }; };

    if (g.clipRegionIntersects (p.row.withTrimmedRight (meterWidth)))
    {
        g.setColour (isCurrent ? colour::row : t.depth > 0 ? colour::recess : colour::panel);
        g.fillRect (p.row);
        g.setColour (t.colour);
        g.fillRect (p.row.withWidth (colourBar));

        g.setColour (isCurrent ? colour::text : colour::text2);
        drawIcon (g, iconFor (t), p.icon.toFloat(), 14.0f);
        g.setColour (t.mute || t.isSilenced ? colour::text3 : colour::text);
        drawText (g, t.name, isCurrent ? TextStyle::strong : TextStyle::body, p.name);
        if (! t.isGroup) drawLetterToggle (g, p.arm.withSizeKeepingCentre (toggleWidth, toggleHeight), "R", workspace.recording.isArmed (t.number), colour::record, partHovered (Part::arm), false, isCurrent);
        drawLetterToggle (g, p.mute.withSizeKeepingCentre (toggleWidth, toggleHeight), "M", t.mute, colour::mute, partHovered (Part::mute), t.isSilenced, isCurrent);
        drawLetterToggle (g, p.solo.withSizeKeepingCentre (toggleWidth, toggleHeight), "S", t.solo, colour::solo, partHovered (Part::solo), false, isCurrent);

        const bool isOpen = state.openLanes.count (t.number) > 0;
        if (! p.automation.isEmpty() && (isOpen || hovered.track == t.number || workspace.scene.isAutomated (t.number)))
        {
            g.setColour (isOpen ? colour::on : partHovered (Part::automation) ? colour::text : workspace.scene.isAutomated (t.number) ? colour::text2 : colour::textOff);
            drawIcon (g, Icon::automation, p.automation.toFloat(), 13.0f);
        }

        if (! p.fader.isEmpty())
        {
            drawRailFader (g, p.fader, levelSpec.range.convertTo0to1 (juce::jlimit (-100.0, 6.0, t.volume)), partHovered (Part::fader));
            g.setColour (colour::text2);
            drawText (g, decibelText (t.volume), TextStyle::small, p.level, juce::Justification::centredRight);
        }

        if (t.isGroup && p.fold != p.icon && ! p.fold.isEmpty())
        {
            const bool isFolded = state.folded.count (t.number) > 0;
            g.setColour (partHovered (Part::fold) ? colour::text : colour::text2);
            drawIcon (g, isFolded ? Icon::chevronRight : Icon::chevronDown, p.fold.withWidth (11).toFloat(), 11.0f);
            drawText (g, juce::String (t.children) + (t.children == 1 ? " track" : " tracks"), TextStyle::small, p.fold.withTrimmedLeft (15));
        }
    }

    if (g.clipRegionIntersects (p.meter))
    {
        const auto& levels = workspace.levels.track (t.number);
        const auto bar = p.meter.toFloat().withTrimmedTop (1.0f);
        g.setColour (isCurrent ? colour::row : colour::panel);
        g.fillRect (p.meter);
        drawMeterBar (g, bar.withX (bar.getX() + 1.0f).withWidth (2.5f), levels.left.level, levels.left.peak, true);
        drawMeterBar (g, bar.withX (bar.getX() + 4.0f).withWidth (2.5f), levels.right.level, levels.right.peak, true);
    }

    g.setColour (colour::edge);
    g.fillRect (p.row.getX(), p.row.getBottom(), p.row.getWidth(), 1);
}
}
