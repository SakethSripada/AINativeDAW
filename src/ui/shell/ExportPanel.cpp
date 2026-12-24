#include "ExportPanel.h"
#include "ui/mixer/LoudnessTarget.h"
#include "ui/support/TimeText.h"
#include "ui/theme/Surface.h"
#include <algorithm>

namespace daw::ui
{
namespace
{
constexpr int firstTarget = 100;                  // in the menu of levels, after what isn't a loudness
constexpr int margin = 16, buttonHeight = 24, lineHeight = 18, statusHeight = 3 * lineHeight;
const juce::StringArray extensions { ".wav", ".aiff", ".flac" };

template <class Choice>
Choice chosen (const Dropdown& d)           { return (Choice) (d.getSelected() - 1); }

template <class Choice>
int idOf (Choice c)                         { return (int) c + 1; }     // a menu's ids start at 1

int formatOf (const juce::File& file)       { return file.hasFileExtension (".aif") ? 1 : extensions.indexOf (file.getFileExtension().toLowerCase()); }
}

std::vector<ExportPanel::Range> ExportPanel::rangesIn (const Workspace& w, std::optional<TimeRange> selection)
{
    const auto length = w.scene.length();
    std::vector<Range> ranges { { "Whole song" + (length > 0 ? ", bar 1 to " + barText (w.scene, length) : juce::String()), {} } };

    const auto add = [&] (const char* name, Ticks start, Ticks end)
    {
        if (end > start) ranges.push_back ({ juce::String (name) + ", bar " + barText (w.scene, start) + " to " + barText (w.scene, end), std::pair (start, end) });
    };

    if (w.transport.loopMode() != LoopMode::song) add ("Loop", w.transport.loopRange().start, w.transport.loopRange().end);
    if (selection) add ("Selection", selection->start, selection->end);
    return ranges;
}

ExportPanel::ExportPanel (Exporter& e, Host h, const ExportOptions& o, std::vector<Range> r)
    : exporter (e), host (std::move (h)), options (o), ranges (std::move (r)),
      format ("Format", { { Icon::none, "WAV", "WAV" }, { Icon::none, "AIFF", "AIFF" }, { Icon::none, "FLAC", "FLAC, smaller without loss" } }),
      files ("Files", { { Icon::none, "Mix", "One file with everything" }, { Icon::none, "Tracks", "A file for each track" }, { Icon::none, "Both", "The mix and a file for each track" } })
{
    setTitle ("Export");

    fileRow = form.addRow ("File", file);
    form.addRow ("Format", format, format.idealWidth());
    form.addRow ("Bit depth", depth, 150);
    form.addRow ("Sample rate", rate, 150);
    form.addRow ("Range", range, 230);
    form.addRow ("End", ending, 230);
    filesRow = form.addRow ("Files", files, files.idealWidth());
    levelRow = form.addRow ("Loudness", level, 230);

    rate.setItems ({ { 44100, "44.1 kHz" }, { 48000, "48 kHz" }, { 88200, "88.2 kHz" }, { 96000, "96 kHz" } });
    ending.setItems ({ { idOf (ExportOptions::Ending::ring), "Until it is silent" }, { idOf (ExportOptions::Ending::cut), "Exactly at the end" }, { idOf (ExportOptions::Ending::wrap), "Repeats without a gap" } });
std::vector<Dropdown::Item> levels { { idOf (ExportOptions::Level::asMixed), "As mixed" }, { idOf (ExportOptions::Level::headroom), "As mixed, but below -1 dB" },
                                         { idOf (ExportOptions::Level::fullPeak), "As loud as it goes unlimited" } };
    for (int i = 0; auto& t : loudnessTargets())
        levels.push_back ({ firstTarget + i++, juce::String (t.loudness, 0) + " LUFS, " + juce::String (t.name).toLowerCase(), {}, i == 1 });
    level.setItems (std::move (levels));

    std::vector<Dropdown::Item> rangeItems;
    for (int i = 0; i < (int) ranges.size(); ++i) rangeItems.push_back ({ i + 1, ranges[(std::size_t) i].name });
    range.setItems (std::move (rangeItems));

    rate.setSelected ((int) options.sampleRate);
    range.setSelected (1);
    ending.setSelected (idOf (options.ending));
    level.setSelected (idOf (options.level));
    if (options.level == ExportOptions::Level::loudness)
        for (int i = 0; auto& t : loudnessTargets()) { if (t.loudness == options.loudness) level.setSelected (firstTarget + i); ++i; }
    files.setSelected ((int) options.files);

    file.onClick = [this] { host.chooseFile (options.file, [panel = SafePointer (this)] (juce::File f) { if (panel != nullptr) panel->setFile (std::move (f)); }); };
    format.onChange = [this] (int i) { options.file = options.file.withFileExtension (extensions[i]); update(); };
    files.onChange = [this] (int) { update(); };
    for (auto* menu : { &depth, &rate, &range, &ending, &level }) menu->onChange = [this] (int) { update(); };

    exportButton.onClick = [this] { start(); };
    exportButton.addShortcut (juce::KeyPress (juce::KeyPress::returnKey));
    cancelButton.onClick = [this] { exporter.cancel(); };
    closeButton.onClick = [this] { host.close(); };
    showButton.onClick = [this] { if (exporter.latest() && *exporter.latest() && ! (*exporter.latest())->empty()) (*exporter.latest())->front().revealToUser(); };

    againButton.onClick = [this]
    {
        level.setSelected (idOf (ExportOptions::Level::headroom));
        update();
        start();
    };

    addAndMakeVisible (form);
    for (auto* b : { &exportButton, &cancelButton, &closeButton, &showButton, &againButton }) addChildComponent (b);
    depth.setSelected (options.bitDepth);
    wasRunning = exporter.progress().has_value();
    update();
    startTimerHz (15);
}

int ExportPanel::idealHeight() const        { return 2 * margin + form.idealHeight() + margin + statusHeight + 8 + buttonHeight; }

void ExportPanel::setFile (juce::File chosenFile)
{
    // Adds the extension rather than replacing one: "Beat 1.2" is a whole name.
    options.file = formatOf (chosenFile) >= 0 ? chosenFile : chosenFile.getSiblingFile (chosenFile.getFileName() + extensions[format.getSelected()]);
    update();
}

/** Shows what the choices come to, and what goes with them. */
void ExportPanel::update()
{
    format.setSelected (formatOf (options.file));
    file.setLabel (options.file.getFullPathName());

    std::vector<Dropdown::Item> depths { { 16, "16 bits" }, { 24, "24 bits" } };
    if (format.getSelected() == 0) depths.push_back ({ 32, "32 bits, floating point" });
    if (format.getSelected() != 0 && depth.getSelected() == 32) depth.setSelected (24);
    depth.setItems (std::move (depths));

    options.bitDepth = depth.getSelected();
    options.sampleRate = rate.getSelected();
    options.range = ranges[(std::size_t) (range.getSelected() - 1)].ticks;
    options.ending = chosen<ExportOptions::Ending> (ending);
    if (const int target = level.getSelected() - firstTarget; target >= 0)
    {
        options.level = ExportOptions::Level::loudness;
        options.loudness = loudnessTargets()[(std::size_t) target].loudness;
    }
    else options.level = chosen<ExportOptions::Level> (level);
    options.files = (ExportOptions::Files) files.getSelected();

    // A blank note keeps the rows below from jumping when there is something to say.
    const bool hasMix = options.files != ExportOptions::Files::tracks;
    form.setNote (filesRow, options.files == ExportOptions::Files::mix ? juce::String (" ")
                                                                       : "Tracks go to the folder \"" + options.file.getFileNameWithoutExtension() + " tracks\", without the master's devices");
    form.setNote (fileRow, hasMix && options.file.existsAsFile() ? "Replaces the file with that name" : "");
    form.setNote (levelRow, noteOnLevel());

    const bool isRunning = exporter.progress().has_value(), hasFiles = exporter.latest() && *exporter.latest() && message.isNotEmpty() && ! isProblem;
    exportButton.setVisible (! isRunning);
    cancelButton.setVisible (isRunning);
    closeButton.setVisible (true);
    showButton.setVisible (! isRunning && hasFiles);
    againButton.setVisible (! isRunning && hasFiles && ! exporter.clipped().empty());
    form.setEnabled (! isRunning);
    setSize (idealWidth, idealHeight());
    repaint();
}

juce::String ExportPanel::noteOnLevel() const
{
    using Level = ExportOptions::Level;
    const bool isMixAlone = options.files == ExportOptions::Files::mix;
    const juce::String all = isMixAlone ? "" : ", all files by one amount";

    switch (options.level)
    {
        case Level::asMixed:    return " ";
        case Level::headroom:   return "Turned down if a true peak is above -1 dB" + all;
        case Level::fullPeak:   return "Turned up or down until the highest true peak is at -1 dB" + all;
        case Level::loudness:   break;
    }

    if (options.files == ExportOptions::Files::tracks) return "Tracks have no loudness of the song, so they only stay below -1 dB";
    return "Turned up or down, with true peaks below -1 dB. Nothing is limited" + all;
}

void ExportPanel::start()
{
    if (const auto status = host.start (options); ! status) return say (toJuce (status.error().message), true);
    wasRunning = true;
    say ({}, false);
}

void ExportPanel::say (juce::String text, bool isAProblem, juce::String warningBelow)
{
    warning = std::move (warningBelow);
    message = text.substring (0, 1).toUpperCase() + text.substring (1);
    isProblem = isAProblem;
    update();
}

void ExportPanel::timerCallback()
{
    const auto progress = exporter.progress();

    if (std::exchange (wasRunning, progress.has_value()) != progress.has_value())
    {
        if (progress || ! exporter.latest()) say ({}, false);
        else if (! *exporter.latest())       say (toJuce (exporter.latest()->error().message), exporter.latest()->error().message != "canceled");
        else if ((*exporter.latest())->empty()) say ("Nothing was written, as no track makes a sound there", true);
        else tellResult();
    }

    if (progress && std::exchange (shownProgress, *progress) != *progress) repaint (statusArea());
}

/** What was written, how long it is and where, and what didn't fit into it. */
void ExportPanel::tellResult()
{
    const auto& done = **exporter.latest();
    const auto& cut = exporter.clipped();
    const int seconds = juce::roundToInt (exporter.seconds());
    auto text = "Exported " + (done.size() == 1 ? done.front().getFileName() : juce::String (done.size()) + " files") + ", "
              + juce::String (seconds / 60) + ":" + juce::String (seconds % 60).paddedLeft ('0', 2) + " long";
    if (const auto loudness = exporter.loudness()) text << ", " << juce::String (*loudness, 1) << " LUFS";
    text << "\nin " << done.back().getParentDirectory().getFullPathName();

    juce::String problem;
    if (cut.size() == 1)
        problem << (done.size() == 1 ? juce::String ("It clips") : cut.front().file.getFileNameWithoutExtension() + " clips") << ": "
                << juce::String (cut.front().over, 1) << " dB over in " << cut.front().places << (cut.front().places == 1 ? " place" : " places");
    else if (! cut.empty())
        problem << cut.size() << " files clip, by up to " << juce::String (std::ranges::max_element (cut, {}, &Clipping::over)->over, 1) << " dB";
    else if (exporter.missingLoudness() >= 0.1f)
        problem << juce::String (exporter.missingLoudness(), 1) << " dB too quiet, or peaks would go above -1 dB. A limiter gets closer";
    else if (exporter.lacksLoudness())
        problem << (done.size() == 1 ? "Too short or too quiet to bring to a loudness" : "There was no loudness to go by. Only peaks were brought below -1 dB");
    say (std::move (text), false, std::move (problem));
}

juce::Rectangle<int> ExportPanel::statusArea() const
{
    return getLocalBounds().reduced (margin).withTrimmedBottom (buttonHeight + 8).removeFromBottom (statusHeight);
}

void ExportPanel::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    auto area = statusArea();

    if (const auto progress = exporter.progress())
    {
        const auto bar = area.withSizeKeepingCentre (area.getWidth(), 6).toFloat();
        drawPill (g, bar, color::deep);
        drawPill (g, bar.withWidth (juce::jmax (6.0f, bar.getWidth() * *progress)), color::on);
    }
    else if (message.isNotEmpty())
    {
        g.setColour (isProblem ? color::mute : color::text);
        for (auto& line : juce::StringArray::fromLines (message)) drawText (g, line, TextStyle::body, area.removeFromTop (lineHeight));
        g.setColour (color::mute);
        drawText (g, warning, TextStyle::body, area.removeFromTop (lineHeight));
    }
}

void ExportPanel::resized()
{
    auto area = getLocalBounds().reduced (margin);
    form.setBounds (area.removeFromTop (form.idealHeight()));

    auto row = getLocalBounds().reduced (margin).removeFromBottom (buttonHeight);
    const auto place = [&] (juce::Component& c) { c.setBounds (row.removeFromRight (90)); row.removeFromRight (8); };
    place (exportButton);
    cancelButton.setBounds (exportButton.getBounds());
    place (closeButton);
    showButton.setBounds (row.removeFromLeft (showButton.idealWidth()));
    row.removeFromLeft (8);
    againButton.setBounds (row.removeFromLeft (againButton.idealWidth()));
}
}
