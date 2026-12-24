#include "MainView.h"
#include "base/Text.h"
#include "commands/TrackCommands.h"
#include "ui/browser/PresetPicker.h"
#include "ui/devices/DevicePicker.h"

/** Choosing a sound or effect, wherever in the window it is asked for. */
namespace daw::ui
{
void MainView::pick (const PickerRequest& request)
{
    using What = PickerRequest::What;
    const auto from = getLocalArea (nullptr, request.from);

    switch (request.what)
    {
        case What::sound:
        case What::drum:        return pickSound (request, from);
        case What::effect:      return showDevicePicker (workspace, *this, from, request.track, request.afterDevice, &focusedPane());
        case What::input:       workspace.recording.setArmed (request.track, true); return;

        case What::changeSound:
            // What is chosen takes the place of the first instrument. Without one it is the first.
            for (auto& d : workspace.scene.devicesOn (request.track)) if (d.isInstrument) return showPresetPicker (workspace, d.number, *this, from);
            return pickSound (request, from);
    }
}

void MainView::pickSound (const PickerRequest& request, juce::Rectangle<int> from)
{
    using What = PickerRequest::What;
    const auto refOf = [] (int track) { return toJuce (trackRef (track).toString()); };
    const bool isOnTrack = request.what == What::changeSound || request.drum;
    const int track = request.drum ? request.drum->track : request.track;

    auto picker = std::make_unique<PresetPicker> (workspace, 0);
    const auto close = [p = juce::Component::SafePointer (picker.get())] { if (p != nullptr) if (auto* box = p->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss(); };
    picker->onClose = close;

    picker->onUse = [=, this, isNewRow = request.what == What::drum] (const PresetShelf::Entry& e)
    {
        if (e.missing.isNotEmpty()) { workspace.report (Error { e.missing.toStdString() }); return false; }
        juce::String script = toJuce (quoteText (e.preset.device + "/" + e.preset.name));
        if (isOnTrack)          script = "sound.use(" + script + ", on=" + refOf (track) + ")";
        else if (isNewRow)      script = "sound.add(" + script + ", in=" + refOf (track) + ")";
        else                    script = "sound.add(" + script + (track > 0 ? ", after=" + refOf (track) : juce::String()) + ")";

        const auto done = workspace.run ("Add " + e.name, script);
        if (done) workspace.openAdded (done->changes);
        return done.has_value();
    };

    // For recording, or for a plugin.
    if (request.what == What::sound)
        picker->setOther ("Empty track", [this, close]
        {
            const auto name = "Track " + juce::String (workspace.scene.trackList().size() + 1);
            if (const auto added = workspace.perform<commands::TrackAdd> ({ name.toStdString(), {}, {} })) workspace.open ({ .track = added->number });
            close();
        });

    juce::CallOutBox::launchAsynchronously (std::move (picker), from, this);
}
}
