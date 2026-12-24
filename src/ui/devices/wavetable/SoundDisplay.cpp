#include "SoundDisplay.h"
#include "WavetableDisplays.h"
#include "dsp/devices/wavetable/WavetableDevice.h"
#include "dsp/synth/FactorySounds.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void SoundDisplay::refresh()
{
    const auto* synth = device.processor<dsp::WavetableDevice>();
    own = synth != nullptr ? synth->userSound (kind == sample ? 0 : 1) : nullptr;

    auto now = own;
    if (now == nullptr)
        if (const auto* builtIn = dsp::FactorySounds::shared().soundIfReady (device.choice (prefix + "sound")))
            now = { std::shared_ptr<const void>(), builtIn };           // it lives as long as the program

    std::string error;
    const auto file = textOfDevice (device, prefix + "file", &error);
    const auto text = ! error.empty() ? toJuce (error) : file.fromLastOccurrenceOf (juce::File::getSeparatorString(), false, false);

    const bool isNew = std::exchange (shown, now) != now;
    if (outline.update (shown, getWidth()) || isNew || text != caption) repaint();
    caption = text;
    DeviceDisplay::refresh();
}

void SoundDisplay::use (const juce::String& file)
{
    if (device.isChanging()) return;
    device.setProperty (prefix + "file", file.isEmpty() ? juce::String ("none") : file);
}

void SoundDisplay::showMenu()
{
    juce::PopupMenu menu;
    menu.addItem ("Open audio file...", [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a sound", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& c)
        {
            if (const auto file = c.getResult(); file != juce::File()) use (file.getFullPathName());
        });
    });
    menu.addItem ("Back to built-in sounds", caption.isNotEmpty(), false, [this] { use ({}); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24).withDeletionCheck (*this));
}

bool SoundDisplay::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
}

void SoundDisplay::filesDropped (const juce::StringArray& files, int, int)
{
    isDropTarget = false;
    repaint();
    use (files[0]);
}

void SoundDisplay::paintOverChildren (juce::Graphics& g)
{
    if (isDropTarget) drawSolidRing (g, getLocalBounds().toFloat(), size::radiusControl);
}

std::vector<DeviceDisplay::Handle> SoundDisplay::handles() const
{
    const auto axis = [this] (const char* id) { return Axis { prefix + id, [this] (float x) { return juce::jlimit (0.0, 100.0, 100.0 * x / getWidth()); } }; };
    const auto line = [&] (const char* name, const char* id) { return Handle { name, { xOf (value (prefix + id)), 0.0f }, axis (id), {}, true }; };
    if (kind == grains) return { line ("Position", "position") };

    // The start counts from where playing begins, which is the other end when it goes backward.
    std::vector<Handle> result { line ("Start", "start") };
    if (device.isOn (prefix + "reverse"))
    {
        result[0].at.x = xOf (100.0 - value (prefix + "start"));
        result[0].x.valueAt = [this] (float x) { return juce::jlimit (0.0, 100.0, 100.0 - 100.0 * x / getWidth()); };
    }
    if (device.choice (prefix + "mode") != 0)
    {
        // Points at the bottom, so that they can be told from the start and taken when they are in the same place.
        const auto point = [&] (const char* name, const char* id) { return Handle { name, { xOf (value (prefix + id)), (float) getHeight() - 8.0f }, axis (id), {} }; };
        result.push_back (point ("Loop start", "loopStart"));
        result.push_back (point ("Loop end", "loopEnd"));
    }
    return result;
}

void SoundDisplay::draw (juce::Graphics& g)
{
    const auto shade = [&] (double from, double to)
    {
        g.setColour (device.color().withAlpha (0.16f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (from), 0.0f, xOf (to), (float) getHeight()));
    };

    if (kind == sample && device.choice (prefix + "mode") != 0) shade (juce::jmin (value (prefix + "loopStart"), value (prefix + "loopEnd")), juce::jmax (value (prefix + "loopStart"), value (prefix + "loopEnd")));
    if (kind == grains && shown != nullptr)
    {
        // Where grains may begin: at the position, and earlier by up to the scatter.
        const double seconds = (double) shown->numFrames() / shown->sampleRate(), at = value (prefix + "position");
        if (seconds > 0.0) shade (juce::jmax (0.0, at - 0.1 * value (prefix + "scatter") / seconds), juce::jmin (100.0, at + 0.1 * value (prefix + "size") / seconds));
    }

    g.setColour (device.isOn (prefix + "on") ? device.color() : color::thumb);
    if (shown != nullptr && ! outline.isEmpty())
        outline.draw (g, getLocalBounds().toFloat().reduced (0.0f, 6.0f), 0, getWidth(), shown->peak() > 0.0f ? 1.0f / shown->peak() : 1.0f);

    g.setColour (caption.isNotEmpty() && own == nullptr ? color::meterHigh : color::text2);
    drawText (g, caption, TextStyle::small, getLocalBounds().reduced (6, 2).removeFromBottom (14));
}
}
