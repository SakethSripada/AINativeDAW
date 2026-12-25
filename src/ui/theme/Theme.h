#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** The colors, sizes and spacing of the interface. Views use these names, never numbers of
    their own, and draw surfaces with Surface.h. */
namespace daw::ui
{
/** A face from its top to its bottom. One light from above makes the top a little lighter. */
struct Shade
{
    juce::Colour top, bottom;

    Shade (juce::Colour flat) : top (flat), bottom (flat) {}
    Shade (juce::Colour t, juce::Colour b) : top (t), bottom (b) {}
    bool operator== (const Shade&) const = default;
};

namespace color
{
// Surfaces, dark to light. Neighbors are 5 to 13 levels apart.
inline const juce::Colour deep          { 0xff101113 };     // meters, rails, knob tracks, the clock
inline const juce::Colour ground        { 0xff17181a };     // the window behind the sheets
inline const juce::Colour well          { 0xff17181a };     // dropdowns, fields, segmented controls, graphs
inline const juce::Colour wellHover     { 0xff1f2123 };
inline const juce::Colour canvas        { 0xff1b1c1f };     // timeline, velocity
inline const juce::Colour recess        { 0xff212326 };     // rulers, the area behind devices
inline const juce::Colour panel         { 0xff26282b };     // sheets
inline const juce::Colour grouped       { 0xff2a2c2f };     // strips and headers inside a group
inline const juce::Colour raised        { 0xff2c2f32 };     // the selected tab and its toolbar
inline const juce::Colour menu          { 0xff303336 };     // menus and whatever else floats
inline const juce::Colour row           { 0xff363a3e };     // current row or strip where a flat color is needed

inline const juce::Colour control       { 0xff3c4044 };     // flat face, for hovered things without a box of their own
inline const juce::Colour controlHover  { 0xff4a4f54 };
inline const juce::Colour line          { 0xff303336 };     // lines inside graphs, faint and strong
inline const juce::Colour outline       { 0xff3d4145 };
inline const juce::Colour outlineHover  { 0xff63686d };

// Light. Surface.h puts these where they belong.
inline const juce::Colour lightEdge     { 0x12ffffff };     // inside the top of what is raised
inline const juce::Colour shadeUnder    { 0x61000000 };     // below it
inline const juce::Colour sinkEdge      { 0x6b000000 };     // inside the top of what is sunk
inline const juce::Colour sinkLip       { 0x0effffff };     // below it
inline const juce::Colour colorEdge     { 0x42ffffff };     // top line of a colored band
inline const juce::Colour groove        { 0x33000000 };     // the only divider inside a sheet
inline const juce::Colour separator     { 0x12ffffff };     // between groups of a menu
inline const juce::Colour selectRing    { 0x8cece7db };     // selected strip or device

inline const juce::Colour text          { 0xffe6e3dc };
inline const juce::Colour text2         { 0xffaeb0ae };
inline const juce::Colour text3         { 0xff969a9c };     // too faint for use on row or on a face
inline const juce::Colour textOff       { 0xff63686d };
inline const juce::Colour emptyMark     { 0xff74797c };     // the plus in an empty slot
inline const juce::Colour ink           { 0xff141516 };     // text on any colored or bone fill

inline const juce::Colour on            { 0xffece7db };     // anything active
inline const juce::Colour select        { 0xfffffaf0 };     // selection outline and playhead
inline const juce::Colour proposal      { 0xff58d0ae };     // what an agent proposes, and nothing else
inline const juce::Colour proposalDim   { 0xff17362f };
inline const juce::Colour record        { 0xffe5484d };
inline const juce::Colour mute          { 0xffe0a13c };
inline const juce::Colour solo          { 0xff6fb1e0 };
inline const juce::Colour lamp          { 0xffa3d468 };     // the light of a track that is on

inline const juce::Colour meterLow      { 0xffa7b3a8 };
inline const juce::Colour meterMid      { 0xffe3c45e };
inline const juce::Colour meterHigh     { 0xfff0804f };

inline const juce::Colour modulation    { 0xffffb48a };     // what moves a value besides the hand, in every device
inline const juce::Colour reduction     { 0xffffb27a };     // by how much a device turns down

inline const juce::Colour lineRow       { 0xff141517 };     // under the rows of the timeline
inline const juce::Colour lineBar       { 0xff232528 };     // timeline grid, faintest first
inline const juce::Colour lineSection   { 0xff2c2f32 };
inline const juce::Colour lineGuide     { 0xff25282b };     // across the velocity lane
inline const juce::Colour section       { 0xff32363a };     // chips of the song's sections
inline const juce::Colour mutedClip     { 0xff4a4e53 };     // band of a muted clip, then its body, notes and name
inline const juce::Colour mutedBody     { 0xff303336 };
inline const juce::Colour mutedMark     { 0xff7d8185 };
inline const juce::Colour mutedName     { 0xffb9bbb9 };
inline const juce::Colour thumb         { 0xff50555a };     // of scrollbars
inline const juce::Colour value         { 0xff363a3e };     // a slider's field up to its value
inline const juce::Colour valueHover    { 0xff42474b };
inline const juce::Colour valueOff      { 0xff232528 };
inline const juce::Colour railFill      { 0xff8f9391 };     // a small fader's rail up to its thumb
}

namespace shade
{
inline const Shade face         { juce::Colour (0xff43474c), juce::Colour (0xff393c40) };      // buttons
inline const Shade faceHover    { juce::Colour (0xff50555a), juce::Colour (0xff454a4f) };
inline const Shade facePress    { juce::Colour (0xff303336) };
inline const Shade faceOff      { juce::Colour (0xff303336) };                                  // disabled
inline const Shade onFace       { juce::Colour (0xfff4efe4), juce::Colour (0xffe2ddd0) };      // anything active, with ink on it
inline const Shade row          { juce::Colour (0xff383c40), juce::Colour (0xff32363a) };      // current row
inline const Shade strip        { juce::Colour (0xff41464b), juce::Colour (0xff33373b) };      // selected mixer strip
inline const Shade capsule      { juce::Colour (0xff3a3e42), juce::Colour (0xff313437) };      // transport keys
inline const Shade litKey       { juce::Colour (0xff4a4f54), juce::Colour (0xff3d4145) };      // a key that is on and says so with its light
inline const Shade header       { juce::Colour (0xff3a3e42), juce::Colour (0xff32363a) };      // of a device
inline const Shade stepEven     { juce::Colour (0xff44484d), juce::Colour (0xff3b3f43) };      // empty steps, by beat
inline const Shade stepOdd      { juce::Colour (0xff363a3e), juce::Colour (0xff2f3236) };

/** A colored face: 7 % toward white at the top, 6 % toward black at the bottom. */
inline Shade of (juce::Colour c)     { return { c.interpolatedWith (juce::Colours::white, 0.07f), c.interpolatedWith (juce::Colours::black, 0.06f) }; }
}

namespace color
{
/** The face of something that is on but can't be changed now, with ink on it. */
inline juce::Colour onButOff (juce::Colour active)      { return active.interpolatedWith (panel, 0.6f); }
}

namespace size
{
inline constexpr int transport = 56, hintBar = 24, menuBar = 26, header = 32, toolbar = 36, noticeBar = 28;
inline constexpr int controlHeight = 24, fieldHeight = 20, primaryHeight = 26, smallestTarget = 22;
inline constexpr int trackHeader = 236, dragThreshold = 3;

/** Space: the window's margin and what is between sheets, the edge of a sheet to its content,
    and inside a group, between related controls and between groups. Groups need no line. */
inline constexpr int gutter = 6, inset = 12, gap = 4, relatedGap = 6, groupGap = 16;
inline constexpr int grooveInset = 12;

/** Corners grow with the thing: about a fifth of its height, up to a sheet's 7. A shape inside
    another takes innerRadius(), and a very small one cornerRadius(), both in Surface.h. */
inline constexpr float radiusNote = 3.0f;       // notes, cells of a segmented control
inline constexpr float radiusItem = 4.0f;       // clips, steps, sections, letters, menu rows, fader caps
inline constexpr float radiusControl = 5.0f;    // buttons, dropdowns, fields, slots, graphs, the current row
inline constexpr float radiusGroup = 6.0f;      // the clock, mixer strips
inline constexpr float radiusSheet = 7.0f;      // regions, devices, menus, the selected tab, glass
}
}
