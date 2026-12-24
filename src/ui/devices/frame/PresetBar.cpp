#include "PresetBar.h"
#include "commands/PresetCommands.h"
#include "commands/SoundUse.h"
#include "commands/TrackSound.h"
#include "library/Catalog.h"
#include "library/Presets.h"
#include "ui/devices/DeviceActions.h"
#include "ui/devices/ParameterText.h"
#include "ui/support/WindowServices.h"

namespace daw::ui
{
void stepPreset (Workspace& w, int number, int by)
{
    const auto& project = w.session.project();
    const auto* d = w.scene.device (number);
    auto* plugin = project.device (number);
    if (d == nullptr || plugin == nullptr) return;

    auto& catalog = library::Catalog::get();
    const auto type = d->type;
    std::string now;
    std::vector<library::SoundEntry> all;

    if (d->isInstrument)
    {
        const auto sound = commands::soundOf (project, *plugin);
        now = sound.id;
        all = catalog.neighbors (now);
        if (all.empty()) all = catalog.search ({}, sound.kind);
    }
    else
    {
        now = type + "/" + plugin->state[ids::presetName].toString().toStdString();
        all = catalog.search ({}, "effects");
        std::erase_if (all, [&] (auto& e) { return ! e.id.starts_with (type + "/"); });
    }

    if (all.empty()) return;
    const auto place = std::ranges::find (all, now, &library::SoundEntry::id);
    const int size = (int) all.size(), next = place == all.end() ? (by > 0 ? 0 : size - 1) : ((int) (place - all.begin()) + by + size) % size;
    const auto& entry = all[(std::size_t) next];

    if (! d->isInstrument)
    {
        w.perform<commands::PresetLoad> ({ DeviceRef { number }, entry.name }, "Load " + toJuce (entry.name));
        return;
    }

    // The next sound may be played by another device, whose window then takes the place of this one's.
    const bool hasWindow = plugin->windowState != nullptr && plugin->windowState->isWindowShowing();
    const auto preset = catalog.presetOf (entry.id);
    const auto device = w.perform<commands::SoundUse> ({ entry.id, TrackRef { w.scene.channelOf (number) }, DeviceRef { number } }, "Change sound to " + toJuce (entry.name));
    if (! device) return;
    if (hasWindow && device->number != number) openDevice (w, device->number);
    if (preset && ! w.transport.isPlaying() && w.onAudition) w.onAudition (&*preset);
}

PresetBar::PresetBar (ShownDevice& d, bool narrow) : device (d), isNarrow (narrow)
{
    setTitle ("Preset");
    for (auto* b : { &before, &after }) { addAndMakeVisible (b); b->setIconSize (narrow ? 10.0f : 12.0f); }
    before.onClick = [this] { stepPreset (device.workspace, device.number, -1); };
    after.onClick = [this] { stepPreset (device.workspace, device.number, 1); };
    refresh();
}

/** The settings that the preset has, in the order of the device's table. */
void PresetBar::readPreset()
{
    preset.clear();
    const auto* d = device.item();
    if (d == nullptr || shownName.isEmpty()) return;
    const auto found = presets::find (shownName.toStdString(), d->type);
    if (! found || found->name != shownName.toStdString()) return;

    for (int i = 0; i < device.numParameters(); ++i) preset.push_back (device.info (i).defaultValue);
    for (auto& [id, text] : found->settings)
        for (int i = 0; i < device.numParameters(); ++i)
            if (device.info (i).id == id)
                if (const auto v = parameterSpec (device.info (i), {}).read (toJuce (text))) preset[(std::size_t) i] = (float) *v;
}

void PresetBar::refresh()
{
    const auto* plugin = device.plugin();
    if (plugin == nullptr) return;
    const auto now = plugin->state[ids::presetName].toString();
    bool isNew = ! std::exchange (isRead, true);

    if (now != shownName)
    {
        shownName = now;
        isNew = true;
        repaint();
    }

    if (isNew) readPreset();
    if (! device.read (values) && ! isNew) return;

    bool differs = false;
    for (std::size_t i = 0; i < preset.size() && ! differs; ++i)
    {
        const auto& info = device.info ((int) i);
        const auto range = parameterSpec (info, {}).range;
        differs = info.id != devices::bypassId && std::abs (range.convertTo0to1 (range.getRange().clipValue (values[i])) - range.convertTo0to1 (range.getRange().clipValue (preset[i]))) > 0.004;
    }

    if (std::exchange (hasChanged, differs) != differs) repaint();
}

void PresetBar::resized()
{
    auto area = getLocalBounds().reduced (1);
    before.setBounds (area.removeFromLeft (isNarrow ? 20 : 21));
    after.setBounds (isNarrow ? area.removeFromRight (20) : area.removeFromLeft (21));
}

void PresetBar::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().toFloat(), isNarrow ? size::radiusControl : size::radiusGroup, isMouseOver() ? color::well : color::lineRow);

    auto area = isNarrow ? getLocalBounds().reduced (22, 0) : getLocalBounds().withTrimmedLeft (43).withTrimmedRight (8);
    if (! isNarrow)
    {
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.fillRect (area.getX(), 5, 1, getHeight() - 11);
        area.removeFromLeft (11);
    }

    const auto style = isNarrow ? TextStyle::small : TextStyle::strong;
    const auto text = shownName.isNotEmpty() ? shownName : juce::String ("Choose a preset");
    const int extra = (hasChanged ? 9 : 0) + 15, wide = juce::jmin (area.getWidth() - extra, juce::roundToInt (textWidth (text, style)) + 2);
    if (isNarrow) area = area.withSizeKeepingCentre (wide + extra, area.getHeight());

    g.setColour (shownName.isNotEmpty() ? color::text : color::text2);
    drawText (g, text, style, area.removeFromLeft (wide));
    if (hasChanged) drawDot (g, area.removeFromLeft (9).toFloat().getCentre(), 4.0f, device.look().accent);
    g.setColour (color::text3);
    drawIcon (g, Icon::chevronDown, area.removeFromLeft (15).toFloat(), 10.0f);
}

void PresetBar::mouseDown (const juce::MouseEvent&)
{
    servicesOf (*this).pick ({ .what = PickerRequest::What::changeSound, .track = device.workspace.scene.channelOf (device.number), .afterDevice = device.number, .from = getScreenBounds() });
}

Hint PresetBar::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    return { shownName.isEmpty() ? juce::String ("Preset") : shownName + (hasChanged ? ", changed" : ""), { { "Click", "Choose a preset" } } };
}
}
