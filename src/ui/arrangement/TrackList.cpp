#include "TrackList.h"
#include "ui/theme/Kinds.h"
#include "commands/TrackCommands.h"
#include "ui/controls/Button.h"
#include "ui/controls/Fader.h"
#include "ui/controls/Knob.h"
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

/** Where a level is on the rail of its fader. */
double levelFraction (double decibels)
{
    static const auto spec = ValueSpec::level ("Level");
    return spec.range.convertTo0to1 (juce::jlimit (-100.0, 6.0, decibels));
}
}

Icon iconFor (const TrackItem& t)
{
    const auto name = t.name.toLowerCase();
    const auto has = [&] (std::initializer_list<const char*> words) { return std::any_of (words.begin(), words.end(), [&] (auto* w) { return name.contains (w); }); };
    if (has ({ "beat", "drum", "kick", "snare", "clap", "hat", "perc", "rim", "tom", "crash", "ride" })) return kindLook ("drums").icon;
    if (has ({ "vox", "vocal", "voice", "adlib", "ad-lib", "double", "choir" }))                         return kindLook ("voice").icon;
    if (has ({ "808", "bass", "sub" }))                                                                  return kindLook ("bass").icon;
    if (has ({ "guitar", "string", "violin", "cello" }))                                                 return kindLook ("strings").icon;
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
    if (t.isGroup) fold = top.removeFromLeft (13);
    icon = top.removeFromLeft (14);
    top.removeFromLeft (size::relatedGap);
    solo = top.removeFromRight (20);
    mute = top.removeFromRight (20);
    if (! t.isGroup) arm = top.removeFromRight (20);
    name = top.withTrimmedRight (2);
    if (isShort) return;

    auto below = content.withTrimmedTop (22).withHeight (14).withTrimmedLeft (20);
    pan = below.removeFromRight (16).expanded (0, 1);
    level = below.removeFromRight (37).withTrimmedRight (5);
    fader = below.withTrimmedRight (6);
    automation = juce::Rectangle<int> (content.getX() - 1, below.getY() - 1, 16, 16);

    // Without an instrument the level means nothing yet. Whatever else is wrong has a line of its
    // own where there is room; in a low row the hint bar says it.
    using Cause = commands::Silence::Cause;
    const bool lacksSound = why.cause == Cause::noInstrument || why.cause == Cause::pluginMissing;
    if (lacksSound)                                           silence = std::exchange (fader, {}).withRight (pan.getRight());
    else if (why.cause != Cause::none && r.height >= 62)      silence = content.withTrimmedTop (40).withHeight (16).withTrimmedLeft (20);
    if (lacksSound) level = pan = {};
    if (! fader.isEmpty()) handle = juce::Rectangle<int> (6, 14).withCentre ({ fader.getX() + juce::roundToInt (levelFraction (t.volume) * fader.getWidth()), fader.getCentreY() });

    if (t.isGroup && r.height >= 62) count = content.withTrimmedTop (40).withHeight (16).withTrimmedLeft (20);
}

TrackList::Part TrackList::Places::at (juce::Point<int> p) const
{
    if (! row.contains (p))                             return Part::none;
    if (p.y >= row.getBottom() - 3)                     return Part::edge;
    if (arm.contains (p))                               return Part::arm;
    if (mute.contains (p))                              return Part::mute;
    if (solo.contains (p))                              return Part::solo;
    if (silence.contains (p))                           return Part::silence;
    if (handle.expanded (3, 1).contains (p))            return Part::fader;
    if (pan.contains (p))                               return Part::pan;
    if (automation.contains (p))                        return Part::automation;
    if (fold.expanded (3, 0).contains (p) || count.contains (p)) return Part::fold;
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

/** Where automation has the fader and pan, unless a hand has them. */
ChannelValues TrackList::valuesOf (const TrackItem& t) const
{
    if (change && pressed.track == t.number) return { t.volume, t.pan };
    return ChannelValues::now (workspace, t.number);
}

void TrackList::frame (double)
{
    const auto visible = getLocalBounds();

    for (auto& row : layout.rows())
    {
        const auto* t = workspace.scene.isAutomated (row.track) ? workspace.scene.track (row.track) : nullptr;
        if (t == nullptr || row.y - state.top() >= visible.getBottom() || row.bottom() <= state.top()) continue;
        const auto now = valuesOf (*t);
        if (auto& drawn = drawnValuesOf[row.track]; std::exchange (drawn, now) == now) continue;
        const auto p = placesOf (row, *t);
        repaint (p.fader.getUnion (p.level).getUnion (p.pan).expanded (2));
    }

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

    const auto inView = [&] (const ArrangementLayout::Row& row) { return row.end() - state.top() > visible.getY() && row.y - state.top() < visible.getBottom(); };
    for (auto& row : layout.rows()) if (! layout.isGliding (row.track) && ! layout.isLifted (row.track) && inView (row)) paintRow (g, row);
    if (! layout.isMoving()) return;

    // Those on their way slide over the ones that stay, and what is held lies on top.
    for (auto& row : layout.rows())
        if (layout.isGliding (row.track) && ! layout.isLifted (row.track) && inView (row))
        {
            g.setColour (color::panel);
            g.fillRect (0, row.y - state.top(), getWidth(), row.end() - row.y);
            paintRow (g, row);
        }

    juce::Rectangle<int> held;
    for (auto& row : layout.rows()) if (layout.isLifted (row.track)) held = held.getUnion ({ 0, row.y - state.top(), getWidth(), row.end() - row.y });
    if (held.isEmpty()) return;
    drawFloating (g, held.toFloat().reduced (1.0f, 0.0f), color::menu, size::radiusControl);
    for (auto& row : layout.rows()) if (layout.isLifted (row.track)) paintRow (g, row);
}

/** One row and the lanes below it. */
void TrackList::paintRow (juce::Graphics& g, const ArrangementLayout::Row& row)
{
    if (const auto* track = workspace.scene.track (row.track)) paintTrack (g, *track, placesOf (row, *track));
    else paintMaster (g, row);
    for (auto& lane : layout.lanes()) if (lane.channel == row.track && g.clipRegionIntersects (areaOf (lane))) paintLane (g, lane);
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
    // A group stands for the track that is hidden in it.
    const auto* current = layout.rowShowing (workspace.selection.track());
    const bool isCurrent = workspace.selection.hasTrack (t.number) || (current != nullptr && current->track == t.number);
    const auto partHovered = [&] (Part part) { return hovered == Hovered { t.number, part } || pressed == Hovered { t.number, part }; };

    if (t.depth > 0 && ! layout.isLifted (t.number))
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
        g.setColour (color::text);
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
            const auto now = valuesOf (t);
            drawRailFader (g, p.fader, levelFraction (now.volume), partHovered (Part::fader));
            g.setColour (color::text2);
            drawText (g, decibelText (now.volume), TextStyle::small, p.level, juce::Justification::centredRight);
            drawKnob (g, p.pan.toFloat(), (now.pan + 100.0) / 200.0, 0.5, color::on, partHovered (Part::pan));
        }

        if (! p.silence.isEmpty())
        {
            g.setColour (partHovered (Part::silence) ? color::text : color::mute);
            drawText (g, workspace.scene.silenceText (t.number), TextStyle::small, p.silence);
        }

        g.setColour (partHovered (Part::fold) ? color::text : color::text2);
        if (! p.fold.isEmpty())  drawIcon (g, layout.isFolded (t.number) ? Icon::chevronRight : Icon::chevronDown, p.fold.toFloat().translated (-2.0f, 0.0f), 12.0f);
        if (! p.count.isEmpty() && p.silence.isEmpty()) drawText (g, juce::String (t.children) + (t.children == 1 ? " track" : " tracks"), TextStyle::small, p.count);
    }

    if (g.clipRegionIntersects (p.meter))
    {
        const auto& levels = workspace.levels.track (t.number);
        drawMeterBar (g, p.meter.withWidth (meterBar).toFloat(), levels.left.level, levels.left.peak, true);
        drawMeterBar (g, p.meter.withLeft (p.meter.getRight() - meterBar).toFloat(), levels.right.level, levels.right.peak, true);
    }

    // The letters stay clear, because they are what brings it back.
    if (! workspace.scene.isHeard (t.number))
    {
        const juce::Graphics::ScopedSaveState saved (g);
        g.excludeClipRegion (p.mute.getUnion (p.solo));
        g.excludeClipRegion (p.silence);
        g.setColour ((isCurrent ? color::row : t.depth > 0 ? color::grouped : color::panel).withAlpha (1.0f - unheard));
        g.fillRect (p.row);
    }

    drawGroove (g, p.row.withBottom (p.row.getBottom() + 1), 14);
}
}
