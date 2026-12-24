#include "WavetableDisplays.h"
#include "dsp/synth/LaneFilter.h"
#include "dsp/synth/FactoryTables.h"
#include "commands/SynthCommands.h"
#include "dsp/devices/wavetable/WavetableDevice.h"
#include "ui/support/Prompt.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace
{
/** A bright level is still smooth when drawn this small. */
constexpr int drawnLevel = 5;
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

void TableDisplay::valuesChanged()
{
    const auto& table = this->table();
    const float position = value (prefix + "position") * 0.01f * (float) (table.numFrames() - 1);

    // The synth's own oscillator plays one cycle, so every warp looks as it sounds.
    alignas (64) std::array<float, points> left {}, right {};
    dsp::OscillatorPass pass;
    pass.increment = (std::uint32_t) ((std::uint64_t { 1 } << 32) / points);
    pass.gainLeft = 1.0f;
    pass.position = position;
    const auto warp = (dsp::Warp) device.choice (prefix + "warpMode");
    pass.shape = dsp::warpShape (warp, value (prefix + "warp") * 0.01f);
    dsp::baselineOscillatorKernel() (table.level (drawnLevel), warp, pass, { left.data(), right.data(), points, nullptr });
    wave = left;
}

std::vector<DeviceDisplay::Handle> TableDisplay::handles() const
{
    const float height = (float) getHeight() - 20.0f;
    return { { "Position", { (float) getWidth() - 9.0f, 10.0f + height * (1.0f - value (prefix + "position") * 0.01f) }, {},
               { prefix + "position", [height] (float y) { return 100.0 * (1.0 - (y - 10.0f) / height); } } } };
}

void TableDisplay::draw (juce::Graphics& g)
{
    const auto& table = this->table();
    const float width = (float) getWidth() - 44.0f, height = (float) getHeight() - (caption.isEmpty() ? 0.0f : 12.0f), amplitude = height * 0.17f;
    const float position = value (prefix + "position") * 0.01f;

    // From the back to the front: higher positions sit higher and further right.
    const auto lineAt = [&] (float place, auto&& sampleAt)
    {
        const float x = 6.0f + place * 20.0f, y = height * (0.76f - 0.5f * place);
        juce::Path path;
        for (int i = 0; i <= points; i += 2)
        {
            const juce::Point<float> p { x + width * (float) i / points, y - juce::jlimit (-1.2f, 1.2f, sampleAt (i % points)) * amplitude };
            if (i == 0) path.startNewSubPath (p);
            else        path.lineTo (p);
        }
        return path;
    };

    const int count = juce::jmin (stacked, table.numFrames());
    for (int i = count; --i >= 0;)
    {
        const float place = count > 1 ? (float) i / (float) (count - 1) : 0.0f;
        const int frame = juce::roundToInt (place * (float) (table.numFrames() - 1));
        g.setColour (color::outlineHover.withAlpha (0.55f));
        g.strokePath (lineAt (place, [&] (int p) { return table.read (drawnLevel, frame, (double) p / points); }), juce::PathStrokeType (1.0f));
    }

    g.setColour (device.isOn (prefix + "on") ? device.color() : color::text2);
    g.strokePath (lineAt (position, [&] (int p) { return wave[(std::size_t) p]; }), juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    g.setColour (caption.isNotEmpty() && own == nullptr ? color::meterHigh : color::text2);
    drawText (g, caption, TextStyle::small, getLocalBounds().reduced (6, 2).removeFromBottom (14));
}

//==============================================================================
void SynthFilterCurve::valuesChanged()
{
    using namespace dsp::polysynth;
    const auto type = (FilterType) device.choice (prefix + "type");
    const FilterSettings settings { value (prefix + "cutoff"), value (prefix + "drive"), value (prefix + "resonance") * 0.01f, value (prefix + "morph") * 0.01f, value (prefix + "mix") * 0.01f };
    const double rate = device.sampleRate();

    response.measure (rate, [&] (float* left, float* right)
    {
        LaneFilter filter;
        std::vector<float> leftMemory (1 << 14), rightMemory (1 << 14);
        filter.start (type, leftMemory, rightMemory);
        filter.setTarget (settings, rate, 1, true);

        if (filter.family() == FilterFamily::comb) return filter.processComb (left, right, MeasuredResponse::length);

        std::array<FilterLane, FilterBatch::size> spare {};
        dsp::AlignedVector silence (MeasuredResponse::length + 16);
        FilterBatch batch;
        for (int i = 0; i < FilterBatch::size; ++i)
        {
            batch.lanes[i] = i == 0 ? &filter.lane() : &spare[(std::size_t) i];
            batch.left[i] = i == 0 ? left : silence.data();
            batch.right[i] = i == 0 ? right : silence.data();
        }
        baselineFilterKernel() (filter.family(), batch, MeasuredResponse::length);
    });

    line = response.pathFor ((float) getWidth(), (float) getHeight() * 0.4f, (float) getHeight() / 60.0f);
}

std::vector<DeviceDisplay::Handle> SynthFilterCurve::handles() const
{
    const FrequencyAxis axis { (float) getWidth() };
    const float height = (float) getHeight() - 20.0f;
    return { { "Cutoff and resonance", { axis.xOf (juce::jlimit (20.0f, 20000.0f, value (prefix + "cutoff"))), 10.0f + height * (1.0f - value (prefix + "resonance") * 0.01f) },
               { prefix + "cutoff", [axis] (float x) { return axis.frequencyAt (x); } },
               { prefix + "resonance", [height] (float y) { return 100.0 * (1.0 - (y - 10.0f) / height); } } } };
}

void SynthFilterCurve::draw (juce::Graphics& g)
{
    FrequencyAxis::drawGrid (g, getLocalBounds());
    drawLitCurve (g, line, device.isOn (prefix + "on") ? device.color() : color::thumb, 0.0f, (float) getHeight());
}

//==============================================================================
void LfoDisplay::draw (juce::Graphics& g)
{
    dsp::LfoSettings s;
    s.shape = (dsp::LfoShape) device.choice (prefix + "shape");
    const float width = (float) getWidth(), middle = (float) getHeight() * 0.5f, reach = middle - 8.0f;

    const PixelGrid grid (g);
    g.setColour (color::lineBar);
    for (int i = 1; i < 4; ++i) g.fillRect (grid.down (width * (float) i / 4.0f, 0.0f, (float) getHeight()));
    g.setColour (color::line);
    g.fillRect (grid.across (0.0f, middle, width));

    // Random shapes hold one value for each cycle, so they need several to be recognized.
    const bool isRandom = s.shape == dsp::LfoShape::sampleAndHold || s.shape == dsp::LfoShape::smoothRandom;
    const double cycles = isRandom ? 8.0 : 1.0, phase = value (prefix + "phase") / 360.0;

    juce::Path path;
    for (float x = 0.0f; x <= width; x += 1.0f)
    {
        const float y = middle - reach * dsp::Lfo::shapeAt (s, phase + juce::jmin (0.9999, (double) x / width) * cycles, 1);
        if (x == 0.0f) path.startNewSubPath (x, y);
        else           path.lineTo (x, y);
    }

    drawLitCurve (g, path, device.color(), middle - reach, (float) getHeight());
}
}
