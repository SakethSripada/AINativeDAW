#include "AmpView.h"
#include "dsp/devices/amp/AmpDevice.h"
#include "ui/devices/FrequencyAxis.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void AmpTone::refresh()
{
    if (const auto* builtIn = device.builtIn(); builtIn != nullptr && builtIn->processor() != nullptr)
    {
        const auto error = toJuce (builtIn->dataError (0)), path = toJuce (builtIn->dataText (0));
        const auto text = error.isNotEmpty() ? "Built-in cabinet plays: " + error : path.fromLastOccurrenceOf (juce::File::getSeparatorString(), false, false);
        isWrong = error.isNotEmpty();
        if (std::exchange (caption, text) != text) repaint();
    }

    DeviceDisplay::refresh();
}

void AmpTone::draw (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());
    const FrequencyAxis axis { (float) getWidth() };
    const float height = (float) getHeight();
    const auto yOf = [&] (double db) { return (float) ((highest - juce::jlimit ((double) lowest * 1.1, (double) highest, db)) / (highest - lowest)) * height; };
    g.setColour (color::line);
    g.fillRect (PixelGrid (g).across (0.0f, yOf (0.0), (float) getWidth()));

    dsp::amp::Values values;
    for (std::size_t i = 0; i < values.size(); ++i) values[i] = device.value ((int) i);
    const dsp::CabinetBody body { (int) values[dsp::amp::cabinet], values[dsp::amp::position] * 0.01, values[dsp::amp::distance] * 0.01 };
    const bool hasCabinet = body.cabinet > 0 && ! hasFile();

    juce::Path alone, together;
    for (float x = 0.0f; x <= (float) getWidth(); x += 2.0f)
    {
        const double hz = axis.frequencyAt (x), amp = dsp::amp::AmpCore::toneDb (values, hz), all = hasCabinet ? amp + dsp::CabinetBody::gainDb (body, hz) : amp;
        if (x == 0.0f) { alone.startNewSubPath (x, yOf (amp)); together.startNewSubPath (x, yOf (all)); }
        else           { alone.lineTo (x, yOf (amp)); together.lineTo (x, yOf (all)); }
    }

    if (hasCabinet)
    {
        g.setColour (color::outlineHover);
        g.strokePath (alone, juce::PathStrokeType (1.0f));
    }
    drawCurve (g, together, device.color(), 0.0f, height);

    g.setColour (color::text2);
    drawText (g, hasCabinet ? "Tone with cabinet" : "Tone of the amplifier", TextStyle::small, { 6, 4, 120, 14 });
    g.setColour (isWrong ? color::meterMid : hasFile() ? color::text : color::text3);
    drawText (g, caption.isNotEmpty() ? caption : juce::String ("Drop a cabinet file here"), TextStyle::small, getLocalBounds().withTrimmedLeft (128).reduced (6, 4).withHeight (14), juce::Justification::centredRight);
}

void AmpTone::showMenu()
{
    juce::PopupMenu menu;
    menu.addItem ("Open cabinet file...", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose the response of a cabinet", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
        {
            if (const auto chosen = c.getResult(); chosen != juce::File()) device.setProperty ("file", chosen.getFullPathName());
        });
    });
    menu.addItem ("Back to built-in cabinets", caption.isNotEmpty(), false, [this] { device.setProperty ("file", "none"); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24).withDeletionCheck (*this));
}

bool AmpTone::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac");
}

void AmpTone::filesDropped (const juce::StringArray& files, int, int)
{
    isDropTarget = false;
    repaint();
    device.setProperty ("file", files[0]);
}

void AmpTone::paintOverChildren (juce::Graphics& g)
{
    if (isDropTarget) drawSolidRing (g, getLocalBounds().toFloat(), size::radiusControl);
}

//==============================================================================
AmpView::AmpView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &tone, &waves, &file }) addAndMakeVisible (c);
    file.onClick = [this] { tone.showMenu(); };
    addChoice ("model");
    addChoice ("cabinet");
    addSwitch ("bright", "Bright");
    addKnobs ({ { "gain", "Gain" }, { "tight", "Tight" }, { "bass", "Bass" }, { "middle", "Middle" }, { "treble", "Treble" }, { "master", "Master" }, { "presence", "Presence" },
                { "depth", "Depth" }, { "sag", "Sag" }, { "gate", "Gate" }, { "micPosition", "Position" }, { "micDistance", "Distance" }, { "room", "Room" }, { "spread", "Spread" },
                { "mix", "Mix" }, { "output", "Output" } });
}

void AmpView::refresh()
{
    DeviceView::refresh();
    tone.refresh();
    waves.refresh();
    setUsed ("cabinet", ! tone.hasFile());
    const bool hasCabinet = ! tone.hasFile() && device.choice ("cabinet") > 0;
    for (auto* id : { "micPosition", "micDistance", "room", "spread" }) setUsed (id, hasCabinet);
}

void AmpView::resized()
{
    clearHeadings();
    auto area = getLocalBounds().reduced (margin);
    auto right = area.removeFromRight (260).withHeight (DeviceView::height - 2 * margin);
    area.removeFromRight (columnGap);

    auto choices = area.removeFromTop (size::controlHeight);
    place ("model", choices.removeFromLeft (110));
    choices.removeFromLeft (10);
    place ("bright", choices.removeFromLeft (56));
    file.setBounds (choices.removeFromRight (size::controlHeight + 4).withTrimmedLeft (4));
    place ("cabinet", choices.removeFromRight (130));
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "gain", "tight", "bass", "middle", "treble", "presence", "master" });
    area.removeFromBottom (8);
    tone.setBounds (area.removeFromLeft (area.getWidth() * 3 / 5));
    waves.setBounds (area.withTrimmedLeft (8));

    const auto section = [&] (const char* heading, std::initializer_list<std::string_view> ids)
    {
        addHeading (heading, right.removeFromTop (headingHeight));
        placeKnobs (right.removeFromTop (ParameterKnob::cellHeight), ids);
        right.removeFromTop (6);
    };

    section ("Power stage", { "depth", "sag", "gate", "" });
    section ("Microphone", { "micPosition", "micDistance", "room", "spread" });
    section ("Level", { "mix", "output", "", "" });
}
}
