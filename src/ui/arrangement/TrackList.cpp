#include "TrackList.h"
#include "ui/theme/Kinds.h"
#include "commands/TrackCommands.h"
#include "ui/controls/Button.h"
#include "ui/controls/Fader.h"
#include "ui/controls/Meter.h"
#include "ui/theme/Text.h"
#include "ui/theme/TrackColors.h"

namespace daw::ui
{
namespace
{
constexpr int meterBar = 2, meterWidth = 2 * meterBar + 1, toggleWidth = 20, toggleHeight = 16;
constexpr int indent = 10;                          // of tracks inside a group

/** Space above and below the marks at both ends of a header. */
int marginFor (int height)      { return height < 40 ? 4 : 7; }
}

Icon iconFor (const TrackItem& t)
{
    if (! t.soundKind.empty()) return kindLook (t.soundKind).icon;
    const auto name = t.name.toLowerCase();
    const auto has = [&] (std::initializer_list<const char*> words) { return std::any_of (words.begin(), words.end(), [&] (auto* w) { return name.contains (w); }); };
    if (has ({ "beat", "drum", "kick", "snare", "clap", "hat", "perc", "rim", "tom", "crash", "ride" })) return kindLook ("drums").icon;
    if (has ({ "vox", "vocal", "voice", "adlib", "ad-lib", "double", "choir" }))                         return kindLook ("voice").icon;
    if (has ({ "808", "bass", "sub" }))                                                                  return kindLook ("bass").icon;
    if (has ({ "guitar", "string", "violin", "cello" }))                                                 return kindLook ("guitar").icon;
    if (has ({ "brass", "trumpet", "sax", "flute", "horn" }))                                            return kindLook ("brass").icon;
    if (has ({ "piano", "keys", "chord", "rhodes", "organ" }))                                           return kindLook ("keys").icon;
    if (has ({ "lead", "synth", "arp", "pluck", "pad" }))                                                return kindLook ("synth").icon;
    return t.isGroup ? Icon::folder : Icon::music;
}

juce::Rectangle<int> TrackList::Places::meterOf (juce::Rectangle<int> row)
{
    const int margin = marginFor (row.getHeight());
    return row.withTrimmedRight (4).removeFromRight (meterWidth).withTrimmedTop (margin).withTrimmedBottom (margin);
}

TrackList::Places::Places (const ArrangementLayout::Row& r, const TrackItem& t, commands::Silence why, int scrollY, int width)
    : row (0, r.y - scrollY, width, r.height - 1)
{
    auto content = row;
    meter = meterOf (row);
    content.setRight (meter.getX() - 4);
    content.removeFromLeft (14 + juce::jmin (t.depth, 4) * indent);

    // The two lines are in the middle of a row, until there is room for a third.
    const bool isShort = r.height < 40;
    if (! isShort) content.removeFromTop (r.height < 62 ? (row.getHeight() - 36) / 2 : 4);
    auto top = isShort ? content : content.withHeight (22);
    icon = top.removeFromLeft (14);
    top.removeFromLeft (size::relatedGap);
    solo = top.removeFromRight (20);
    mute = top.removeFromRight (20);
    if (! t.isGroup) arm = top.removeFromRight (20);
    name = top.withTrimmedRight (2);
    if (isShort) return;

    auto below = content.withTrimmedTop (22).withHeight (14).withTrimmedLeft (20);
    level = below.removeFromRight (34);
    fader = below.withTrimmedRight (6);
    automation = juce::Rectangle<int> (icon.getX() - 1, below.getY() - 1, 16, 16);

    // Without an instrument the level means nothing yet. Whatever else is wrong has a line of its
    // own where there is room; in a low row the hint bar says it.
    using Cause = commands::Silence::Cause;
    const bool lacksSound = why.cause == Cause::noInstrument || why.cause == Cause::pluginMissing;
    if (lacksSound)                                           silence = std::exchange (fader, {}).withRight (level.getRight());
    else if (why.cause != Cause::none && r.height >= 62)      silence = content.withTrimmedTop (40).withHeight (16).withTrimmedLeft (20);
    if (lacksSound) level = {};

    if (t.isGroup) fold = r.height >= 62 ? content.withTrimmedTop (40).withHeight (16).withTrimmedLeft (20) : icon;
}

TrackList::Part TrackList::Places::at (juce::Point<int> p) const
{
    if (! row.contains (p))                             return Part::none;
    if (p.y >= row.getBottom() - 3)                     return Part::edge;
    if (arm.contains (p))                               return Part::arm;
    if (mute.contains (p))                              return Part::mute;
    if (solo.contains (p))                              return Part::solo;
    if (silence.contains (p))                           return Part::silence;
    if (fader.expanded (2, 2).contains (p))             return Part::fader;
    if (automation.contains (p))                        return Part::automation;
    if (fold.contains (p))                              return Part::fold;
    return Part::name;
}

//==============================================================================
TrackList::TrackList (Workspace& w, ArrangementState& s, ArrangementLayout& l, const LaneValues& v, Timeline& t)
    : workspace (w), state (s), layout (l), values (v), timeline (t),
      picture (KeptPicture::addTo (*this, [this] { return KeptPicture::Place { {}, state.top() }; }))
{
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
    const auto* row = layout.rowAt (p.y + state.top());
    const auto* track = row != nullptr ? workspace.scene.track (row->track) : nullptr;
    if (track == nullptr) return {};
    return { track->number, placesOf (*row, *track).at (p) };
}

void TrackList::frame (double)
{
    const auto visible = getLocalBounds();

    for (auto& row : layout.rows())
    {
        const auto meter = Places::meterOf ({ 0, row.y - state.top(), getWidth(), row.height - 1 });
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
        repaint (meter.withTop (juce::jmax (meter.getY(), meter.getBottom() - high - 2)).withBottom (juce::jmin (meter.getBottom(), meter.getBottom() - low + 1)));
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
    g.fillAll (color::panel);

    for (auto& row : layout.rows())
    {
        if (row.end() - state.top() <= visible.getY()) continue;
        if (row.y - state.top() >= visible.getBottom()) break;
        if (const auto* track = workspace.scene.track (row.track)) paintTrack (g, *track, placesOf (row, *track));
        else paintMaster (g, row);
    }

    for (auto& lane : layout.lanes()) if (areaOf (lane).intersects (visible)) paintLane (g, lane);

    if (insertionY >= 0) drawPill (g, juce::Rectangle<int> (size::gap, insertionY - state.top() - 1, getWidth() - 2 * size::gap, 2).toFloat(), color::select);
}

/** The ground of the current row. */
void TrackList::paintPlate (juce::Graphics& g, juce::Rectangle<int> row) const
{
    drawRaised (g, row.withTrimmedTop (1).withTrimmedBottom (1).withTrimmedLeft (3).withTrimmedRight (2).toFloat(), shade::row, size::radiusControl);
}

/** The color of a track, automation lane or master at the left end of its header. */
void TrackList::paintMark (juce::Graphics& g, juce::Rectangle<int> row, int depth, juce::Colour c)
{
    const int margin = marginFor (row.getHeight());
    drawPill (g, row.withTrimmedTop (margin).withTrimmedBottom (margin).withX (6 + juce::jmin (depth, 4) * indent).withWidth (3).toFloat(), c);
}

void TrackList::paintTrack (juce::Graphics& g, const TrackItem& t, const Places& p)
{
    const bool isCurrent = workspace.selection.hasTrack (t.number);
    const auto partHovered = [&] (Part part) { return hovered == Hovered { t.number, part } || pressed == Hovered { t.number, part }; };

    if (t.depth > 0)
    {
        g.setColour (color::grouped);
        g.fillRect (p.row.withBottom (p.row.getBottom() + 1));
    }

    if (isCurrent) paintPlate (g, p.row);

    if (g.clipRegionIntersects (p.row.withRight (p.meter.getX())))
    {
        paintMark (g, p.row, t.depth, t.color);
        g.setColour (isCurrent ? color::text : color::text2);
        drawIcon (g, iconFor (t), p.icon.toFloat(), 14.0f);
        g.setColour (! t.mute && ! t.isSilenced ? color::text : isCurrent ? color::text2 : color::text3);
        drawText (g, t.name, isCurrent ? TextStyle::strong : TextStyle::body, p.name);

        const auto letters = p.solo.getUnion (t.isGroup ? p.mute : p.arm);
        drawLetterGroup (g, letters.withSizeKeepingCentre (letters.getWidth(), toggleHeight));
        if (! t.isGroup) drawLetterToggle (g, p.arm.withSizeKeepingCentre (toggleWidth, toggleHeight), "R", workspace.recording.isArmed (t.number), color::record, partHovered (Part::arm), false);
        drawLetterToggle (g, p.mute.withSizeKeepingCentre (toggleWidth, toggleHeight), "M", t.mute, color::mute, partHovered (Part::mute), t.isSilenced);
        drawLetterToggle (g, p.solo.withSizeKeepingCentre (toggleWidth, toggleHeight), "S", t.solo, color::solo, partHovered (Part::solo), false);

        const bool isOpen = state.openLanes.count (t.number) > 0;
        if (! p.automation.isEmpty() && (isOpen || hovered.track == t.number || workspace.scene.isAutomated (t.number)))
        {
            g.setColour (isOpen ? color::on : partHovered (Part::automation) ? color::text : workspace.scene.isAutomated (t.number) ? color::text2 : color::textOff);
            drawIcon (g, Icon::automation, p.automation.toFloat(), 13.0f);
        }

        if (! p.fader.isEmpty())
        {
            drawRailFader (g, p.fader, levelSpec.range.convertTo0to1 (juce::jlimit (-100.0, 6.0, t.volume)), partHovered (Part::fader));
            g.setColour (color::text2);
            drawText (g, decibelText (t.volume), TextStyle::small, p.level, juce::Justification::centredRight);
        }

        if (! p.silence.isEmpty())
        {
            g.setColour (partHovered (Part::silence) ? color::text : color::mute);
            drawText (g, workspace.scene.silenceText (t.number), TextStyle::small, p.silence);
        }

        if (t.isGroup && p.fold != p.icon && ! p.fold.isEmpty())
        {
            const bool isFolded = state.folded.count (t.number) > 0;
            g.setColour (partHovered (Part::fold) ? color::text : color::text2);
            drawIcon (g, isFolded ? Icon::chevronRight : Icon::chevronDown, p.fold.withWidth (11).toFloat(), 11.0f);
            drawText (g, juce::String (t.children) + (t.children == 1 ? " track" : " tracks"), TextStyle::small, p.fold.withTrimmedLeft (15));
        }
    }

    if (g.clipRegionIntersects (p.meter))
    {
        const auto& levels = workspace.levels.track (t.number);
        drawMeterBar (g, p.meter.withWidth (meterBar).toFloat(), levels.left.level, levels.left.peak, true);
        drawMeterBar (g, p.meter.withLeft (p.meter.getRight() - meterBar).toFloat(), levels.right.level, levels.right.peak, true);
    }

    drawGroove (g, p.row.withBottom (p.row.getBottom() + 1), 14);
}
}
