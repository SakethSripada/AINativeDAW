#include "DeviceLook.h"
#include "ui/theme/LucidePaths.h"

namespace daw::ui
{
namespace
{
juce::Colour rgb (juce::uint32 c)       { return juce::Colour (0xff000000 | c); }

const DeviceLook& neutral()
{
    static const DeviceLook look { rgb (0xc9c5bb), 0.0f, Cap::slate, Texture::plain, lucide::plug };
    return look;
}
}

const std::map<std::string_view, DeviceLook>& DeviceLook::all()
{
    static const std::map<std::string_view, DeviceLook> looks
    {
        // Instruments
        { "wavetable",  { rgb (0xa68cff), 0.09f, Cap::slate, Texture::plain, "M2 17c2.5 0 2.5-10 5-10s2.5 10 5 10 2.5-10 5-10 2.5 5 5 5M4 21h16" } },
        { "fm",         { rgb (0xc48cff), 0.09f, Cap::slate, Texture::plain, "M3 7a3 3 0 1 0 6 0a3 3 0 1 0 -6 0zM3 17a3 3 0 1 0 6 0a3 3 0 1 0 -6 0zM15 12a3 3 0 1 0 6 0a3 3 0 1 0 -6 0zM8.6 8.4 15.2 11M8.6 15.6 15.2 13" } },
        { "bass808",    { rgb (0xff6a48), 0.09f, Cap::scallop, Texture::weight, "M2 12c1-9 3-9 4 0s3 7 4 0 2.5-5 3.3 0 2 3 2.7 0h6" } },
        { "drum",       { rgb (0xf0cd4c), 0.07f, Cap::candy, Texture::plain, "M3 8a9 4 0 1 0 18 0a9 4 0 1 0 -18 0zM3 8v8a9 4 0 0 0 18 0V8" } },
        { "kit",        { rgb (0xe9c463), 0.07f, Cap::metal, Texture::plain, "M6 15a6 6 0 1 0 12 0a6 6 0 1 0 -12 0zM2 5h6M16 5h6M5 5v15M19 5v15M12 12v6M9 15h6" } },
        { "sampler",    { rgb (0xff86a8), 0.08f, Cap::slate, Texture::plain, "M3 10v4M6.6 6v12M10.2 9v6M13.8 3v18M17.4 8v8M21 11v2" } },
        { "slicer",     { rgb (0xf77f95), 0.08f, Cap::slate, Texture::plain, lucide::slice } },
        { "instrument", { rgb (0xdcb27c), 0.10f, Cap::bone, Texture::wood, "M4 20V9c0-4 3-6 6.5-6S16 6 16 9s4 2 4 6v5zM4 15h16M8 15v5M12 15v5M16 15v5" } },
        { "epiano",     { rgb (0xf5c08a), 0.08f, Cap::bone, Texture::plain, "M3 5h4v6H3zM7 8h9M16 5c1 2 1 4 0 6M20.5 5.5v5M8 20l3-7" } },
        { "mallet",     { rgb (0xdcae5c), 0.10f, Cap::bone, Texture::wood, "M3 14h18v4H3zM7 18v3M17 18v3M12.5 9 19 3M8.5 9.5a2.2 2.2 0 1 0 4.4 0a2.2 2.2 0 1 0 -4.4 0z" } },
        { "organ",      { rgb (0xe28a66), 0.10f, Cap::bone, Texture::wood, "M4 3h16M6 3v8M12 3v14M18 3v5M4 11h4v4H4zM10 17h4v4h-4zM16 8h4v4h-4z" } },

        // What plays notes in another way
        { "arp",        { rgb (0xdd7fe2), 0.08f, Cap::candy, Texture::plain, "M3 18h3M8 13h3M13 8h3M18 3h3M18 18h3M13 18h.01" } },
        { "chord",      { rgb (0xd093ec), 0.08f, Cap::slate, Texture::plain, "M4 19a3.5 2.5 0 1 0 7 0a3.5 2.5 0 1 0 -7 0zM4 13a3.5 2.5 0 1 0 7 0a3.5 2.5 0 1 0 -7 0zM11 19V3h6" } },
        { "scale",      { rgb (0xc98ae0), 0.08f, Cap::slate, Texture::plain, "M7 3v18M17 3v18M7 7h10M7 12h10M7 17h10" } },
        { "humanize",   { rgb (0xe596d2), 0.08f, Cap::slate, Texture::plain, "M8 7a4 4 0 1 0 8 0a4 4 0 1 0 -8 0zM4 21c0-5 3-8 8-8s8 3 8 8" } },
        { "noteecho",   { rgb (0xcf76cc), 0.08f, Cap::slate, Texture::plain, "M2.5 17.5a2.75 2.2 0 1 0 5.5 0a2.75 2.2 0 1 0 -5.5 0zM8 17.5V4M13 17.5V8M17.5 17.5v-6M21.5 17.5v-3" } },

        // Tone and dynamics
        { "eq",         { rgb (0x5fcbe6), 0.06f, Cap::slate, Texture::plain, "M2 14c4 0 4-7 8-7s4 10 8 10 3-5 4-5" } },
        { "resonance",  { rgb (0x93cfd8), 0.06f, Cap::slate, Texture::plain, "M2 18h4l2.5-13L11 18h3l2-6 2 6h4" } },
        { "filter",     { rgb (0x4fb4dc), 0.06f, Cap::slate, Texture::plain, "M2 12h7c3 0 3-6 5.5-6S18 13 22 20" } },
        { "compressor", { rgb (0xb2d957), 0.05f, Cap::metal, Texture::brushed, "M4 20 12 11 20 8M4 4v16h16" } },
        { "character",  { rgb (0xd9b978), 0.07f, Cap::scallop, Texture::brushed, "M3 16a9 9 0 0 1 18 0M12 16 16 8.5M3 20.5h18" } },
        { "multiband",  { rgb (0xc3d27a), 0.05f, Cap::metal, Texture::brushed, "M3 8h7l4-4h7M3 14h7l4-4h7M3 20h7l4-4h7" } },
        { "limiter",    { rgb (0xa3cf6a), 0.05f, Cap::metal, Texture::brushed, "M3 4h18M4 20 10 9h10" } },
        { "clipper",    { rgb (0xd0d860), 0.05f, Cap::metal, Texture::brushed, "M2 12 5 6h5l4 12h5l3-6" } },
        { "gate",       { rgb (0x8fbf8a), 0.05f, Cap::metal, Texture::brushed, "M2 19h5V6h10v13h5" } },
        { "transient",  { rgb (0xa4c08c), 0.05f, Cap::metal, Texture::brushed, "M3 20 7 4l3 10c3 4 6 5 11 6" } },
        { "deesser",    { rgb (0xa9b98a), 0.05f, Cap::metal, Texture::brushed, "M14 6.5C13 4.7 11.2 4 9 4c-3 0-5 1.5-5 4 0 5 10 3 10 8 0 2.5-2 4-5 4-2.5 0-4.5-1-5.5-3M20 8v8M17.5 13.5 20 16l2.5-2.5" } },


        // The voice
        { "tune",       { rgb (0xf4a58e), 0.08f, Cap::slate, Texture::plain, "M8 3v6a4 4 0 0 0 8 0V3M12 13v8" } },
        { "harmony",    { rgb (0xeeb49f), 0.08f, Cap::slate, Texture::plain, "M2 8c4-5 6 5 10 0s6 5 10 0M2 14c4-5 6 5 10 0s6 5 10 0M2 20c4-5 6 5 10 0s6 5 10 0" } },
        { "vocoder",    { rgb (0xdf9585), 0.08f, Cap::slate, Texture::plain, "M5 5a3 3 0 0 1 6 0v6a3 3 0 0 1 -6 0zM2 11a6 6 0 0 0 12 0M8 17v4M18 6v12M22 9v6" } },

        // Dirt, movement and space
        { "saturator",  { rgb (0xff9c3c), 0.08f, Cap::scallop, Texture::grille, "M2 19h4c5 0 5-14 10-14h6" } },
        { "amp",        { rgb (0xf5b04a), 0.07f, Cap::bone, Texture::grille, "M4 3h16v18H4zM8 14.5a4 4 0 1 0 8 0a4 4 0 1 0 -8 0zM8 6.8h.01M12 6.8h.01M16 6.8h.01" } },
        { "tape",       { rgb (0xdd9873), 0.08f, Cap::bone, Texture::brushed, "M2.5 5h19v14h-19zM6 11a2 2 0 1 0 4 0a2 2 0 1 0 -4 0zM14 11a2 2 0 1 0 4 0a2 2 0 1 0 -4 0zM8 19l1-3h6l1 3" } },
        { "crush",      { rgb (0xeb8a4e), 0.08f, Cap::scallop, Texture::grille, "M3 20h5v-5h4v-5h4V5h5" } },
        { "modulation", { rgb (0x8b96f7), 0.08f, Cap::disc, Texture::plain, "M2 12c3-9 6-9 10 0s7 9 10 0M2 12c3 9 6 9 10 0s7-9 10 0" } },
        { "shifter",    { rgb (0x7c86e8), 0.08f, Cap::disc, Texture::plain, "M7 20V5M3.5 8.5 7 5l3.5 3.5M17 4v15M13.5 15.5 17 19l3.5-3.5" } },
        { "rotary",     { rgb (0xd19a72), 0.09f, Cap::scallop, Texture::grille, "M4 12a8 8 0 1 0 16 0a8 8 0 1 0 -16 0zM12 12 8.6 5.2M12 12l3.4-6.4M8.6 5.2c2-1 5-1 6.8.4M12 12v5" } },
        { "delay",      { rgb (0x5f9dff), 0.08f, Cap::disc, Texture::plain, "M2.5 12a3.5 3.5 0 1 0 7 0a3.5 3.5 0 1 0 -7 0zM12.5 12a2.4 2.4 0 1 0 4.8 0a2.4 2.4 0 1 0 -4.8 0zM20 12a1.3 1.3 0 1 0 2.6 0a1.3 1.3 0 1 0 -2.6 0z" } },
        { "graindelay", { rgb (0xa3b5ff), 0.08f, Cap::disc, Texture::plain, "M4 12h4M10 7h4M10 17h3M17 4.5h3M16 12h5M17 19h3" } },
        { "steps",      { rgb (0xe99ac6), 0.08f, Cap::candy, Texture::plain, "M3 20v-5h4.5v5M7.5 20V9H12v11M12 20v-8h4.5v8M16.5 20V4H21v16" } },
        { "timegate",   { rgb (0x6cb0f4), 0.08f, Cap::disc, Texture::plain, "M3 18V7h4v11M10 18v-5h4v5M17 18V4h4v14" } },
        { "reverb",     { rgb (0xb4c4ee), 0.08f, Cap::halo, Texture::dusk, "M3 21V10a9 7 0 0 1 18 0v11M7.5 21v-9a4.5 4 0 0 1 9 0v9M11 21v-6h2v6" } },
        { "convolution", { rgb (0xc7bfe6), 0.08f, Cap::halo, Texture::dusk, "M3 20V4M7.5 20V9M12 20v-8M16.5 20v-5M21 20v-2.5" } },
        { "utility",    { rgb (0xaeb0ae), 0.00f, Cap::slate, Texture::plain, "M4 12a8 8 0 1 0 16 0a8 8 0 1 0 -16 0zM12 12l4.5-4.5" } }
    };

    return looks;
}

const DeviceLook& DeviceLook::of (std::string_view device)
{
    const auto found = all().find (device);
    return found != all().end() ? found->second : neutral();
}

Shade DeviceLook::plate() const     { return { color::raised.interpolatedWith (accent, tint), color::panel.interpolatedWith (accent, 0.45f * tint) }; }

Shade DeviceLook::header() const
{
    const float amount = tint > 0.0f ? 1.0f : 0.0f;
    return { rgb (0x33373b).interpolatedWith (accent, 0.08f * amount), rgb (0x2b2f33).interpolatedWith (accent, 0.06f * amount) };
}

Shade DeviceLook::glass() const     { return { rgb (0x0d0e10).interpolatedWith (accent, 0.03f), rgb (0x101114).interpolatedWith (accent, 0.10f) }; }
Shade DeviceLook::face() const      { return { accent.interpolatedWith (juce::Colours::white, 0.10f), accent.interpolatedWith (juce::Colours::black, 0.07f) }; }
juce::Colour DeviceLook::heading() const    { return color::text2.interpolatedWith (accent, 0.35f); }

juce::Colour DeviceLook::plateAt (float fraction) const     { return plateAt (plate(), fraction); }

juce::Colour DeviceLook::plateAt (const Shade& s, float fraction) const
{
    const auto c = s.top.interpolatedWith (s.bottom, juce::jlimit (0.0f, 1.0f, fraction));
    if (texture == Texture::weight) return c.interpolatedWith (juce::Colours::black, 0.20f * juce::jlimit (0.0f, 1.0f, (fraction - 0.4f) / 0.6f));
    if (texture != Texture::dusk) return c;

    // Cool light from above and warm light from below.
    const float side = juce::jlimit (-1.0f, 1.0f, 2.0f * fraction - 1.0f);
    return c.interpolatedWith (rgb (side < 0.0f ? 0xb4c4ee : 0xffd9b0), 0.05f * std::abs (side));
}
}
