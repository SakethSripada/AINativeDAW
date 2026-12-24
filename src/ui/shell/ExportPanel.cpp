#include "ExportPanel.h"
#include "ui/support/TimeText.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
constexpr int margin = 16, buttonHeight = 24, statusHeight = 26;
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
    level.setItems ({ { idOf (ExportOptions::Level::asMixed), "As mixed" }, { idOf (ExportOptions::Level::fullPeak), "As loud as it goes unlimited" }, { idOf (ExportOptions::Level::streaming), "For streaming, -14 LUFS" } });

    std::vector<Dropdown::Item> rangeItems;
    for (int i = 0; i < (int) ranges.size(); ++i) rangeItems.push_back ({ i + 1, ranges[(std::size_t) i].name });
    range.setItems (std::move (rangeItems));

    rate.setSelected ((int) options.sampleRate);
    range.setSelected (1);
    ending.setSelected (idOf (options.ending));
    level.setSelected (idOf (options.level));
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

    addAndMakeVisible (form);
    for (auto* b : { &exportButton, &cancelButton, &closeButton, &showButton }) addChildComponent (b);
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
    options.level = chosen<ExportOptions::Level> (level);
    options.files = (ExportOptions::Files) files.getSelected();

    // A blank note keeps the rows below from jumping when there is something to say.
    const bool hasMix = options.files != ExportOptions::Files::tracks;
    form.setNote (filesRow, options.files == ExportOptions::Files::mix ? juce::String (" ")
                                                                       : "Tracks go to the folder \"" + options.file.getFileNameWithoutExtension() + " tracks\", without the master's devices");
    form.setNote (fileRow, hasMix && options.file.existsAsFile() ? "Replaces the file with that name" : "");
    level.setEnabled (hasMix);
    form.setNote (levelRow, ! hasMix ? "Tracks keep their levels, so that they add up to the mix"
                              : options.level == ExportOptions::Level::asMixed ? " "
                              : options.level == ExportOptions::Level::fullPeak ? "Turned up or down until the highest peak is at -0.3 dB"
                                                                                : "Turned up or down, but peaks stay under -1 dB, even if it ends up quieter");

    const bool isRunning = exporter.progress().has_value(), hasFiles = exporter.latest() && *exporter.latest() && message.isNotEmpty() && ! isProblem;
    exportButton.setVisible (! isRunning);
    cancelButton.setVisible (isRunning);
    closeButton.setVisible (true);
    showButton.setVisible (! isRunning && hasFiles);
    form.setEnabled (! isRunning);
    setSize (idealWidth, idealHeight());
    repaint();
}

void ExportPanel::start()
{
    if (const auto status = host.start (options); ! status) return say (toJuce (status.error().message), true);
    wasRunning = true;
    say ({}, false);
}

void ExportPanel::say (juce::String text, bool isAProblem)
{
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
        else
        {
            const auto& done = **exporter.latest();
            say (done.size() == 1 ? "Exported " + done.front().getFileName() : "Exported " + juce::String (done.size()) + " files", false);
        }
    }

    if (progress && std::exchange (shownProgress, *progress) != *progress) repaint (statusArea());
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
        drawText (g, message, TextStyle::body, area);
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
}
}
