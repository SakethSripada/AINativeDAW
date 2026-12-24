#include "AudioView.h"
#include "commands/RenderJobs.h"
#include "commands/Properties.h"
#include "ui/audio/MashupPanel.h"
#include "model/Clips.h"

namespace daw::ui
{
namespace
{
constexpr int rulerHeight = 24, knobWidth = 62, actionRow = 32, knobRow = 76, shortestWave = 60;
constexpr int automaticId = 1;                          // the materials follow

/** As fine as the project stores it from here. */
double rounded (double v, commands::Unit unit)
{
    return unit == commands::Unit::decibels || unit == commands::Unit::semitones ? std::round (v * 10.0) / 10.0 : std::round (v);
}

ValueSpec specFor (juce::String name, juce::NormalisableRange<double> range, double initial, commands::Unit unit)
{
    ValueSpec spec;
    spec.name = std::move (name);
    spec.range = std::move (range);
    spec.initial = initial;
    spec.print = [unit] (double v)
    {
        if (unit == commands::Unit::decibels) return decibelText (v) + " dB";
        const auto number = toJuce (commands::printNumber (rounded (v, unit), commands::Unit::none));
        return number.replaceCharacter ('-', 0x2212) + " " + toJuce (std::string (commands::unitSuffix (unit)));
    };
    return spec;
}

/** Dragged, a pitch goes from key to key, and by cents with Shift. */
double pitchFor (double v, bool isDragged, juce::ModifierKeys mods)     { return isDragged && ! mods.isShiftDown() ? std::round (v) : v; }

/** Turned halfway, the knob is at the middle. */
juce::NormalisableRange<double> rangeAround (double low, double middle, double high)
{
    juce::NormalisableRange<double> range (low, high);
    range.setSkewForCentre (middle);
    return range;
}
}

AudioView::AudioView (Workspace& w) : state (w), wave (state), workspace (w), header (state), ruler (wave)
{
    using commands::Unit;
    setOpaque (true);
    setTitle ("Audio");
    for (auto* c : std::initializer_list<juce::Component*> { &header, &tools, &grid, &follow, &lead, &fit, &chop, &mix, &stretch, &loop, &reverse, &normalize, &keepPitch, &ruler, &wave }) addAndMakeVisible (c);

    add ("gain",    Unit::decibels,     "Gain",     rangeAround (-60, -6, 24), 0, false);
    add ("pitch",   Unit::semitones,    "Pitch",    { -24, 24 }, 0, true);
    add ("speed",   Unit::percent,      "Speed",    rangeAround (25, 100, 400), 100, true);
    add ("fadeIn",  Unit::milliseconds, "Fade in",  rangeAround (0, 400, 5000), 0, false);
    add ("fadeOut", Unit::milliseconds, "Fade out", rangeAround (0, 400, 5000), 0, false);
    connectButtons();

    std::vector<Dropdown::Item> grids { { snapOffId, "Off" }, { adaptiveId, "Adaptive" } };
    for (auto& g : gridChoices (workspace.scene.bar())) if (g.ticks <= workspace.scene.bar()) grids.push_back ({ (int) g.ticks, g.name, {}, grids.size() == 2 });
    grid.setItems (std::move (grids));
    grid.setSelected (gridId (state.grid));
    grid.onChange = [this] (int id) { state.grid = gridOf (id); wave.repaint(); repaint (magnetArea); };
    tools.onChange = [this] (int i) { workspace.setTool (i == 1 ? Tool::slice : Tool::pointer); };

    wave.onMoved = [this] { ruler.repaint(); };
    wave.onPlayhead = [this] (int x) { ruler.setPlayhead (x); };
    wave.onAnalyzed = [this] { header.update(); updateStretch(); };
    wave.extendMenu = [this] (juce::PopupMenu& menu)
    {
        for (auto* b : { &fit, &lead, &chop, &reverse, &normalize })
            menu.addItem (b->getName(), true, b->getToggleState(), [b] { b->onClick(); });
        menu.addItem ("Split into tones and hits", [this] { runOnClip ("Split clip", "audio.split", ", into=hits"); });
        menu.addItem ("Split into center and sides", [this] { runOnClip ("Split clip", "audio.split", ", into=center"); });
        menu.addItem ("Bounce with the effects of the track", [this] { runOnClip ("Bounce clip", "clip.bounce"); });
        menu.addItem ("Make a new file of this clip", [this] { runOnClip ("Bounce clip", "clip.bounce", ", effects=off"); });
        menu.addSeparator();
        menu.addItem ("Show the whole file", [this] { wave.showWhole(); });
        menu.addItem ("Show the part that plays", [this] { wave.zoomToPart(); });
    };
    header.onReplace = [this] { chooseFile(); };

    workspace.addListener (this);
    workspace.selection.addListener (this);
    toolChanged();
    update();
}

AudioView::~AudioView()
{
    workspace.selection.removeListener (this);
    workspace.removeListener (this);
}

void AudioView::connectButtons()
{
    for (auto [button, property] : { std::pair (&follow, "follow"), std::pair (&loop, "loop"), std::pair (&reverse, "reverse"), std::pair (&keepPitch, "keepPitch") })
        button->onClick = [this, button = button, property = property]
        {
            if (state.item() != nullptr) workspace.setProperty ({ Kind::clip, state.clip }, property, button->getToggleState() ? "off" : "on");
        };

    fit.onClick = [this] { runOnClip ("Fit to the song", "audio.fit"); };
    lead.onClick = [this] { runOnClip ("Song follows clip", "audio.lead"); };
    chop.onClick = [this] { runOnClip ("Cut into pads", "audio.chop"); };
    normalize.onClick = [this] { runOnClip ("Normalize", "audio.normalize"); };

    mix.onClick = [this] { showMashup (workspace, *this); };
    mix.setTooltip ("Mix songs\t\nPuts songs or loops on tracks in one tempo and key, together or one after another");
    follow.setTooltip ("Follow the song's tempo\t\nStretches the file so that its beats stay on the beats of the song");
    fit.setTooltip ("Fit to the song\t\nFinds the beat and the key of this clip and brings both to the song's");
    lead.setTooltip ("Song follows this\t\nGives the song the tempo, the bars and the key of this clip");
    chop.setTooltip ("Cut into pads\t\nCuts the clip at its hits and puts each piece on its own key, on a new track");
    normalize.setTooltip ("Normalize\t\nSets the gain so that the loudest moment is just below the limit");
    reverse.setTooltip ("Reverse\t\nPlays the clip backward");
    loop.setTooltip ("Loop\t\nStarts again at the end, for as long as the clip lasts");

    stretch.onChange = [this] (int id)
    {
        constexpr const char* names[] = { "auto", "drums", "voice", "song" };
        workspace.setProperty ({ Kind::clip, state.clip }, "stretch", names[id - automaticId]);
    };
}

/** What has to be recorded goes on in the background; the others take a second at most. */
void AudioView::runOnClip (const char* label, const char* command, const char* arguments)
{
    if (state.item() == nullptr) return;
    const auto script = juce::String (command) + "(" + toJuce (Ref { Kind::clip, state.clip }.toString()) + arguments + ")";
    if (commands::RenderJobs::isNeededFor (script.toStdString())) return workspace.render (label, script);
    juce::MouseCursor::showWaitCursor();
    workspace.run (label, script);
    juce::MouseCursor::hideWaitCursor();
}

void AudioView::add (const char* property, commands::Unit unit, juce::String name, juce::NormalisableRange<double> range, double initial, bool startsInMiddle)
{
    auto& s = *settings.emplace_back (new Setting { property, unit, Knob (specFor (std::move (name), std::move (range), initial, unit), Knob::Size::normal, startsInMiddle), {}, {} });
    addAndMakeVisible (s.knob);

    s.knob.onBegin = [this, &s] { change.emplace (workspace, "Change " + s.knob.spec().name.toLowerCase()); };
    s.knob.onEnd = [this] (bool shouldKeep) { if (change) { if (shouldKeep) change->commit(); change.reset(); } };
    s.knob.onChange = [this, &s] (double v)
    {
        if (state.item() == nullptr || ! change) return;
        if (juce::StringRef (s.property) == juce::StringRef ("pitch")) v = pitchFor (v, s.knob.isMouseButtonDown(), juce::ModifierKeys::currentModifiers);
        if (const auto done = change->update ({ { { Kind::clip, state.clip }, s.property, commands::printNumber (rounded (v, s.unit), s.unit) } }); ! done) workspace.report (done.error());
    };
}

bool AudioView::canPerform (Action a) const
{
    const auto known = { Action::zoomIn, Action::zoomOut, Action::zoomToFit, Action::zoomToSelection, Action::finerGrid, Action::coarserGrid, Action::pointerTool, Action::sliceTool };
    return state.item() != nullptr && std::ranges::find (known, a) != known.end();
}

void AudioView::perform (Action a)
{
    switch (a)
    {
        case Action::zoomIn:            return wave.timeline.zoomAround (wave.getWidth() / 2.0, 1.5);
        case Action::zoomOut:           return wave.timeline.zoomAround (wave.getWidth() / 2.0, 1.0 / 1.5);
        case Action::zoomToFit:         return wave.showWhole();
        case Action::zoomToSelection:   return wave.zoomToPart();
        case Action::pointerTool:       return workspace.setTool (Tool::pointer);
        case Action::sliceTool:         return workspace.setTool (Tool::slice);
        case Action::finerGrid:
        case Action::coarserGrid:
            state.grid = steppedGrid (state.step(), a == Action::finerGrid, workspace.scene.bar());
            grid.setSelected (gridId (state.grid));
            wave.repaint();
            return repaint (magnetArea);
        default: return;
    }
}

/** Takes back what a knob or the tempo is just being turned to. */
bool AudioView::keyPressed (const juce::KeyPress& key)
{
    if (key != juce::KeyPress::escapeKey || (! change && ! header.isChanging())) return false;
    change.reset();
    header.cancelChange();
    update();
    return true;
}

Knob& AudioView::knob (juce::StringRef property)
{
    return (*std::find_if (settings.begin(), settings.end(), [&] (auto& s) { return property == juce::StringRef (s->property); }))->knob;
}

Button& AudioView::toggle (juce::StringRef property)
{
    return property == juce::StringRef ("follow") ? follow : property == juce::StringRef ("loop") ? loop : property == juce::StringRef ("reverse") ? reverse : keepPitch;
}

void AudioView::update()
{
    wave.clipChanged();
    const auto* clip = state.item();
    if (clip == nullptr || ! clip->audio) return;
    const auto& project = workspace.session.project();
    const Ref ref { Kind::clip, clip->number };

    if (const auto* track = workspace.scene.track (clip->owner); track != nullptr && std::exchange (arcColor, track->color) != track->color)
        for (auto& s : settings) s->knob.setArcColor (track->color);

    for (auto& s : settings)
        if (const auto property = commands::findProperty (project, ref, s->property)) s->knob.setValue (juce::String (property->get (project, ref)).getDoubleValue());

    const auto& r = state.reading;
    follow.setToggleState (r.followsTempo, juce::dontSendNotification);
    loop.setToggleState (r.loops, juce::dontSendNotification);
    reverse.setToggleState (r.reversed, juce::dontSendNotification);
    keepPitch.setToggleState (r.followsTempo || r.keepsPitch, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &knob ("speed"), &keepPitch }) c->setVisible (! r.followsTempo);       // the song decides then

    header.update();
    updateStretch();
    resized();
    repaint();
}

void AudioView::updateStretch()
{
    const auto found = daw::clips::find (workspace.session.project(), state.clip);
    if (found.audio == nullptr) return;
    const auto material = daw::audioclips::materialOf (*found.audio);
    constexpr const char* names[] = { "drums", "voice", "song" };
    const auto automatic = "Automatic" + (state.analysis != nullptr ? " (" + juce::String (names[(int) state.analysis->material]) + ")" : juce::String());
    stretch.setItems ({ { automaticId, automatic }, { automaticId + 1, "Drums", {}, true }, { automaticId + 2, "Voice" }, { automaticId + 3, "Whole song" } });
    stretch.setSelected (material ? automaticId + 1 + (int) *material : automaticId);
}

void AudioView::chooseFile()
{
    const auto* clip = state.item();
    if (clip == nullptr) return;
    chooser = std::make_unique<juce::FileChooser> ("Use another file", clip->audio->file, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, number = clip->number] (const juce::FileChooser& c)
                          {
                              if (c.getResult() != juce::File()) workspace.setProperty ({ Kind::clip, number }, "file", c.getResult().getFullPathName());
                          });
}

//==============================================================================
void AudioView::resized()
{
    auto area = getLocalBounds();
    header.setBounds (area.removeFromTop (size::toolbar));

    const auto place = [] (juce::Rectangle<int>& row, juce::Component& c, int width, int gap)
    {
        c.setBounds (row.removeFromLeft (width).withSizeKeepingCentre (width, size::controlHeight));
        row.removeFromLeft (gap);
    };

    auto actions = area.removeFromTop (actionRow).reduced (size::inset, 0);
    place (actions, tools, tools.idealWidth(), size::groupGap);
    magnetArea = actions.removeFromLeft (14);
    actions.removeFromLeft (6);
    place (actions, grid, 84, size::groupGap);
    for (auto* b : { &follow, &fit, &lead, &chop, &mix }) place (actions, *b, b->idealWidth(), size::relatedGap);

    // Without room for the waveform there would be nothing to edit, so the knobs go first.
    const bool showsKnobs = area.getHeight() >= knobRow + rulerHeight + shortestWave;
    auto row = showsKnobs ? area.removeFromTop (knobRow).reduced (size::inset, 0) : juce::Rectangle<int>();

    for (auto& s : settings)
    {
        const bool isShown = showsKnobs && ! (s->property == std::string_view ("speed") && state.reading.followsTempo);
        s->knob.setVisible (isShown);
        if (! isShown) continue;
        auto cell = row.removeFromLeft (knobWidth).withTrimmedTop (4);
        s->knob.setBounds (cell.removeFromTop (40).withSizeKeepingCentre (40, 40));
        s->label = cell.removeFromTop (15);
        s->value = cell.removeFromTop (13);
    }

    row.removeFromLeft (size::groupGap);
    auto top = row.withTrimmedTop (10).withHeight (size::controlHeight);
    auto below = top.translated (0, size::controlHeight + size::relatedGap);
    for (auto* c : std::initializer_list<juce::Component*> { &stretch, &loop, &reverse, &normalize }) c->setVisible (showsKnobs);
    keepPitch.setVisible (showsKnobs && ! state.reading.followsTempo);
    stretchLabel = top.removeFromLeft (52);
    place (top, stretch, 128, size::relatedGap);
    if (keepPitch.isVisible()) place (top, keepPitch, keepPitch.idealWidth(), size::relatedGap);
    for (auto* b : { &loop, &reverse, &normalize }) place (below, *b, b->idealWidth(), size::relatedGap);

    ruler.setBounds (area.removeFromTop (rulerHeight));
    wave.setBounds (area);
}

void AudioView::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    g.setColour (state.grid == 0 ? color::textOff : color::text2);
    drawIcon (g, Icon::magnet, magnetArea.toFloat(), 14.0f);

    if (stretch.isVisible())
    {
        g.setColour (color::text2);
        drawText (g, "Stretch", TextStyle::body, stretchLabel);
    }

    for (auto& s : settings)
        if (s->knob.isVisible())
        {
            g.setColour (color::text2);
            drawText (g, s->knob.spec().name, TextStyle::small, s->label, juce::Justification::centred);
            g.setColour (color::text);
            drawText (g, s->knob.text(), TextStyle::small, s->value, juce::Justification::centred);
        }
}
}
