#include "MashupPanel.h"
#include "audio/FileAnalysis.h"
#include "base/Text.h"
#include "model/Clips.h"

namespace daw::ui
{
MashupPanel::MashupPanel (Workspace& w, std::vector<juce::File> files) : workspace (w)
{
    setTitle ("Mix songs");
    for (auto* c : std::initializer_list<juce::Component*> { &addFile, &make, &order, &over }) addAndMakeVisible (c);
    over.setItems ({ { 4, "over 4 bars" }, { 8, "over 8 bars" }, { 16, "over 16 bars" }, { 32, "over 32 bars" } });
    over.setSelected (8);
    order.onChange = [this] (int) { update(); };
    addFile.onClick = [this] { chooseFiles(); };
    make.onClick = [this] { run(); };
    setSize (idealWidth, idealHeight);
    for (auto& file : files) add (file);
    update();
}

void MashupPanel::add (const juce::File& file)
{
    constexpr std::size_t most = 6;
    if (list.size() >= most || std::ranges::any_of (list, [&] (auto& row) { return row.file == file; })) return;
    list.push_back ({ file, {}, {}, {}, {} });
    audio::analyzeSoon (file);
    startTimerHz (5);
    update();
}

void MashupPanel::remove (int row)
{
    if (row < 0 || row >= (int) list.size()) return;
    list.erase (list.begin() + row);
    update();
}

/** Listening to a song takes a second or so, in the background. */
void MashupPanel::update()
{
    auto& engine = workspace.session.project().edit().engine;
    bool isWaiting = false;

    for (auto& row : list)
    {
        if (row.source || row.problem.isNotEmpty()) continue;
        if (const auto info = daw::audioclips::examine (engine, row.file); ! info)      row.problem = juce::String (info.error().message);
        else if (info->seconds > 20 * 60)                                               row.problem = "It is longer than 20 minutes";
        else if (audio::knownAnalysis (row.file) == nullptr)                            isWaiting = true;
        else if (auto source = commands::readMashupSource (engine, row.file))           row.source = std::move (*source);
        else                                                                            row.problem = juce::String (source.error().message);
    }

    if (! isWaiting) stopTimer();

    std::vector<commands::MashupSource> sources;
    for (auto& row : list) if (row.source) sources.push_back (*row.source);
    const auto plan = commands::planFor (workspace.session.project(), sources);

    for (std::size_t i = 0; auto& row : list)
    {
        row.found = row.change = {};
        if (! row.source) continue;
        const auto& part = row.source->part;
        row.found = (part.tempo > 0 ? juce::String (part.tempo, 1) + " BPM" : juce::String ("No beat")) + (part.key ? ", " + part.key->name() : juce::String());
        const auto text = commands::describeChange (plan.changes[i++]);
        row.change = text == "as it is" ? "Plays as it is" : "Plays " + toJuce (text);
    }

    const bool isGiven = ! daw::clips::all (workspace.session.project()).empty();
    summary = sources.empty() ? juce::String()
                              : (isGiven ? "The song stays at " : "The song will be at ") + juce::String (plan.tempo, 1) + " BPM" + (plan.key ? ", " + plan.key->name() : juce::String());
    if (isWaiting) summary = "Listening...";

    over.setEnabled (order.getSelected() == 1);
    make.setEnabled (sources.size() >= 2 && ! isWaiting && plan.tempo > 0);
    make.setReasonWhenDisabled (isWaiting ? "The songs are still being listened to" : "Add two songs or loops with a beat");
    repaint();
}

void MashupPanel::chooseFiles()
{
    chooser = std::make_unique<juce::FileChooser> ("Add songs or loops", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [safe = juce::Component::SafePointer (this)] (const juce::FileChooser& c) { if (safe != nullptr) for (auto& file : c.getResults()) safe->add (file); });
}

void MashupPanel::run()
{
    commands::MashupMake::Args args;
    for (auto& row : list) if (row.source) args.files.push_back (row.file.getFullPathName().toStdString());
    if (order.getSelected() == 1)
    {
        args.order = "after";
        args.over = commands::Beats { over.getSelected() * workspace.scene.bar(), over.getSelected() };
    }

    const auto numbers = [&] { std::vector<int> list; for (auto& c : workspace.scene.clipList()) list.push_back (c.number); return list; };
    const auto before = numbers();
    if (! workspace.perform<commands::MashupMake> (args, "Mix songs")) return;

    // The new tracks can lie below what is seen.
    for (auto& c : workspace.scene.clipList())
        if (std::ranges::find (before, c.number) == before.end()) { workspace.selection.selectClip (c.number, c.owner, 0); break; }
    if (workspace.onDone) workspace.onDone (juce::String ((int) args.files.size()) + " songs are on new tracks now, below the others");
    if (onClose) onClose();
}

//==============================================================================
void MashupPanel::mouseUp (const juce::MouseEvent& e)
{
    for (int i = 0; i < (int) list.size(); ++i)
        if (rowArea (i).removeFromRight (30).contains (e.getPosition())) return remove (i);
}

void MashupPanel::resized()
{
    auto bottom = getLocalBounds().reduced (size::inset).removeFromBottom (size::primaryHeight);
    addFile.setBounds (bottom.removeFromLeft (addFile.idealWidth()));
    bottom.removeFromLeft (size::groupGap);
    order.setBounds (bottom.removeFromLeft (order.idealWidth()).withSizeKeepingCentre (order.idealWidth(), size::controlHeight));
    bottom.removeFromLeft (size::relatedGap);
    over.setBounds (bottom.removeFromLeft (104).withSizeKeepingCentre (104, size::controlHeight));
    make.setBounds (bottom.removeFromRight (make.idealWidth()));
}

void MashupPanel::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    g.setColour (color::text2);
    drawText (g, "Finds the tempo, the key and the bars of each and makes them fit with as little change as possible.", TextStyle::body, { size::inset, 8, getWidth() - 2 * size::inset, 18 });

    if (list.empty())
        drawText (g, "Add two songs or loops, or drop them here", TextStyle::body, getLocalBounds(), juce::Justification::centred);

    for (int i = 0; auto& row : list)
    {
        auto area = rowArea (i++);
        drawSunk (g, area.toFloat(), size::radiusControl);
        g.setColour (color::text2);
        drawIcon (g, Icon::cross, area.removeFromRight (30).toFloat(), 12.0f);
        drawIcon (g, Icon::waveform, area.removeFromLeft (30).toFloat(), 14.0f);
        const auto upper = area.withTrimmedTop (3).withHeight (18), lower = upper.translated (0, 17);
        g.setColour (color::text);
        drawText (g, row.file.getFileNameWithoutExtension(), TextStyle::strong, upper);
        g.setColour (row.problem.isNotEmpty() ? color::record : color::text2);
        drawText (g, row.problem.isNotEmpty() ? row.problem : row.source ? row.found : "Listening...", TextStyle::small, lower.withWidth (lower.getWidth() / 2));
        g.setColour (color::text);
        drawText (g, row.change, TextStyle::small, lower.withTrimmedLeft (lower.getWidth() / 2), juce::Justification::centredRight);
    }

    g.setColour (color::text);
    drawText (g, summary, TextStyle::strong, { size::inset, getHeight() - size::primaryHeight - size::inset - 26, getWidth() - 2 * size::inset, 20 });
}

void showMashup (Workspace& w, juce::Component& owner, std::vector<juce::File> files)
{
    auto panel = std::make_unique<MashupPanel> (w, std::move (files));
    auto* shown = panel.get();
    juce::DialogWindow::LaunchOptions options;
    options.content.setOwned (panel.release());
    options.dialogTitle = "Mix songs";
    options.dialogBackgroundColour = color::panel;
    options.componentToCentreAround = owner.getTopLevelComponent();
    options.useNativeTitleBar = true;
    options.resizable = false;
    auto* window = options.launchAsync();
    shown->onClose = [safe = juce::Component::SafePointer (window)] { if (safe != nullptr) safe->exitModalState(); };
}
}
