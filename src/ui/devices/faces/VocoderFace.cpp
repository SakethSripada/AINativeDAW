#include "VocoderFace.h"

namespace daw::ui
{
using namespace dsp::vocoder;

VocoderFace::VocoderFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (bands);
    addAndMakeVisible (sidechain);
    for (auto* id : { "engine", "source", "wave" }) addSegments (id);
    addChoice ("idle", "Without notes");
    addSwitch ("freeze", "Hold vowel");
    dynamic_cast<ParameterSwitch&> (control ("freeze")).setOnColor (device.color());
    addKnobs ({ { "bands", "Bands" }, { "low", "Low" }, { "high", "High" }, { "attack", "Attack" }, { "release", "Release" }, { "shift", "Throat" },
                { "octave", "Octave" }, { "detune", "Detune" }, { "noise", "Breath" }, { "glide", "Glide" },
                { "whiten", "Even out" }, { "consonants", "Consonants" }, { "mix", "Mix" } });
}

void VocoderFace::layOut (Page page, juce::Point<int> size)
{
    if (page == Page::docked)
    {
        const int more = size.y - 300;
        put ("engine", { 8, 36, 130, ParameterSegments::height });
        put ("source", { 148, 36, 190, ParameterSegments::height });
        sidechain.setWords ("Track", "None");
        putComponent (sidechain, { 348, 37, size.x - 456, 22 });
        put ("freeze", { size.x - 96, 37, 88, 22 });
        putComponent (bands, { 8, 66, size.x - 16, 144 + more });
        putKnobs ({ 8, 270 + more, size.x - 16, 0 }, Knob::Size::medium, { "bands", "attack", "release", "shift", "octave", "noise", "consonants", "mix" });
        return;
    }

    put ("engine", { 12, 48, 170, ParameterSegments::height });
    put ("source", { 200, 48, 230, ParameterSegments::height });
    sidechain.setWords ({}, "No track");
    putComponent (sidechain, { 438, 48, 170, 24 });
    put ("freeze", { 724, 48, 104, 24 });

    if (page == Page::simple)
    {
        putComponent (bands, { 12, 80, 816, 262 });
        putKnob ("bands", 72, 454, Knob::Size::hero, 110);
        putKnobs ({ 140, 454, 688, 0 }, Knob::Size::large, { "attack", "release", "shift", "octave", "noise", "consonants" });
        return;
    }

    putComponent (bands, { 12, 80, 816, 186 });
    putGroup ({ 12, 276, 510, 98 }, "The voice");
    putKnobs ({ 16, 345, 502, 0 }, Knob::Size::normal, { "bands", "low", "high", "attack", "release", "shift" });
    putGroup ({ 532, 276, 296, 98 }, "Words");
    putKnobs ({ 536, 345, 288, 0 }, Knob::Size::normal, { "whiten", "consonants" });
    putGroup ({ 12, 384, 816, 100 }, "The synth that speaks");
    put ("wave", { 24, 414, 200, ParameterSegments::height });
    put ("idle", { 24, 448, 200, 24 });
    putKnobs ({ 240, 454, 580, 0 }, Knob::Size::normal, { "octave", "detune", "noise", "glide" });
}

/** Some are set in the picture. */
bool VocoderFace::isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const
{
    return id == "low" || id == "high" || DeviceFace::isOnSimplePage (id, shown);
}

void VocoderFace::refresh()
{
    DeviceFace::refresh();
    sidechain.refresh();

    const bool usesBands = device.choice ("engine") == bandEngine;
    for (auto* id : { "bands", "low", "high", "whiten" }) setUsed (id, usesBands);
    sidechain.setEnabled (device.choice ("source") == dsp::vocoder::sidechain);

    // The synth also stands in for a track that isn't routed.
    const bool hearsSynth = device.choice ("source") == builtIn || ! sidechain.isUsed();
    for (auto* id : { "wave", "idle", "octave", "detune", "noise", "glide" }) setUsed (id, hearsSynth);
}
}
