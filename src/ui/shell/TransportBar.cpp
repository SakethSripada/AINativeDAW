#include "TransportBar.h"

namespace daw::ui
{
namespace
{
constexpr int exportWidth = 84;      // room for "Export 100%"
constexpr int capsuleHeight = 32, capsuleInset = 2;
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
    : workspace (w), perform (std::move (p)), readout (w), mode ("Mode", { { Icon::none, "Pattern", "Loop the current pattern", shortcutText (Action::patternMode) }, { Icon::none, "Song", "Play the timeline", shortcutText (Action::patternMode) } }),
      meter (w), master (ValueSpec::level ("Master level"), Knob::Size::medium)
{
    setOpaque (true);
    setTitle ("Transport");
    for (auto* c : std::initializer_list<juce::Component*> { &browser, &toStart, &play, &stop, &record, &loop, &readout, &mode, &metronome, &countIn, &typing, &undo, &redo, &exportButton, &review, &meter, &master }) addAndMakeVisible (c);

    const auto connect = [this] (Button& b, Action a)
    {
        b.setTooltip (tooltipFor (a));
        b.onClick = [this, a] { perform (a); };
    };

    connect (toStart, Action::returnToStart);
    connect (play, Action::play);
    connect (loop, Action::loop);
    connect (metronome, Action::metronome);
    connect (record, Action::record);
    connect (countIn, Action::countIn);
    connect (typing, Action::typingKeyboard);
    connect (undo, Action::undo);
    connect (redo, Action::redo);
    connect (exportButton, Action::exportAudio);
    connect (review, Action::showReview);
    connect (browser, Action::toggleBrowser);
    stop.setTooltip ("Stop\t\nStays where it is; press again to return to the start");
    stop.onClick = [this] { if (workspace.transport.isPlaying()) workspace.transport.stop(); else perform (Action::returnToStart); };
    record.setTooltip (tooltipFor (Action::record) + "\nRecords the tracks that are ready, or else the current one");
    countIn.setTooltip (tooltipFor (Action::countIn) + "\nA bar of clicks before recording starts");
    typing.setTooltip (tooltipFor (Action::typingKeyboard) + "\nLetters play notes instead of being shortcuts");
    for (auto* b : { &play, &stop, &record }) b->setFilledIcon (true);
    play.setIconSize (16.0f);
    play.setIconColour (colour::text);
    stop.setIconSize (12.0f);
    record.setIconColour (colour::record);
    record.setOnColour (colour::record);
    loop.setTooltip ("Loop\t" + shortcutText (Action::loop) + "\nRepeats the range at the top of the ruler");

    mode.setSelected (1);
    mode.onChange = [this] (int i) { workspace.setPatternMode (i == 0); update(); };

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

void TransportBar::recordingChanged()
{
    countIn.setToggleState (workspace.recording.hasCountIn(), juce::dontSendNotification);
}

void TransportBar::update()
{
    mode.setSelected (workspace.isPatternMode() ? 0 : 1);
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
    play.setToggleState (workspace.transport.isPlaying(), juce::dontSendNotification);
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
    for (auto* key : { &toStart, &play, &stop, &record, &loop }) place (*key, key == &play ? 40 : 32, capsuleHeight - 2 * capsuleInset, 0);
    capsule.setRight (area.getX() + capsuleInset);
    area.removeFromLeft (capsuleInset + 12);

    place (readout, isNarrow ? Readout::tightWidth : Readout::idealWidth, 36, groupGap - 4);
    place (mode, mode.idealWidth(), size::controlHeight, groupGap);
    place (metronome, option, 30);
    place (countIn, 40, 30);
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
