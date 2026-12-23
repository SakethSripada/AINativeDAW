#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** The colours, sizes and spacing of the interface. Views use these names, never numbers of their own. */
namespace daw::ui
{
namespace colour
{
inline const juce::Colour edge          { 0xff0e0f10 };     // gaps between regions
inline const juce::Colour trough        { 0xff121314 };     // meters, sliders and knob tracks
inline const juce::Colour canvas        { 0xff1a1b1d };     // timeline, note grid, text fields
inline const juce::Colour recess        { 0xff1f2123 };     // rulers
inline const juce::Colour panel         { 0xff232527 };
inline const juce::Colour grouped       { 0xff282a2c };     // strips inside a group
inline const juce::Colour raised        { 0xff2b2d30 };     // editor toolbars, menus
inline const juce::Colour row           { 0xff34373a };     // current row or strip
inline const juce::Colour control       { 0xff383b3f };
inline const juce::Colour controlHover  { 0xff44484d };
inline const juce::Colour controlPress  { 0xff2f3235 };
inline const juce::Colour line          { 0xff303336 };
inline const juce::Colour outline       { 0xff3d4145 };     // of fields
inline const juce::Colour outlineHover  { 0xff63686d };

inline const juce::Colour text          { 0xffe6e3dc };
inline const juce::Colour text2         { 0xffaeb0ae };
inline const juce::Colour text3         { 0xff969a9c };     // too faint for use on control
inline const juce::Colour textOff       { 0xff63686d };
inline const juce::Colour ink           { 0xff141516 };     // text on any coloured or bone fill

inline const juce::Colour on            { 0xffece7db };     // anything active
inline const juce::Colour select        { 0xfffffaf0 };     // selection outline and playhead
inline const juce::Colour proposal      { 0xff58d0ae };     // what an agent proposes, and nothing else
inline const juce::Colour proposalDim   { 0xff17362f };
inline const juce::Colour record        { 0xffe5484d };
inline const juce::Colour mute          { 0xffe0a13c };
inline const juce::Colour solo          { 0xff6fb1e0 };

inline const juce::Colour meterLow      { 0xffa7b3a8 };
inline const juce::Colour meterMid      { 0xffe3c45e };
inline const juce::Colour meterHigh     { 0xfff0804f };

inline const juce::Colour lineBar       { 0xff2a2d2f };     // timeline grid, faintest first
inline const juce::Colour lineBar4      { 0xff2a2d2f };
inline const juce::Colour lineSection   { 0xff35393c };
inline const juce::Colour mutedClip     { 0xff4a4d53 };
inline const juce::Colour thumb         { 0xff4a4e53 };
}

namespace size
{
inline constexpr int transport = 46, hintBar = 24, menuBar = 26, header = 30, toolbar = 32, noticeBar = 28;
inline constexpr int controlHeight = 22, fieldHeight = 20, primaryHeight = 26;
inline constexpr int trackHeader = 212, inset = 10, gap = 4, groupGap = 12;
inline constexpr float radiusItem = 2.0f, radiusControl = 3.0f, radiusMenu = 4.0f;
inline constexpr int dragThreshold = 3;
}
}
