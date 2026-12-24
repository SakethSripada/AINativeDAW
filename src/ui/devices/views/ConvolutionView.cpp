#include "ConvolutionView.h"
#include "dsp/control/TempoSync.h"
#include "dsp/devices/convolution/ConvolutionDevice.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void ImpulseDisplay::refresh()
{
    if (const double now = device.workspace.scene.tempoAt (device.workspace.transport.position()); std::exchange (tempo, now) != now) repaint();

    const auto* reverb = device.processor<dsp::ConvolutionDevice>();
    if (auto now = reverb != nullptr ? reverb->outline() : nullptr; now != outline)
    {
        outline = std::move (now);
        repaint();
    }

    if (const auto* builtIn = device.builtIn(); builtIn != nullptr && reverb != nullptr)
    {
        const auto error = toJuce (builtIn->dataError (0)), path = toJuce (builtIn->dataText (0));
        const auto text = error.isNotEmpty() ? "Built-in space plays: " + error : path.fromLastOccurrenceOf (juce::File::getSeparatorString(), false, false);
        isWrong = error.isNotEmpty();
        if (std::exchange (caption, text) != text) repaint();
    }

    DeviceDisplay::refresh();
}

double ImpulseDisplay::predelay() const
{
    return device.isOn ("predelaySync") ? dsp::noteLengthBeats (device.choice ("predelayNote")) * 60.0 / tempo : value ("predelay") * 0.001;
}

double ImpulseDisplay::span() const
{
    const double wanted = 1.04 * (predelay() + (outline != nullptr ? outline->wholeSeconds : 1.0));
    double seconds = 0.05;
    for (int step = 0; seconds < wanted; ++step) seconds *= step % 3 == 1 ? 2.5 : 2.0;             // 0.1, 0.25, 0.5, 1 ...
    return seconds;
}

std::vector<DeviceDisplay::Handle> ImpulseDisplay::handles() const
{
    const double perPixel = span() / getWidth(), start = predelay(), whole = outline != nullptr ? outline->wholeSeconds : 1.0, length = value ("length") * 0.01;
    const auto xOf = [=] (double seconds) { return (float) (seconds / perPixel); };

    std::vector<Handle> result { { "Length", { xOf (start + whole * length), 0.0f }, { "length", [=] (float x) { return 100.0 * (x * perPixel - start) / whole; } }, {}, true },
                                 { "Attack", { xOf (start + value ("attack") * 0.001), 6.0f }, { "attack", [=] (float x) { return (x * perPixel - start) * 1000.0; } }, {} } };
    if (device.isOn ("reverse")) result.pop_back();        // it softens the end then
    if (! device.isOn ("predelaySync"))
        result.push_back ({ "Predelay", { xOf (start), bottom() - 6.0f }, { "predelay", [=] (float x) { return x * perPixel * 1000.0; } }, {} });
    return result;
}

void ImpulseDisplay::drawTime (juce::Graphics& g) const
{
    const double seconds = span(), step = seconds / 5.0;
    const PixelGrid grid (g);

    for (int i = 1; i < 5; ++i)
    {
        const float x = (float) getWidth() * (float) i / 5.0f;
        g.setColour (color::lineBar);
        g.fillRect (grid.down (x, 0.0f, bottom()));
        g.setColour (color::text3);
        const auto text = seconds <= 1.0 ? juce::String (juce::roundToInt (step * i * 1000.0)) + " ms" : juce::String (step * i, 1) + " s";
        drawText (g, text, TextStyle::small, { juce::roundToInt (x) - 25, getHeight() - 14, 50, 14 }, juce::Justification::centred);
    }

    g.setColour (color::line);
    g.fillRect (grid.across (0.0f, bottom() * 0.5f, (float) getWidth()));
}

void ImpulseDisplay::draw (juce::Graphics& g)
{
    drawTime (g);
    const float middle = bottom() * 0.5f, reach = middle - 6.0f;

    if (outline != nullptr)
    {
        const double perPixel = span() / getWidth(), start = predelay();
        const auto numColumns = dsp::ImpulseOutline::numColumns;

        for (std::size_t ear = 0; ear < 2; ++ear)
        {
            juce::Path shape;
            const float up = ear == 0 ? -1.0f : 1.0f;
            const auto xOf = [&] (std::size_t column) { return (float) ((start + outline->seconds * (double) column / (double) numColumns) / perPixel); };
            shape.startNewSubPath (xOf (0), middle);
            for (std::size_t i = 0; i < numColumns; ++i)
                shape.lineTo (xOf (i), middle + up * reach * juce::jlimit (0.0f, 1.0f, 1.0f - outline->levels[ear][i] / quietest));
            shape.lineTo (xOf (numColumns), middle);
            drawCurve (g, shape, device.color(), ear == 0 ? 0.0f : bottom(), middle);
        }
    }

    g.setColour (color::text3);
    drawText (g, "Left", TextStyle::small, { getWidth() - 40, 4, 36, 14 }, juce::Justification::centredRight);
    drawText (g, "Right", TextStyle::small, { getWidth() - 40, juce::roundToInt (bottom()) - 18, 36, 14 }, juce::Justification::centredRight);

    g.setColour (isWrong ? color::meterMid : hasFile() ? color::text : color::text3);
    drawText (g, caption.isNotEmpty() ? caption : juce::String ("Drop an impulse file here to use your own"), TextStyle::small, { 60, juce::roundToInt (bottom()) - 18, getWidth() - 110, 14 }, juce::Justification::centredRight);
}

void ImpulseDisplay::showMenu()
{
    juce::PopupMenu menu;
    menu.addItem ("Open impulse file...", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose the response of a space", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
        {
            if (const auto chosen = c.getResult(); chosen != juce::File()) device.setProperty ("file", chosen.getFullPathName());
        });
    });
    menu.addItem ("Back to built-in spaces", caption.isNotEmpty(), false, [this] { device.setProperty ("file", "none"); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24).withDeletionCheck (*this));
}

bool ImpulseDisplay::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
}

void ImpulseDisplay::filesDropped (const juce::StringArray& files, int, int)
{
    isDropTarget = false;
    repaint();
    device.setProperty ("file", files[0]);
}

void ImpulseDisplay::paintOverChildren (juce::Graphics& g)
{
    if (isDropTarget) drawSolidRing (g, getLocalBounds().toFloat(), size::radiusControl);
}

//==============================================================================
ConvolutionView::ConvolutionView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (display);
    addAndMakeVisible (file);
    file.onClick = [this] { display.showMenu(); };
    addChoice ("space");
    addSwitch ("reverse", "Reverse");
    addSwitch ("trueStereo", "True stereo");
    addSwitch ("predelaySync", "Sync");
    addChoice ("predelayNote", "Predelay");
    addKnobs ({ { "predelay", "Predelay" }, { "size", "Size" }, { "decay", "Decay" }, { "attack", "Attack" }, { "length", "Length" }, { "mix", "Mix" },
                { "lowDecay", "Low decay" }, { "highDecay", "High decay" }, { "modulationRate", "Rate" }, { "modulationDepth", "Depth" },
                { "lowCut", "Low cut" }, { "lowGain", "Lows" }, { "highGain", "Highs" }, { "highCut", "High cut" },
                { "duck", "Duck" }, { "duckRelease", "Release" }, { "width", "Width" }, { "output", "Output" } });
}

void ConvolutionView::refresh()
{
    DeviceView::refresh();
    display.refresh();

    const bool isSynced = device.isOn ("predelaySync");
    setUsed ("space", ! display.hasFile());
    setUsed ("predelay", ! isSynced);
    control ("predelayNote").setVisible (isSynced);
    setUsed ("modulationRate", device.value ("modulationDepth") > 0.0f);
    setUsed ("duckRelease", device.value ("duck") > 0.0f);
}

void ConvolutionView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (260).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto choices = area.removeFromTop (size::controlHeight);
    place ("space", choices.removeFromLeft (128));
    file.setBounds (choices.removeFromLeft (size::controlHeight + 4).withTrimmedLeft (4));
    place ("trueStereo", choices.removeFromRight (80));
    choices.removeFromRight (size::gap);
    place ("reverse", choices.removeFromRight (62));
    choices.removeFromLeft (10);
    place ("predelaySync", choices.removeFromLeft (46));
    choices.removeFromLeft (8);
    place ("predelayNote", choices.removeFromLeft (122));
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "predelay", "size", "decay", "attack", "length", "mix" });
    area.removeFromBottom (8);
    display.setBounds (area);

    const auto section = [&] (const char* heading, std::initializer_list<std::string_view> ids)
    {
        addHeading (heading, right.removeFromTop (headingHeight));
        placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), ids);
        right.removeFromTop (6);
    };

    section ("Decay and drift", { "lowDecay", "highDecay", "modulationRate", "modulationDepth" });
    section ("Tone", { "lowCut", "lowGain", "highGain", "highCut" });
    section ("Level", { "duck", "duckRelease", "width", "output" });
}
}
