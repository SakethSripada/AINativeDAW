#include "SampleView.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using State = devices::SampleLoader::State;

juce::String SampleView::fileName() const
{
    const auto* plugin = device.plugin();
    const auto path = plugin != nullptr ? plugin->state[ids::sample].toString() : juce::String();
    return juce::File::isAbsolutePath (path) ? juce::File (path).getFileName() : path;
}

void SampleView::refresh()
{
    const auto* builtIn = device.builtIn();
    const auto* loader = builtIn != nullptr ? builtIn->sampleLoader() : nullptr;
    const auto newSample = loader != nullptr ? loader->current() : nullptr;
    const auto newState = loader != nullptr ? loader->state() : State::empty;
    const auto newProblem = newState == State::failed ? toJuce (loader->error()) : juce::String();

    const bool isNew = std::exchange (sample, newSample) != newSample;
    if (std::exchange (state, newState) != newState || std::exchange (problem, newProblem) != newProblem || isNew) repaint();
    if (waveform.update (sample, getWidth()) || isNew)
    {
        sampleChanged();
        repaint();
    }

    DeviceDisplay::refresh();

    const float now = sample != nullptr ? device.meter (0) : 0.0f;
    if (now == playhead) return;
    for (float at : { playhead, now }) repaint (juce::roundToInt (xOf (at)) - 2, 0, 4, getHeight());
    playhead = now;
}

void SampleView::draw (juce::Graphics& g)
{
    if (sample != nullptr) return drawSample (g, waveform);

    g.setColour (state == State::failed ? colour::meterHigh : colour::text3);
    const auto text = state == State::loading ? juce::String ("Loading...")
                      : state == State::failed ? problem : juce::String ("Drop a sample here, or click to choose one");
    drawText (g, text, TextStyle::body, getLocalBounds().reduced (10, 0), juce::Justification::centred);
}

void SampleView::paintOverChildren (juce::Graphics& g)
{
    if (playhead > 0.0f)
    {
        g.setColour (colour::select);
        g.fillRect (xOf (playhead) - 0.5f, 0.0f, 1.0f, (float) getHeight() - 1.0f);
    }

    if (isDropTarget) drawSolidRing (g, getLocalBounds().toFloat(), size::radiusControl);
}

bool SampleView::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
}

void SampleView::filesDropped (const juce::StringArray& files, int, int)
{
    isDropTarget = false;
    repaint();
    device.setProperty ("sample", files[0]);
}

void SampleView::chooseFile()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
    {
        if (const auto file = c.getResult(); file != juce::File()) device.setProperty ("sample", file.getFullPathName());
    });
}

//==============================================================================
SampleBar::SampleBar (ShownDevice& d, SampleView& v) : device (d), view (v)
{
    setOpaque (true);
    for (auto* b : { &load, &clear }) addAndMakeVisible (b);
    load.onClick = [this] { view.chooseFile(); };
    clear.onClick = [this] { device.setProperty ("sample", "none"); };
    refresh();
}

void SampleBar::refresh()
{
    const auto name = view.fileName();
    clear.setVisible (name.isNotEmpty());
    if (std::exchange (shown, name) != name) repaint();
}

void SampleBar::resized()
{
    auto area = getLocalBounds();
    load.setBounds (area.removeFromRight (load.idealWidth()));
    clear.setBounds (area.removeFromRight (22));
}

void SampleBar::paint (juce::Graphics& g)
{
    g.fillAll (colour::panel);
    g.setColour (shown.isEmpty() ? colour::text3 : colour::text);
    drawText (g, shown.isEmpty() ? "No sample" : shown, TextStyle::strong, getLocalBounds().withTrimmedRight (load.getWidth() + 26));
}
}
