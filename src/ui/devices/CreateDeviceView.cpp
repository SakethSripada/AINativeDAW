#include "ui/devices/GenericView.h"
#include "ui/devices/faces/AmpFace.h"
#include "ui/devices/faces/ArpFace.h"
#include "ui/devices/faces/CharacterFace.h"
#include "ui/devices/faces/ClipperFace.h"
#include "ui/devices/faces/CompressorFace.h"
#include "ui/devices/faces/ConvolutionFace.h"
#include "ui/devices/faces/DeesserFace.h"
#include "ui/devices/faces/DelayFace.h"
#include "ui/devices/faces/EpianoFace.h"
#include "ui/devices/faces/EqualizerFace.h"
#include "ui/devices/faces/FmFace.h"
#include "ui/devices/faces/FilterFace.h"
#include "ui/devices/faces/GateFace.h"
#include "ui/devices/faces/GrainDelayFace.h"
#include "ui/devices/faces/KitFace.h"
#include "ui/devices/faces/HarmonyFace.h"
#include "ui/devices/faces/LimiterFace.h"
#include "ui/devices/faces/MalletFace.h"
#include "ui/devices/faces/ModulationFace.h"
#include "ui/devices/faces/MultibandFace.h"
#include "ui/devices/faces/OrganFace.h"
#include "ui/devices/faces/ResonanceFace.h"
#include "ui/devices/faces/ReverbFace.h"
#include "ui/devices/faces/RotaryFace.h"
#include "ui/devices/faces/SaturatorFace.h"
#include "ui/devices/faces/StepsFace.h"
#include "ui/devices/faces/TapeFace.h"
#include "ui/devices/faces/TuneFace.h"
#include "ui/devices/faces/VocoderFace.h"
#include "ui/devices/plugins/PluginView.h"
#include "ui/devices/sampled/InstrumentView.h"
#include "ui/devices/views/Bass808View.h"
#include "ui/devices/views/CrushView.h"
#include "ui/devices/views/DrumView.h"
#include "ui/devices/views/NoteEffectViews.h"
#include "ui/devices/views/SamplerView.h"
#include "ui/devices/views/ShifterView.h"
#include "ui/devices/views/SlicerView.h"
#include "ui/devices/views/TimeGateView.h"
#include "ui/devices/views/TransientView.h"
#include "ui/devices/views/UtilityView.h"
#include "ui/devices/wavetable/WavetableView.h"

namespace daw::ui
{
std::unique_ptr<DeviceView> createDeviceView (Workspace& workspace, const DeviceItem& item)
{
    auto device = std::make_unique<ShownDevice> (workspace, item.number);
    if (dynamic_cast<te::ExternalPlugin*> (device->plugin()) != nullptr) return std::make_unique<PluginView> (std::move (device));
    if (device->builtIn() == nullptr || device->builtIn()->type() == nullptr) return nullptr;

    const auto type = item.type;
    if (type == "eq") return std::make_unique<EqualizerFace> (std::move (device));
    if (type == "sampler") return std::make_unique<SamplerView> (std::move (device));
    if (type == "instrument") return std::make_unique<InstrumentView> (std::move (device));
    if (type == "bass808") return std::make_unique<Bass808View> (std::move (device));
    if (type == "compressor") return std::make_unique<CompressorFace> (std::move (device));
    if (type == "character") return std::make_unique<CharacterFace> (std::move (device));
    if (type == "drum") return std::make_unique<DrumView> (std::move (device));
    if (type == "kit") return std::make_unique<KitFace> (std::move (device));
    if (type == "wavetable") return std::make_unique<WavetableView> (std::move (device));
    if (type == "fm") return std::make_unique<FmFace> (std::move (device));
    if (type == "epiano") return std::make_unique<EpianoFace> (std::move (device));
    if (type == "organ") return std::make_unique<OrganFace> (std::move (device));
    if (type == "mallet") return std::make_unique<MalletFace> (std::move (device));
    if (type == "rotary") return std::make_unique<RotaryFace> (std::move (device));
    if (type == "reverb") return std::make_unique<ReverbFace> (std::move (device));
    if (type == "convolution") return std::make_unique<ConvolutionFace> (std::move (device));
    if (type == "resonance") return std::make_unique<ResonanceFace> (std::move (device));
    if (type == "amp") return std::make_unique<AmpFace> (std::move (device));
    if (type == "delay") return std::make_unique<DelayFace> (std::move (device));
    if (type == "filter") return std::make_unique<FilterFace> (std::move (device));
    if (type == "graindelay") return std::make_unique<GrainDelayFace> (std::move (device));
    if (type == "steps") return std::make_unique<StepsFace> (std::move (device));
    if (type == "timegate") return std::make_unique<TimeGateView> (std::move (device));
    if (type == "slicer") return std::make_unique<SlicerView> (std::move (device));
    if (type == "multiband") return std::make_unique<MultibandFace> (std::move (device));
    if (type == "gate") return std::make_unique<GateFace> (std::move (device));
    if (type == "transient") return std::make_unique<TransientView> (std::move (device));
    if (type == "deesser") return std::make_unique<DeesserFace> (std::move (device));
    if (type == "clipper") return std::make_unique<ClipperFace> (std::move (device));
    if (type == "modulation") return std::make_unique<ModulationFace> (std::move (device));
    if (type == "tape") return std::make_unique<TapeFace> (std::move (device));
    if (type == "crush") return std::make_unique<CrushView> (std::move (device));
    if (type == "shifter") return std::make_unique<ShifterView> (std::move (device));
    if (type == "tune") return std::make_unique<TuneFace> (std::move (device));
    if (type == "harmony") return std::make_unique<HarmonyFace> (std::move (device));
    if (type == "vocoder") return std::make_unique<VocoderFace> (std::move (device));
    if (type == "limiter") return std::make_unique<LimiterFace> (std::move (device));
    if (type == "saturator") return std::make_unique<SaturatorFace> (std::move (device));
    if (type == "arp") return std::make_unique<ArpFace> (std::move (device));
    if (type == "chord") return std::make_unique<ChordView> (std::move (device));
    if (type == "scale") return std::make_unique<ScaleView> (std::move (device));
    if (type == "humanize") return std::make_unique<HumanizeView> (std::move (device));
    if (type == "noteecho") return std::make_unique<NoteEchoView> (std::move (device));
    if (type == "utility") return std::make_unique<UtilityView> (std::move (device));
    return std::make_unique<GenericView> (std::move (device));
}
}
