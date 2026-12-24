#include "TransportBar.h"

namespace daw::ui
{
namespace
{
constexpr int exportWidth = 84;      // room for "Export 100%"
constexpr int capsuleHeight = 32, capsuleInset = 2;
enum LoopChoice { song = 1, bars, clip };
constexpr int narrowWindow = 1200;    // below this everything only fits closer together
}

TransportBar::MasterMeter::MasterMeter (Workspace& w) : workspace (w)
{
    setTitle ("Output level");
    text = decibelText (highest);
    workspace.clock.add (*this);
}

TransportBar::MasterMeter::~MasterMeter()       { workspace.clock.remove (*this); }

void TransportBar::MasterMeter::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    const auto label = area.removeFromRight (textWidth);
    auto bars = area.withSizeKeepingCentre (area.getWidth(), 16).toFloat();
    const auto& levels = workspace.levels.master();
    drawMeterBar (g, bars.removeFromTop (7.0f), levels.left.level, levels.left.peak, false);
    drawMeterBar (g, bars.removeFromBottom (7.0f), levels.right.level, levels.right.peak, false);
    g.setColour (highest > 0.0f ? colour::meterHigh : colour::text2);
    drawText (g, text, TextStyle::body, label, juce::Justification::centredRight);
}

void TransportBar::MasterMeter::frame (double)
{
    const auto& levels = workspace.levels.master();
    const int length = getWidth() - textWidth;
    const std::array<int, 4> now { meterPixels (levels.left.level, length), meterPixels (levels.left.peak, length),
                                   meterPixels (levels.right.level, length), meterPixels (levels.right.peak, length) };
    if (std::exchange (drawn, now) != now) repaint (0, 0, length, getHeight());

    if (const float peak = juce::jmax (levels.left.level, levels.right.level); peak > highest)
    {
        highest = peak;
        if (const auto next = decibelText (peak); std::exchange (text, next) != next) repaint (length, 0, textWidth, getHeight());
    }
}

Hint TransportBar::MasterMeter::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    return { "Highest output level " + text + " dB", { { "Click", "Reset" } } };
}

//==============================================================================
TransportBar::TransportBar (Workspace& w, std::function<void (Action)> p)
    : workspace (w), perform (std::move (p)), readout (w),
      meter (w), master (ValueSpec::level ("Master level"), Knob::Size::medium)
{
    setOpaque (true);
    setTitle ("Transport");
    for (auto* c : std::initializer_list<juce::Component*> { &browser, &toStart, &play, &record, &loop, &loopChoice, &readout, &metronome, &metronomeMenu, &typing, &undo, &redo, &exportButton, &review, &meter, &master }) addAndMakeVisible (c);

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
    record.setTooltip (tooltipFor (Action::record) + "\nRecords the tracks that are ready, or else the current one");
    typing.setTooltip (tooltipFor (Action::typingKeyboard) + "\nLetters play notes instead of being shortcuts");
    for (auto* b : { &play, &record }) b->setFilledIcon (true);
    play.setIconSize (16.0f);
    play.setIconColour (colour::text);
    record.setIconColour (colour::record);
    record.setOnColour (colour::record);
    loop.setTooltip ("Loop\nWith it off, playback stops at the end of the song");
    loop.onClick = [this] { workspace.transport.setLooping (! workspace.transport.isLooping()); };
    loopChoice.onChange = [this] (int id) { chooseLoop (id); };
    metronomeMenu.setTooltip ("Count in, and how to record in a loop");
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
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (metronomeMenu).withStandardItemHeight (24));
}

void TransportBar::update()
{
    undo.setEnabled (workspace.session.canUndo());
    redo.setEnabled (workspace.session.canRedo());
}

void TransportBar::setReviewState (bool isOpen, int numWaiting)
{
    review.setToggleState (isOpen, juce::dontSendNotification);
    review.setIconColour (numWaiting > 0 ? colour::proposal : juce::Colour());
    review.setOnColour (numWaiting > 0 ? colour::proposal : colour::on);
    review.setTooltip (tooltipFor (Action::showReview) + "\n" + (numWaiting == 0 ? juce::String ("What agents propose and what they did") : juce::String (numWaiting) + (numWaiting == 1 ? " proposal waits" : " proposals wait")));
}

void TransportBar::setExportProgress (std::optional<float> progress)
{
    const auto text = progress ? "Export " + juce::String (juce::roundToInt (*progress * 100)) + "%" : juce::String ("Export");
    if (exportButton.getTitle() != text) exportButton.setLabel (text);
}

void TransportBar::frame (double)
{
    const bool isPlaying = workspace.transport.isPlaying();
    play.setToggleState (isPlaying, juce::dontSendNotification);
    play.setIcon (isPlaying ? Icon::stop : Icon::play);
    updateLoop();
    record.setToggleState (workspace.recording.isRecording(), juce::dontSendNotification);
    loop.setToggleState (workspace.transport.isLooping(), juce::dontSendNotification);
    metronome.setToggleState (workspace.transport.isMetronomeOn(), juce::dontSendNotification);
}

void TransportBar::paint (juce::Graphics& g)
{
    g.fillAll (colour::ground);
    drawRaised (g, capsule.toFloat(), shade::capsule, size::radiusSheet);
    g.setColour (juce::Colours::white.withAlpha (0.055f));
    g.fillRect (capsule.reduced (0, 1).withX (play.getX()).withWidth (play.getWidth()));
}

void TransportBar::resized()
{
    const bool isNarrow = getWidth() < narrowWindow;
    const int groupGap = isNarrow ? size::inset : size::groupGap, option = isNarrow ? 28 : 32;
    auto area = getLocalBounds().reduced (size::inset, 0);
    const auto place = [&] (juce::Component& c, int width, int height, int gapAfter = 2)
    {
        c.setBounds (area.removeFromLeft (width).withSizeKeepingCentre (width, height));
        area.removeFromLeft (gapAfter);
    };

    place (browser, 30, 28, size::relatedGap);

    // The keys share one body, so there is nothing between them.
    capsule = area.withHeight (capsuleHeight).withY ((getHeight() - capsuleHeight) / 2);
    area.removeFromLeft (capsuleInset);
    for (auto* key : { &toStart, &play, &record, &loop }) place (*key, key == &play ? 40 : 32, capsuleHeight - 2 * capsuleInset, 0);
    capsule.setRight (area.getX() + capsuleInset);
    area.removeFromLeft (capsuleInset + 4);
    place (loopChoice, 108, size::controlHeight, 12);

    place (readout, isNarrow ? Readout::tightWidth : Readout::idealWidth, 36, groupGap - 4);
    place (metronome, option, 30, 0);
    place (metronomeMenu, 24, 30, 6);
    place (typing, option, 30);

    const auto placeRight = [&] (juce::Component& c, int width, int height, int gapBefore = 2)
    {
        c.setBounds (area.removeFromRight (width).withSizeKeepingCentre (width, height));
        area.removeFromRight (gapBefore);
    };

    placeRight (review, 30, 28, 8);
    placeRight (master, 32, 32, 8);
    placeRight (meter, juce::jlimit (70, 190, area.getWidth() - 90 - exportWidth - 12), 30, 12);
    placeRight (exportButton, exportWidth, 24, groupGap);
    placeRight (redo, 28, 28);
    placeRight (undo, 28, 28);
}
}
