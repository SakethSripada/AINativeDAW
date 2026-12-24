#include "TableDisplay.h"
#include "commands/SynthCommands.h"
#include "dsp/devices/wavetable/WavetableDevice.h"
#include "dsp/synth/FactoryTables.h"
#include "ui/support/Prompt.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
/** A bright level is still smooth when drawn this small. */
constexpr int drawnLevel = 5;
const juce::Colour nightTop (0xff0d0c12), nightBottom (0xff17142a);
}

const dsp::Wavetable& TableDisplay::table() const
{
    return own != nullptr ? *own : dsp::FactoryTables::shared().table (device.choice (prefix + "table"));
}

juce::String textOfDevice (const ShownDevice& device, const std::string& id, std::string* error)
{
    const auto* builtIn = device.builtIn();
    if (builtIn == nullptr || builtIn->processor() == nullptr) return {};
    const auto texts = builtIn->processor()->data();
    for (std::size_t i = 0; i < texts.size(); ++i)
        if (texts[i].id == id)
        {
            if (error != nullptr) *error = builtIn->dataError (i);
            return toJuce (builtIn->dataText (i));
        }

    return {};
}

void TableDisplay::refresh()
{
    const auto* synth = device.processor<dsp::WavetableDevice>();
    auto now = synth != nullptr ? synth->userTable (number - 1) : nullptr;

    std::string error;
    const auto file = textOfDevice (device, prefix + "file", &error), formula = textOfDevice (device, prefix + "formula");
    const auto text = ! error.empty() ? toJuce (error) : file.isNotEmpty() ? file.fromLastOccurrenceOf (juce::File::getSeparatorString(), false, false) : formula;

    if (now != own || text != caption)
    {
        own = std::move (now);
        caption = text;
        resized();                                  // draws the wave again
        repaint();
    }

    DeviceDisplay::refresh();
    if (motion == nullptr) return;

    notes.update (device, secondsNow());
    const auto* note = motion->isMoving (prefix + "position") ? notes.latest() : nullptr;
    showAt (motion->at (prefix + "position", note) * 0.01f);
}

/** One of the two is set and the other emptied, so that what was set last is what plays. */
void TableDisplay::use (const juce::String& file, const juce::String& formula)
{
    if (device.isChanging()) return;
    device.begin (file.isEmpty() && formula.isEmpty() ? "Use built-in table" : "Change table");
    device.changeProperties ({ { deviceRef (device.number), prefix + "file", file.isEmpty() ? "none" : file.toStdString() },
                               { deviceRef (device.number), prefix + "formula", formula.toStdString() } });
    device.end (true);
}

void TableDisplay::showMenu()
{
    const auto choose = [this] (const char* title, int flags, std::function<void (juce::File)> done)
    {
        chooser = std::make_unique<juce::FileChooser> (title, juce::File(), (flags & juce::FileBrowserComponent::saveMode) != 0 ? "*.wav" : "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (flags | juce::FileBrowserComponent::canSelectFiles, [done = std::move (done)] (const juce::FileChooser& c)
        {
            if (const auto file = c.getResult(); file != juce::File()) done (file);
        });
    };

    juce::PopupMenu menu;
    menu.addItem ("Open audio file...", [this, choose] { choose ("Choose a table or a held note", juce::FileBrowserComponent::openMode, [this] (juce::File f) { use (f.getFullPathName(), {}); }); });
    menu.addItem ("Write formula...", [this]
    {
        const auto now = textOfDevice (device, prefix + "formula");
        askForText (*this, "Formula, of partials (x, h) or a wave (x, p)", now.isNotEmpty() ? now : "wave: tanh((1+9*x)*sine(p))",
                    [safe = juce::Component::SafePointer (this)] (const juce::String& text) { if (safe != nullptr) safe->use ({}, text); }, 420);
    });
    menu.addItem ("Save table as file...", [this, choose]
    {
        choose ("Save table", juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting, [this] (juce::File f)
            { device.workspace.perform<commands::DeviceSaveTable> ({ { device.number }, f.withFileExtension ("wav").getFullPathName().toStdString(), number }); });
    });
    menu.addSeparator();
    menu.addItem ("Back to built-in tables", caption.isNotEmpty(), false, [this] { use ({}, {}); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withMinimumWidth (180).withStandardItemHeight (24).withDeletionCheck (*this));
}

bool TableDisplay::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && juce::File (files[0]).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3");
}

void TableDisplay::filesDropped (const juce::StringArray& files, int, int)
{
    isDropTarget = false;
    repaint();
    use (files[0], {});
}

void TableDisplay::paintOverChildren (juce::Graphics& g)
{
    if (isDropTarget) drawSolidRing (g, getLocalBounds().toFloat(), size::radiusControl);
}

/** One cycle at a position, played by the synth's own oscillator, so every warp looks as it sounds. */
void TableDisplay::showAt (float position)
{
    if (std::abs (shownPosition - position) < 0.001f) return;
    for (float place : { shownPosition, position })
    {
        const auto row = rowAt (juce::jlimit (0.0f, 1.0f, place));
        repaint (juce::Rectangle<float> (row.x, row.y - 1.2f * row.reach, row.width, 2.4f * row.reach).expanded (4.0f).getSmallestIntegerContainer());
    }
    shownPosition = position;
    const auto& t = table();
    alignas (64) std::array<float, points> left {}, right {};
    dsp::OscillatorPass pass;
    pass.increment = (std::uint32_t) ((std::uint64_t { 1 } << 32) / points);
    pass.gainLeft = 1.0f;
    pass.position = juce::jlimit (0.0f, 1.0f, position) * (float) (t.numFrames() - 1);
    const auto warp = (dsp::Warp) device.choice (prefix + "warpMode");
    pass.shape = dsp::warpShape (warp, value (prefix + "warp") * 0.01f);
    dsp::baselineOscillatorKernel() (t.level (drawnLevel), warp, pass, { left.data(), right.data(), points, nullptr });
    wave = left;
}

void TableDisplay::valuesChanged()
{
    if (std::exchange (drawnTable, &table()) != &table()) landscape.invalidate();
    shownPosition = -1.0f;
    showAt ((motion != nullptr ? motion->at (prefix + "position") : value (prefix + "position")) * 0.01f);
}

/** Of the wave at a place between the front, 0, and the back, 1, which is smaller, higher and further to the right. */
TableDisplay::Row TableDisplay::rowAt (float place) const
{
    const float width = (float) getWidth(), height = (float) getHeight() - (caption.isEmpty() ? 0.0f : 12.0f);
    return { width * (0.035f + 0.20f * place), height * (0.83f - 0.60f * place), width * 0.80f * (1.0f - 0.10f * place), height * 0.135f * (1.0f - 0.20f * place) };
}

template <class SampleAt>
juce::Path TableDisplay::lineAt (const Row& row, SampleAt&& sampleAt) const
{
    juce::Path path;
    for (int i = 0; i <= points; ++i)
    {
        const juce::Point<float> p { row.x + row.width * (float) i / (float) points, row.y - juce::jlimit (-1.2f, 1.2f, sampleAt (i % points)) * row.reach };
        if (i == 0) path.startNewSubPath (p);
        else        path.lineTo (p);
    }
    return path;
}

std::vector<DeviceDisplay::Handle> TableDisplay::handles() const
{
    const float position = value (prefix + "position") * 0.01f;
    const auto front = rowAt (0.0f), back = rowAt (1.0f), row = rowAt (position);
    Handle h { "Position", { row.x + row.width, row.y }, {}, { prefix + "position", [front, back] (float y) { return juce::jlimit (0.0, 100.0, 100.0 * (double) ((front.y - y) / (front.y - back.y))); } } };
    return { std::move (h) };
}

void TableDisplay::drawGround (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient::vertical (nightTop, 0.0f, nightBottom, (float) getHeight()));
    g.fillRect (getLocalBounds().toFloat().reduced (1.0f));
}

/** From the back to the front, each hiding what is behind it. */
void TableDisplay::drawLandscape (juce::Graphics& g) const
{
    const auto& t = table();
    const auto tint = device.color();
    const float height = (float) getHeight();
    g.reduceClipRegion (getLocalBounds().reduced (1));                  // the rim of the glass stays
    const int count = juce::jmin (getWidth() > 260 ? 28 : 14, juce::jmax (t.numFrames(), 1));

    for (int i = count; --i >= 0;)
    {
        const float place = count > 1 ? (float) i / (float) (count - 1) : 0.0f;
        const int frame = juce::roundToInt (place * (float) (t.numFrames() - 1));
        const auto row = rowAt (place);
        const auto line = lineAt (row, [&] (int p) { return t.read (drawnLevel, frame, (double) p / points); });
        const auto down = [&] (float to)
        {
            auto area = line;
            area.lineTo (row.x + row.width, to);
            area.lineTo (row.x, to);
            area.closeSubPath();
            return area;
        };

        g.setGradientFill (juce::ColourGradient::vertical (nightTop, 0.0f, nightBottom, height));
        g.fillPath (down (height + 2.0f));
        g.setGradientFill (juce::ColourGradient::vertical (tint.withAlpha (0.16f), row.y - row.reach, tint.withAlpha (0.0f), row.y + row.reach * 1.05f));
        g.fillPath (down (row.y + row.reach * 1.1f));
        g.setColour (tint.withAlpha (0.24f + 0.30f * (1.0f - place)));
        g.strokePath (line, juce::PathStrokeType (1.0f));
    }
}

void TableDisplay::drawShape (juce::Graphics& g)
{
    landscape.paint (g, getLocalBounds(), false, [this] (juce::Graphics& to) { drawLandscape (to); });
    g.setColour (caption.isNotEmpty() && own == nullptr ? color::meterHigh : color::text2);
    drawText (g, caption, TextStyle::small, getLocalBounds().reduced (8, 2).removeFromBottom (14));
}

void TableDisplay::draw (juce::Graphics& g)
{
    const auto line = lineAt (rowAt (juce::jlimit (0.0f, 1.0f, shownPosition)), [this] (int p) { return wave[(std::size_t) p]; });
    const bool isOn = device.isOn (prefix + "on");
    if (isOn)
    {
        g.setColour (color::modulation.withAlpha (0.22f));
        g.strokePath (line, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (isOn ? color::modulation : color::text2);
    g.strokePath (line, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
}
