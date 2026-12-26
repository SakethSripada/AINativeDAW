#include "TransportBar.h"
#include "ui/shell/Views.h"
#include "ui/support/Motion.h"

namespace daw::ui
{
namespace
{
constexpr int exportWidth = 88;      // room for "Export 100%"
constexpr int keyWidth = 34, keyHeight = 32, playWidth = 42, chevronWidth = 24;
constexpr int bodyHeight = 40, bodyInset = 4, keyGap = 3;           // of the glass that keys, the display and the meter lie on
constexpr float iconSize = 16.0f;
enum LoopChoice { song = 1, bars, clip };

/** Below the first width everything stands closer together and a word goes, below the second the views are left to
    their tabs and keys, and below the last what else can wait goes too. */
constexpr int narrowWindow = 1580, withoutViews = 1400, smallWindow = 1230;
constexpr std::array viewRow { View::song, View::steps, View::notes, View::sound, View::mixer };

Button buttonFor (View v)      { return { findAction (Views::actionOf (v))->name, Views::iconOf (v), {}, Button::Face::lit }; }
}

TransportBar::MasterMeter::MasterMeter (Workspace& w) : workspace (w)
{
    setTitle ("Output level");
    workspace.clock.add (*this);
}

TransportBar::MasterMeter::~MasterMeter()       { workspace.clock.remove (*this); }

void TransportBar::MasterMeter::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().toFloat(), size::radiusSheet, color::deep);
    auto both = bars().withSizeKeepingCentre (bars().getWidth(), 17).toFloat();
    const auto& levels = workspace.levels.master();
    drawMeterBar (g, both.removeFromTop (6.0f), levels.left.level, levels.left.peak, false, color::panel);
    drawMeterBar (g, both.removeFromBottom (6.0f), levels.right.level, levels.right.peak, false, color::panel);

    // Marks between the two, closer together toward the top as the levels are.
    for (float db : { -36.0f, -24.0f, -12.0f, -6.0f, 0.0f })
    {
        g.setColour (db < 0.0f ? color::textOff : color::text3);
        g.fillRect (both.getX() + (float) meterPixels (db, bars().getWidth() - 1), both.getY() + 1.0f, 1.0f, both.getHeight() - 2.0f);
    }

    g.setColour (levels.highest > 0.0f ? color::meterHigh : color::text2);
    drawText (g, text, TextStyle::small, getLocalBounds().removeFromRight (textWidth).withTrimmedRight (9), juce::Justification::centredRight);
}

void TransportBar::MasterMeter::frame (double)
{
    const auto& levels = workspace.levels.master();
    const int length = bars().getWidth();
    const std::array<int, 4> now { meterPixels (levels.left.level, length), meterPixels (levels.left.peak, length),
                                   meterPixels (levels.right.level, length), meterPixels (levels.right.peak, length) };
    if (std::exchange (drawn, now) != now) repaint (bars());

    if (const auto next = decibelText (levels.highest); std::exchange (text, next) != next) repaint (getLocalBounds().removeFromRight (textWidth));
}

Hint TransportBar::MasterMeter::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    return { "Highest output level " + text + " dB", { { "Click", "Reset" } } };
}

//==============================================================================
TransportBar::TransportBar (Workspace& w, std::function<void (Action)> p, std::function<juce::PopupMenu()> pluginsMenu)
    : workspace (w), perform (std::move (p)),
      views { buttonFor (viewRow[0]), buttonFor (viewRow[1]), buttonFor (viewRow[2]), buttonFor (viewRow[3]), buttonFor (viewRow[4]) }, readout (w),
      meter (w), master (ValueSpec::level ("Master level"), Knob::Size::bar)
{
    setOpaque (true);
    setTitle ("Transport");
    for (auto* c : std::initializer_list<juce::Component*> { &browser, &toStart, &play, &record, &loop, &loopChoice, &readout, &metronome, &metronomeMenu, &typing, &save, &undo, &redo, &plugins, &exportButton, &history, &review, &meter, &master }) addAndMakeVisible (c);
    for (auto& v : views) addAndMakeVisible (v);

    const auto connect = [this] (Button& b, Action a)
    {
        b.setTooltip (tooltipFor (a));
        b.onClick = [this, a] { perform (a); };
    };

    connect (toStart, Action::returnToStart);
    connect (play, Action::play);
    connect (metronome, Action::metronome);
    connect (record, Action::record);
    connect (typing, Action::typingKeyboard);
    connect (undo, Action::undo);
    connect (redo, Action::redo);
    connect (exportButton, Action::exportAudio);
    connect (review, Action::showReview);
    connect (browser, Action::toggleBrowser);
    connect (save, Action::save);
    connect (history, Action::showHistory);
    for (std::size_t i = 0; i < views.size(); ++i) connect (views[i], Views::actionOf (viewRow[i]));
    plugins.setTooltip ("Add an instrument, effect or plugin, or open one of the song");
    plugins.setMenu (std::move (pluginsMenu));
    record.setTooltip (tooltipFor (Action::record) + "\nRecords the tracks that are ready, or else the current one");
    typing.setTooltip (tooltipFor (Action::typingKeyboard) + "\nLetters play notes instead of being shortcuts");
    for (auto* b : { &browser, &toStart, &record, &loop, &metronome, &typing, &save, &undo, &redo, &plugins, &history, &review }) b->setIconSize (iconSize);
    for (auto& v : views) v.setIconSize (iconSize);
    for (auto* b : { &loop, &metronome, &typing }) b->setOnColor (color::lamp);

    // Playing and recording stand out from what is only switched on.
    for (auto* b : { &browser, &loop, &metronome, &typing, &history, &review }) b->setGlow (0.15f);
    for (auto& v : views) v.setGlow (0.15f);
    for (auto* b : { &play, &record }) b->setFilledIcon (true);
    play.setIconSize (18.0f);
    play.setOnColor (color::lamp);
    loopChoice.setFlat (true);
    play.setIconColor (color::text);
    record.setIconColor (color::record);
    record.setOnColor (color::record);
    loop.setTooltip ("Loop\nWith it off, playback stops at the end of the song");
    loop.onClick = [this] { workspace.transport.setLooping (! workspace.transport.isLooping()); };
    loopChoice.onChange = [this] (int id) { chooseLoop (id); };
    metronomeMenu.setTooltip ("Count in, takes and metronome volume");
    metronomeMenu.setIconSize (10.0f);
    metronomeMenu.onClick = [this] { showMetronomeMenu(); };

    master.onBegin = [this] { masterDrag.emplace (workspace, "Master level"); };
    master.onChange = [this] (double v) { if (masterDrag) (void) masterDrag->update ({ { { Kind::master, 0 }, "vol", juce::String (v, 2).toStdString() } }); };
    master.onEnd = [this] (bool shouldKeep) { if (masterDrag && shouldKeep) masterDrag->commit(); masterDrag.reset(); sceneChanged (Scene::mixer); };

    workspace.addListener (this);
    workspace.session.addListener (this);
    workspace.clock.add (*this);
    sceneChanged (Scene::everything);
    update();
}

TransportBar::~TransportBar()
{
    workspace.clock.remove (*this);
    workspace.session.removeListener (this);
    workspace.removeListener (this);
}

void TransportBar::sceneChanged (int parts)
{
    if ((parts & Scene::mixer) != 0 && ! master.isMouseButtonDown()) master.setValue (workspace.scene.masterVolume());
}

void TransportBar::updateLoop()
{
    const auto& transport = workspace.transport;

    if (const auto range = transport.chosenRange(); namedBars != range)
    {
        namedBars = range;
        const auto& map = workspace.scene.bars();
        const int first = map.barAt (range.start), last = map.barAt (std::max (range.start, range.end - 1));
        const auto text = range.end <= range.start ? juce::String ("Selected bars")
                        : first == last ? "Bar " + juce::String (first) : "Bars " + juce::String (first) + " to " + juce::String (last);
        loopChoice.setItems ({ { LoopChoice::song, "Song" }, { LoopChoice::bars, text }, { LoopChoice::clip, "This clip" } });
    }

    const auto mode = transport.loopMode();
    loopChoice.setSelected (mode == LoopMode::song ? LoopChoice::song : mode == LoopMode::range ? LoopChoice::bars : LoopChoice::clip);
}

void TransportBar::chooseLoop (int id)
{
    auto& transport = workspace.transport;
    if (id == LoopChoice::song)     transport.setLoopMode (LoopMode::song);
    if (id == LoopChoice::clip)     workspace.loopCurrentClip();

    if (id == LoopChoice::bars)
    {
        if (const auto range = transport.chosenRange(); range.end > range.start) transport.setLoopMode (LoopMode::range);
        else if (const auto selected = workspace.selection.range())
        {
            transport.setLoopRange ({ selected->start, selected->end });
            transport.setLooping (true);
        }
        else workspace.report ({ "drag along the bar numbers to choose what to loop" });
    }

    updateLoop();
}

void TransportBar::showMetronomeMenu()
{
    juce::PopupMenu menu;
    const auto add = [&] (Action a, bool isOn)
    {
        juce::PopupMenu::Item row (findAction (a)->name);
        row.shortcutKeyDescription = shortcutText (a);
        row.isTicked = isOn;
        row.action = [this, a] { perform (a); };
        menu.addItem (std::move (row));
    };

    add (Action::countIn, workspace.recording.hasCountIn());
    add (Action::keepPasses, workspace.recording.keepsPassesAsTakes());

    menu.addSectionHeader ("Metronome volume");
    auto& transport = workspace.transport;
    for (const auto& [volume, name] : { std::pair { metronome::Volume::quiet, "Quiet" }, { metronome::Volume::normal, "Normal" }, { metronome::Volume::loud, "Loud" } })
        menu.addItem (name, true, transport.metronomeVolume() == volume, [&transport, volume] { transport.setMetronomeVolume (volume); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (metronomeMenu).withStandardItemHeight (24));
}

void TransportBar::update()
{
    undo.setEnabled (workspace.session.canUndo());
    redo.setEnabled (workspace.session.canRedo());
}

void TransportBar::setOpenViews (const std::vector<View>& open)
{
    const auto light = [&] (Button& b, View v) { b.setToggleState (std::find (open.begin(), open.end(), v) != open.end(), juce::dontSendNotification); };
    light (browser, View::library);
    light (history, View::history);
    for (std::size_t i = 0; i < views.size(); ++i) light (views[i], viewRow[i]);
}

void TransportBar::setReviewState (bool isOpen, int numWaiting)
{
    review.setToggleState (isOpen, juce::dontSendNotification);
    review.setIconColor (numWaiting > 0 ? color::proposal : juce::Colour());
    review.setOnColor (numWaiting > 0 ? color::proposal : color::on);
    review.setTooltip (tooltipFor (Action::showReview) + "\n" + (numWaiting == 0 ? juce::String ("What agents propose and what they did") : juce::String (numWaiting) + (numWaiting == 1 ? " proposal waits" : " proposals wait")));
}

void TransportBar::setExportProgress (std::optional<float> progress)
{
    const auto text = progress ? "Export " + juce::String (juce::roundToInt (*progress * 100)) + "%" : juce::String ("Export");
    if (exportButton.getTitle() != text) exportButton.setLabel (text);
}

void TransportBar::frame (double seconds)
{
    const bool isPlaying = workspace.transport.isPlaying();
    play.setToggleState (isPlaying, juce::dontSendNotification);
    play.setIcon (isPlaying ? Icon::stop : Icon::play);
    updateLoop();
    const bool isRecording = workspace.recording.isRecording();
    record.setToggleState (isRecording, juce::dontSendNotification);

    // It breathes, in steps that nobody can tell apart.
    const auto breath = 0.65f + 0.35f * (float) std::sin (seconds * juce::MathConstants<double>::twoPi / 1.6);
    record.setGlow (! isRecording ? 0.6f : motion::isReduced ? 1.0f : std::round (breath * 24.0f) / 24.0f);
    loop.setToggleState (workspace.transport.isLooping(), juce::dontSendNotification);
    metronome.setToggleState (workspace.transport.isMetronomeOn(), juce::dontSendNotification);
}

void TransportBar::paint (juce::Graphics& g)
{
    g.fillAll (color::ground);
    for (auto& glass : { viewGroup, console }) drawSunk (g, glass.toFloat(), size::radiusSheet, color::deep);

    // What is looped goes with the key that loops, and the display begins after it.
    g.setColour (color::separator);
    for (int x : { loop.getX() - 5, displayStart }) g.fillRect (console.withX (x).withWidth (1).reduced (0, 10));
}

void TransportBar::resized()
{
    const int width = getWidth();
    const bool isNarrow = width < narrowWindow, isSmall = width < smallWindow, hasViews = width >= withoutViews;
    const int groupGap = isNarrow ? 10 : size::groupGap;
    auto area = getLocalBounds().withTrimmedLeft (size::gutter).withTrimmedRight (size::inset);
    const auto body = [] (juce::Rectangle<int> r) { return r.withSizeKeepingCentre (r.getWidth(), bodyHeight); };

    for (auto* b : { &save, &history, &typing }) b->setVisible (! isSmall);
    for (auto& v : views) v.setVisible (hasViews);
    plugins.setLabel (isNarrow ? "" : "Plugins");

    const auto placeLeft = [&] (juce::Rectangle<int>& from, juce::Component& c, int w, int gapAfter = 0)
    {
        c.setBounds (from.removeFromLeft (w).withSizeKeepingCentre (w, keyHeight));
        from.removeFromLeft (gapAfter);
    };

    const auto placeRight = [&] (juce::Component& c, int w, int gapBefore = 0)
    {
        c.setBounds (area.removeFromRight (w).withSizeKeepingCentre (w, keyHeight));
        area.removeFromRight (gapBefore);
    };

    // What one sees.
    const int numCells = hasViews ? 1 + (int) views.size() : 1;
    viewGroup = area.withWidth (2 * bodyInset + numCells * (keyWidth + keyGap) - keyGap).withSizeKeepingCentre (2 * bodyInset + numCells * (keyWidth + keyGap) - keyGap, bodyHeight);
    auto cells = viewGroup.reduced (bodyInset);
    placeLeft (cells, browser, keyWidth, keyGap);
    if (hasViews) for (auto& v : views) placeLeft (cells, v, keyWidth, keyGap);
    area.removeFromLeft (viewGroup.getWidth() + groupGap - 4);

    if (! isSmall) placeLeft (area, save, keyHeight);
    placeLeft (area, undo, keyHeight);
    placeLeft (area, redo, keyHeight, groupGap - 4);

    // What goes out.
    placeRight (review, keyHeight);
    if (! isSmall) placeRight (history, keyHeight);
    area.removeFromRight (isNarrow ? 4 : 8);
    placeRight (master, 32, 6);

    // Playing is in the middle of the window where there is room for that, and the meter takes what is left over.
    const int loopWidth = isNarrow ? 86 : 104, readoutWidth = readout.setFields (isNarrow, ! isSmall);
    const int playingWidth = bodyInset + 3 * keyWidth + playWidth + 2 * keyGap + 9 + loopWidth;
    const int consoleWidth = playingWidth + 5 + readoutWidth;
    const int middle = consoleWidth + 8 + keyWidth + chevronWidth + (isSmall ? 0 : keyWidth);
    const int pluginsWidth = isNarrow ? keyWidth : 96;
    const int leftForMeter = area.getWidth() - middle - pluginsWidth - exportWidth - size::relatedGap - 2 * groupGap;

    meter.setBounds (body (area.removeFromRight (juce::jlimit (84, 176, leftForMeter))));
    area.removeFromRight (groupGap);
    placeRight (exportButton, exportWidth, size::relatedGap);
    placeRight (plugins, pluginsWidth, groupGap);

    auto center = area.withX (juce::jlimit (area.getX(), juce::jmax (area.getX(), area.getRight() - middle), (width - middle) / 2)).withWidth (middle);
    console = body (center.removeFromLeft (consoleWidth));
    center.removeFromLeft (8);
    readout.setBounds (console.withLeft (console.getRight() - readoutWidth));
    auto keys = console.withWidth (playingWidth).withTrimmedLeft (bodyInset).reduced (0, bodyInset);
    for (auto* key : { &toStart, &play, &record })
    {
        key->setBounds (keys.removeFromLeft (key == &play ? playWidth : keyWidth));
        keys.removeFromLeft (key == &record ? 9 : keyGap);
    }
    loop.setBounds (keys.removeFromLeft (keyWidth));
    loopChoice.setBounds (keys);
    displayStart = keys.getRight() + 2;

    placeLeft (center, metronome, keyWidth);
    placeLeft (center, metronomeMenu, chevronWidth);
    if (! isSmall) placeLeft (center, typing, keyWidth);
}
}
