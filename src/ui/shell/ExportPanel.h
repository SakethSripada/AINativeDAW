#pragma once

#include "engine/Exporter.h"
#include "ui/controls/Choice.h"
#include "ui/controls/Form.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Chooses what to export and how, starts it, and shows how far it is. Working on goes on
    meanwhile, and closing the panel doesn't stop the export. */
class ExportPanel final : public juce::Component, private juce::Timer
{
public:
    struct Range
    {
        juce::String name;
        std::optional<std::pair<notation::Ticks, notation::Ticks>> ticks;       // nothing for the whole song
    };

    struct Host
    {
        std::function<Status (const ExportOptions&)> start;
        std::function<void (juce::File suggestion, std::function<void (juce::File)>)> chooseFile;
        std::function<void()> close;
    };

    /** The song, and the loop and the selection if there are any. */
    static std::vector<Range> rangesIn (const Workspace&, std::optional<TimeRange> selection);

    /** The options are what to begin with: those of the last export, or the usual. */
    ExportPanel (Exporter&, Host, const ExportOptions&, std::vector<Range>, int selectedRange);

    static constexpr int idealWidth = 520;
    int idealHeight() const;

    /** What it says about the last export, in lines. */
    juce::String result() const                 { return message + (warning.isNotEmpty() ? "\n" + warning : juce::String()); }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    Exporter& exporter;
    Host host;
    ExportOptions options;
    std::vector<Range> ranges;

    Form form;
    Button file { "Choose the file", Icon::folder, " ", Button::Face::solid };
    Segmented format, files;
    Dropdown depth { "Bit depth" }, rate { "Sample rate" }, range { "Range" }, ending { "End" }, level { "Loudness" };
    int fileRow = 0, filesRow = 0, levelRow = 0;
    Button exportButton { "Export", Icon::none, "Export", Button::Face::solid }, cancelButton { "Cancel the export", Icon::none, "Cancel", Button::Face::solid },
           closeButton { "Close", Icon::none, "Close", Button::Face::solid }, showButton { "Show in folder", Icon::none, "Show in folder" },
           againButton { "Export again below -1 dB", Icon::none, "Export again below -1 dB", Button::Face::solid };

    bool wasRunning = false, isProblem = false;
    float shownProgress = 0;
    juce::String message;                   // one line or more
    juce::String warning;                   // under it

    bool isMixClipped() const;
    void setFile (juce::File);
    void update();
    void start();
    void say (juce::String, bool isAProblem, juce::String warningBelow = {});
    void tellResult();
    juce::Rectangle<int> statusArea() const;
    void timerCallback() override;
};
}
