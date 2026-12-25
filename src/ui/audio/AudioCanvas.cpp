#include "AudioCanvas.h"
#include "commands/AudioEditCommands.h"
#include "commands/ClipCommands.h"
#include "ui/audio/AudioDrags.h"
#include "ui/support/PointerMenu.h"
#include "ui/support/TimeText.h"

namespace daw::ui
{
namespace
{
constexpr double lowestGain = -36.0, highestGain = 24.0;        // decibels that the line for the gain can show
constexpr int reachOfPin = 6, reachOfAttack = 5, reachOfEdge = 6, reachOfHandle = 8, reachOfGain = 4;
constexpr double shortestFade = 8.0;                            // pixels; below, its curve has no handle
}

AudioCanvas::AudioCanvas (AudioState& s) : state (s), timeline (*this, s.axis, s.scrollY, AudioState::finest, 1.0e9)
{
    setOpaque (true);
    setTitle ("Audio file");
    setWantsKeyboardFocus (true);                               // for Escape
    waveforms.onLoaded = [this] { repaint(); };
    timeline.onMoved = [this] { repaint(); if (onMoved) onMoved(); };
}

//==============================================================================
void AudioCanvas::clipChanged()
{
    const auto* c = AudioState::selectedClip (workspace());
    const int number = c != nullptr ? c->number : 0;
    if (number != state.clip) needsFit = true;
    state.read (number, timeline.current() != nullptr ? keep : AudioState::Keep::sound);       // moved from elsewhere, it is still what is looked at
    if (std::exchange (needsFit, false) && ! state.file.empty() && getWidth() > 0) zoomToPart();
    else if (state.file.empty()) needsFit = true;
    updateLimits();
    repaint();
    if (onMoved) onMoved();
}

void AudioCanvas::resized()
{
    if (needsFit && ! state.file.empty() && getWidth() > 0) { needsFit = false; zoomToPart(); }
    updateLimits();
}

void AudioCanvas::updateLimits()
{
    if (state.file.empty() || getWidth() <= 0) return;
    auto& view = timeline.view;
    const double end = state.placeOf (state.total);
    view.finest = AudioState::finest;
    view.coarsest = std::max (AudioState::finest, end * 1.1 / getWidth());
    view.end = ViewMotion::End { end, 60.0, (double) getWidth() };
}

void AudioCanvas::fitTo (double from, double to, bool isGlide)
{
    if (state.file.empty() || getWidth() <= 0) return;
    updateLimits();
    constexpr double margin = 24.0;                             // pixels on both sides
    const double scale = std::clamp ((to - from) / std::max (1.0, getWidth() - 2 * margin), timeline.view.finest, timeline.view.coarsest);
    const TimeAxis axis { scale, std::max (0.0, from - margin * scale) };
    if (isGlide) return timeline.travel (axis, 0.0);
    timeline.view.set (axis.origin, axis.ticksPerPixel, 0.0);
    if (onMoved) onMoved();
}

void AudioCanvas::showWhole()       { fitTo (state.placeOf (0), state.placeOf (state.total), true); }

void AudioCanvas::zoomToPart()
{
    const auto [from, to] = state.part();
    fitTo (state.placeOf (from), state.placeOf (to), isShowing());
}

//==============================================================================
/** Where in the file the song is, which a loop goes over again and again. */
std::optional<double> AudioCanvas::placeOfPlayhead() const
{
    const auto* c = state.item();
    const auto now = workspace().transport.position();
    if (c == nullptr || ! c->audio || state.file.empty() || now < c->start || now >= c->end()) return {};
    const auto& lines = c->audio->lines;
    const auto after = std::upper_bound (lines.begin(), lines.end(), now, [] (Ticks t, auto& line) { return t < line.at; });
    if (after == lines.begin()) return {};
    const auto& line = *std::prev (after);
    return state.placeOf (line.seconds + line.perTick * (double) (now - line.at));
}

void AudioCanvas::frame (double seconds)
{
    if (state.listen()) { repaint(); if (onAnalyzed) onAnalyzed(); }

    const auto xOf = [this] { const auto at = placeOfPlayhead(); return at ? std::optional ((*at - state.axis.origin) / state.axis.ticksPerPixel) : std::nullopt; };
    timeline.follow (xOf(), workspace().transport.isPlaying());
    timeline.frame (seconds);

    const auto x = xOf();
    const int now = x ? juce::roundToInt (*x) : -1;
    if (now == playheadX) return;
    repaint (playheadX - 1, 0, 4, getHeight());
    playheadX = now;
    repaint (playheadX - 1, 0, 4, getHeight());
    if (onPlayhead) onPlayhead (now);
}

//==============================================================================
int AudioCanvas::yOfGain (double decibels) const
{
    // Most of the height is for turning down, and 0 dB is clear of the middle, where the waveform is.
    constexpr double unity = 0.8;
    const auto area = waveArea().reduced (0, 16);
    const double level = juce::jlimit (lowestGain, highestGain, decibels);
    return area.getBottom() - juce::roundToInt ((level < 0 ? unity * (1.0 - level / lowestGain) : unity + (1.0 - unity) * level / highestGain) * area.getHeight());
}

double AudioCanvas::silentPlace (bool isOut) const
{
    const auto* c = state.item();
    return (double) ((isOut ? c->end() : c->start) - state.base);
}

double AudioCanvas::fadePlace (bool isOut) const
{
    const auto* c = state.item();
    return (double) ((isOut ? c->end() - c->audio->fadeOut : c->start + c->audio->fadeIn) - state.base);
}

juce::Point<float> AudioCanvas::curveHandle (bool isOut) const
{
    const double silent = (silentPlace (isOut) - state.axis.origin) / state.axis.ticksPerPixel, full = (fadePlace (isOut) - state.axis.origin) / state.axis.ticksPerPixel;
    const float gain = te::AudioFadeCurve::alphaToGainForType (isOut ? state.fadeOutCurve : state.fadeInCurve, 0.5f);
    const auto area = waveArea().toFloat();
    return { (float) (silent + full) / 2.0f, area.getBottom() - 2.0f - gain * (area.getHeight() - 4.0f) };
}

AudioCanvas::Hit AudioCanvas::hitTest (juce::Point<int> p) const
{
    if (state.file.empty()) return {};
    const auto nearest = [&] (const auto& list, auto&& secondsOf, int reach) -> std::optional<double>
    {
        std::optional<double> best;
        double least = reach + 0.5;
        for (auto& entry : list)
            if (const double away = std::abs (state.xOf (secondsOf (entry)) - p.x); away < least) { least = away; best = secondsOf (entry); }
        return best;
    };

    if (p.y < stripHeight)
    {
        if (state.reading.reversed) return { Zone::strip };
        if (const auto pin = nearest (state.reading.markers, [] (auto& m) { return m.seconds; }, reachOfPin)) return { Zone::pin, *pin };
        if (const auto attack = nearest (state.attacks(), [] (double a) { return a; }, reachOfAttack))        return { Zone::attack, *attack };
        return { Zone::strip };
    }

    const auto [from, to] = state.part();
    const auto area = waveArea();

    for (const bool isOut : { false, true })
    {
        if (isOut && ! showsFadeOut()) continue;
        const double silent = (silentPlace (isOut) - state.axis.origin) / state.axis.ticksPerPixel, full = (fadePlace (isOut) - state.axis.origin) / state.axis.ticksPerPixel;
        if (p.y < area.getY() + 7 + reachOfHandle && std::abs (full - p.x) <= reachOfHandle) return { isOut ? Zone::fadeOut : Zone::fadeIn };
        if (std::abs (full - silent) >= shortestFade && curveHandle (isOut).getDistanceFrom (p.toFloat()) <= (float) reachOfHandle) return { isOut ? Zone::fadeOutCurve : Zone::fadeInCurve };
    }

    const double left = state.xOf (from), right = state.xOf (to);
    if (std::abs (right - p.x) <= reachOfEdge && std::abs (right - p.x) <= std::abs (left - p.x)) return { Zone::end };
    if (std::abs (left - p.x) <= reachOfEdge) return { Zone::start };
    if (p.x > left && p.x < right && std::abs (p.y - yOfGain (juce::Decibels::gainToDecibels ((double) state.item()->audio->gain, -60.0))) <= reachOfGain) return { Zone::gain };
    return { Zone::wave };
}

//==============================================================================
void AudioCanvas::mouseDown (const juce::MouseEvent& e)
{
    if (timeline.current() != nullptr || state.file.empty()) return;
    if (e.mods.isPopupMenu()) return showMenu (e, hitTest (e.getPosition()));
    timeline.press (beginDrag (e), e);
    if (const auto* held = timeline.current()) setMouseCursor (held->cursor());
}

std::unique_ptr<CanvasDrag> AudioCanvas::beginDrag (const juce::MouseEvent& e)
{
    if (e.mods.isMiddleButtonDown()) return timeline.makePanDrag (e);
    const auto hit = hitTest (e.getPosition());

    if (hit.zone == Zone::pin || hit.zone == Zone::attack)                      return makePinDrag (*this, hit.seconds, e);
    if (workspace().tool() == Tool::slice && e.y >= stripHeight)                return makeCutDrag (*this);
    if (hit.zone == Zone::start || hit.zone == Zone::end)                       return makeEdgeDrag (*this, hit.zone == Zone::end, e);
    if (hit.zone == Zone::fadeIn || hit.zone == Zone::fadeOut)                  return makeClipFadeDrag (*this, hit.zone == Zone::fadeOut, e);
    if (hit.zone == Zone::fadeInCurve || hit.zone == Zone::fadeOutCurve)        return makeFadeCurveDrag (*this, hit.zone == Zone::fadeOutCurve);
    if (hit.zone == Zone::gain)                                                 return makeClipGainDrag (*this);
    return makeLookDrag (*this, e);
}

void AudioCanvas::mouseUp (const juce::MouseEvent& e)
{
    timeline.release (e);
    mouseMove (e);
}

bool AudioCanvas::cancelDrag()
{
    if (! timeline.cancel()) return false;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    return true;
}

bool AudioCanvas::keyPressed (const juce::KeyPress& key)      { return key == juce::KeyPress::escapeKey && cancelDrag(); }

void AudioCanvas::setHovered (const Hit& hit)
{
    if (hit.zone == hovered.zone && hit.seconds == hovered.seconds) return;
    hovered = hit;
    repaint();
}

void AudioCanvas::mouseMove (const juce::MouseEvent& e)
{
    const auto hit = hitTest (e.getPosition());
    setHovered (hit);
    const bool isCutting = workspace().tool() == Tool::slice && e.y >= stripHeight;
    setMouseCursor (isCutting ? juce::MouseCursor::IBeamCursor
                    : hit.zone == Zone::gain || hit.zone == Zone::fadeInCurve || hit.zone == Zone::fadeOutCurve ? juce::MouseCursor::UpDownResizeCursor
                    : hit.zone == Zone::wave || hit.zone == Zone::strip || hit.zone == Zone::none ? juce::MouseCursor::NormalCursor
                                                                                                  : juce::MouseCursor::LeftRightResizeCursor);
}

/** In the strip, a pin comes or goes. */
void AudioCanvas::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto hit = hitTest (e.getPosition());
    if (hit.zone == Zone::pin) workspace().perform<commands::AudioUnpin> ({ { state.clip }, hit.seconds }, "Remove pin");
    else if (hit.zone == Zone::attack || hit.zone == Zone::strip) addPin (hit.zone == Zone::attack ? hit.seconds : state.secondsAtX (e.position.x));
}

void AudioCanvas::addPin (double seconds)
{
    const double at = juce::jlimit (0.0, state.total, seconds);
    workspace().perform<commands::AudioPin> ({ { state.clip }, at, state.counted().beats().numberAt (at), true }, "Add pin");
}

//==============================================================================
void AudioCanvas::showMenu (const juce::MouseEvent& e, const Hit& hit)
{
    juce::PopupMenu menu;
    const bool canPin = ! state.reading.reversed;
    const auto cut = songTime (state, (double) cutPlace (state, e.position.x, e.mods));

    if (hit.zone == Zone::pin)
        menu.addItem ("Remove this pin", [this, at = hit.seconds] { workspace().perform<commands::AudioUnpin> ({ { state.clip }, at }, "Remove pin"); });
    else
        menu.addItem ("Pin this place to its beat", canPin, false, [this, at = state.attackNear (state.secondsAtX (e.position.x), 8.0).value_or (state.secondsAtX (e.position.x))] { addPin (at); });

    menu.addItem ("Remove all pins", canPin && ! state.reading.markers.empty(), false, [this] { workspace().perform<commands::AudioUnpin> ({ { state.clip }, {} }, "Remove all pins"); });
    menu.addItem ("Cut here", [this, cut] { workspace().perform<commands::ClipSplit> ({ { state.clip }, workspace().session.project().toPosition (cut) }, "Cut clip"); });
    menu.addSeparator();

    for (const bool isOut : { false, true })
    {
        juce::PopupMenu curves;
        addCurves (curves, isOut);
        menu.addSubMenu (isOut ? "Fade out" : "Fade in", curves);
    }

    menu.addSeparator();
    if (extendMenu) extendMenu (menu);
    menu.showMenuAsync (menuAtPointer().withMinimumWidth (190).withStandardItemHeight (24));
}

void AudioCanvas::addCurves (juce::PopupMenu& menu, bool isOut)
{
    constexpr std::array<std::pair<const char*, const char*>, 4> curves { { { "Straight", "linear" }, { "Round", "round" }, { "Hollow", "hollow" }, { "Smooth", "smooth" } } };
    for (int i = 0; auto& [name, value] : curves)
        menu.addItem (name, true, (int) (isOut ? state.fadeOutCurve : state.fadeInCurve) == ++i,
                      [this, isOut, value = value] { workspace().setProperty (ref(), isOut ? "fadeOutCurve" : "fadeInCurve", value); });
}

Hint AudioCanvas::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (const auto* drag = timeline.current()) return { drag->describe(), { { "Alt", "Ignore grid" }, { "Esc", "Cancel" } } };
    if (state.file.empty()) return { "Audio file", {} };

    const double seconds = state.secondsAtX (p.x), place = state.axis.origin + p.x * state.axis.ticksPerPixel;
    const auto where = (place + (double) state.base >= 0 ? "Bar " + barText (workspace().scene, songTime (state, place)) + ", " : juce::String()) + juce::String (juce::jlimit (0.0, state.total, seconds), 2) + " s in the file";
    const auto zone = hitTest (p).zone;

    if (zone == Zone::pin)      return { "Pin at " + juce::String (hitTest (p).seconds, 2) + " s", { { "Drag", "Move this beat" }, { "Shift drag", "To another attack" }, { "Double click", "Remove" } } };
    if (zone == Zone::attack)   return { "Attack at " + juce::String (hitTest (p).seconds, 2) + " s", { { "Drag", "Move onto a beat" }, { "Double click", "Pin" } } };
    if (zone == Zone::strip)    return { state.reading.reversed ? "Turn Reverse off to move beats" : "Beats of the file", { { "Double click", "Add pin" }, { "Drag a mark", "Move onto a beat" } } };
    if (workspace().tool() == Tool::slice) return { where, { { "Click", "Cut" }, { "Alt", "Ignore grid" } } };
    if (zone == Zone::start)    return { state.reading.loops ? "Start of the loop" : "Start of the clip", { { "Drag", "Set start" }, { "Alt drag", "Ignore grid" } } };
    if (zone == Zone::end)      return { state.reading.loops ? "End of the loop" : "End of the clip", { { "Drag", "Set end" }, { "Alt drag", "Ignore grid" } } };
    if (zone == Zone::fadeIn)   return { "Fade in", { { "Drag", "Set length" } } };
    if (zone == Zone::fadeOut)  return { "Fade out", { { "Drag", "Set length" } } };
    if (zone == Zone::gain)     return { "Gain", { { "Drag", "Louder or quieter" }, { "Shift drag", "Fine" } } };
    if (zone == Zone::fadeInCurve || zone == Zone::fadeOutCurve) return { "Curve of the fade", { { "Drag up", "Louder on the way" }, { "Drag down", "Quieter" } } };
    return { where, { { "Click", "Play from here" }, { "Drag", "Scroll" }, { "Ctrl wheel", "Zoom" }, { "Right click", "Menu" } } };
}
}
