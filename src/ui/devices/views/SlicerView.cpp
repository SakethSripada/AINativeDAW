#include "SlicerView.h"
#include "dsp/devices/slicer/SlicerParameters.h"
#include "model/MusicalKey.h"

namespace daw::ui
{
using dsp::SliceMode;

namespace
{
/** Finds the hits in samples, which takes too long for the message thread. The thread ends
    before JUCE does; a detached one could still be starting when the program quits. */
struct Analyser final : private juce::DeletedAtShutdown
{
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Slices").withNumberOfThreads (1) };

    ~Analyser() override                                { clearSingletonInstance(); }
    JUCE_DECLARE_SINGLETON_INLINE (Analyser, false)
};
}

void SlicerWave::sampleChanged()
{
    if (source != nullptr && source->audio == sample) return;
    source = nullptr;
    slices = {};
    if (sample == nullptr) return;

    Analyser::getInstance()->pool.addJob ([audio = sample, view = juce::Component::SafePointer<SlicerWave> (this)]
    {
        std::shared_ptr<const dsp::SliceSource> analysed = dsp::SliceSource::analyse (audio);
        juce::MessageManager::callAsync ([analysed, view]
        {
            if (view == nullptr || view->sample != analysed->audio) return;
            view->source = analysed;
            view->valuesChanged();
            view->repaint();
        });
    });
}

void SlicerWave::valuesChanged()
{
    findAgain();
}

void SlicerWave::findAgain()
{
    if (source == nullptr) return;
    std::vector<float> values;
    device.read (values);
    slices = dsp::findSlices (*source, dsp::slicer::sliceSettings (values), edits);
}

void SlicerWave::refresh()
{
    if (const auto* builtIn = device.builtIn(); builtIn != nullptr && ! moving)
        if (const auto text = builtIn->dataText (0); std::exchange (editText, text) != text)
        {
            std::string error;
            const auto parsed = dsp::SliceEdits::parse (text, error);
            edits = parsed != nullptr ? *parsed : dsp::SliceEdits();
            findAgain();
            repaint();
        }

    SampleView::refresh();
}

//==============================================================================
double SlicerWave::secondsAt (float x) const        { return percentAt (x) * 0.01 * (double) sample->numFrames() / sample->sampleRate(); }
float SlicerWave::xOfSeconds (double s) const       { return xOf (100.0 * s * sample->sampleRate() / (double) sample->numFrames()); }

std::optional<double> SlicerWave::cutAt (float x) const
{
    std::optional<double> nearest;
    float distance = 6.0f;

    // The first slice starts where the sound does, so there is nothing to move or take out.
    for (std::size_t i = 1; i < slices.size(); ++i)
        if (const double seconds = (double) slices[i].start / sample->sampleRate(); std::abs (xOfSeconds (seconds) - x) < distance)
        {
            distance = std::abs (xOfSeconds (seconds) - x);
            nearest = seconds;
        }

    return nearest;
}

std::optional<std::pair<double, double>> SlicerWave::sliceAt (float x) const
{
    if (sample == nullptr) return {};
    const auto frame = (std::int64_t) (secondsAt (x) * sample->sampleRate());
    for (auto& s : slices) if (frame >= s.start && frame < s.end) return std::pair { (double) s.start / sample->sampleRate(), (double) s.end / sample->sampleRate() };
    return {};
}

void SlicerWave::store (const dsp::SliceEdits& e)   { device.setProperty ("slices", toJuce (e.toString())); }

void SlicerWave::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (sample != nullptr && cutAt (e.position.x) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void SlicerWave::mouseDown (const juce::MouseEvent& e)
{
    if (sample == nullptr) return SampleView::mouseDown (e);
    if (e.mods.isPopupMenu()) return showMenu (e.position.x);
    if (const auto cut = cutAt (e.position.x); cut && e.getNumberOfClicks() == 1) moving = Moving { *cut, *cut };
}

void SlicerWave::mouseDrag (const juce::MouseEvent& e)
{
    if (! moving || ! e.mouseWasDraggedSinceMouseDown()) return;
    const float moved = (e.position.x - e.mouseDownPosition.x) * (e.mods.isShiftDown() ? 0.1f : 1.0f);
    moving->to = secondsAt (juce::jlimit (0.0f, (float) getWidth() - 1.0f, xOfSeconds (moving->from) + moved));
    repaint();
}

void SlicerWave::mouseUp (const juce::MouseEvent&)
{
    const auto done = std::exchange (moving, std::nullopt);
    if (! done || std::abs (done->to - done->from) <= dsp::SliceEdits::sameSeconds) return;
    auto changed = edits;
    changed.remove (done->from);
    changed.add (done->to);
    store (changed);
    repaint();
}

void SlicerWave::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (source == nullptr) return;
    moving.reset();
    auto changed = edits;
    if (const auto cut = cutAt (e.position.x)) changed.remove (*cut);
    else                                       changed.add (secondsAt (e.position.x));
    store (changed);
}

void SlicerWave::showMenu (float x)
{
    const auto slice = sliceAt (x);
    if (! slice) return;
    const auto tweak = edits.tweakIn (slice->first, slice->second);
    const auto change = [this, slice, tweak] (auto&& edit)
    {
        return [this, slice, tweak, edit]
        {
            auto wanted = tweak;
            edit (wanted);
            auto changed = edits;
            changed.setTweak (slice->first, slice->second, wanted);
            store (changed);
        };
    };

    using Tweak = dsp::SliceEdits::Tweak;
    juce::PopupMenu menu, pitch, level;
    for (int semitones : { 12, 7, 5, 2, 1, 0, -1, -2, -5, -7, -12 })
        pitch.addItem (semitones > 0 ? "+" + juce::String (semitones) : juce::String (semitones), true, juce::roundToInt (tweak.semitones) == semitones, change ([semitones] (Tweak& t) { t.semitones = (float) semitones; }));
    for (int decibels : { 6, 3, 0, -3, -6, -12, -24 })
        level.addItem (juce::String (decibels) + " dB", true, juce::roundToInt (tweak.decibels) == decibels, change ([decibels] (Tweak& t) { t.decibels = (float) decibels; }));

    menu.addItem ("Reverse", true, tweak.reverse, change ([] (Tweak& t) { t.reverse = ! t.reverse; }));
    menu.addSubMenu ("Pitch", pitch);
    menu.addSubMenu ("Level", level);
    menu.addItem ("Reset this slice", ! tweak.isPlain(), false, change ([] (Tweak& t) { t = Tweak { t.seconds }; }));
    menu.addSeparator();

    if (const auto cut = cutAt (x)) menu.addItem ("Remove cut", [this, cut] { auto changed = edits; changed.remove (*cut); store (changed); });
    else                            menu.addItem ("Cut here", [this, at = secondsAt (x)] { auto changed = edits; changed.add (at); store (changed); });
    menu.addItem ("Reset all slices", ! editText.empty(), false, [this] { store ({}); });
    menu.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this).withMousePosition().withMinimumWidth (150).withStandardItemHeight (24));
}

Hint SlicerWave::hintAt (juce::Point<int> p, juce::ModifierKeys keys)
{
    if (sample == nullptr) return SampleView::hintAt (p, keys);
    if (cutAt ((float) p.x)) return { "Cut", { { "Drag", "Move" }, { "Double-click", "Remove" }, { "Right-click", "More" } } };
    return { "Slice", { { "Double-click", "Cut here" }, { "Right-click", "Reverse, pitch, level" } } };
}

void SlicerWave::drawSample (juce::Graphics& g, const SampleOutline& wave)
{
    const auto area = getLocalBounds().toFloat().withTrimmedTop (16.0f).withTrimmedBottom (4.0f);
    const double frames = (double) sample->numFrames();
    const auto at = [&] (std::int64_t frame) { return (int) ((double) frame / frames * getWidth()); };

    if (slices.size() == 0)
    {
        g.setColour (colour::thumb);
        wave.draw (g, area, 0, getWidth());
        return;
    }

    g.setColour (colour::thumb);
    wave.draw (g, area, 0, at (slices[0].start));

    const int first = juce::roundToInt (value ("baseNote"));
    int lastLabel = -100;

    for (std::size_t i = 0; i < slices.size(); ++i)
    {
        const int from = at (slices[i].start), to = at (slices[i].end);
        g.setColour (i % 2 == 0 ? device.colour() : device.colour().withMultipliedBrightness (0.75f));
        wave.draw (g, area, from, to);
        g.setColour (colour::outlineHover);
        g.fillRect (from, 0, 1, getHeight());

        // A bar at the foot marks slices that somebody changed.
        if (const double rate = sample->sampleRate(); ! edits.tweakIn ((double) slices[i].start / rate, (double) slices[i].end / rate).isPlain())
        {
            g.setColour (colour::on);
            g.fillRect (from + 1, getHeight() - 4, to - from - 1, 2);
        }

        if (from - lastLabel < 26) continue;
        lastLabel = from;
        g.setColour (colour::text2);
        drawText (g, pitchName (juce::jmin (127, first + (int) i)), TextStyle::small, { from + 3, 1, 26, 14 });
    }

    if (moving)
    {
        g.setColour (colour::select);
        g.fillRect (xOfSeconds (moving->to) - 0.5f, 0.0f, 2.0f, (float) getHeight());
    }
}

//==============================================================================
SlicerView::SlicerView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (bar);
    addAndMakeVisible (waveform);
    addChoice ("sliceMode", "Slice by");
    addChoice ("grid");
    addSlider ("parts", "Parts");
    addSlider ("sensitivity", "Sensitivity");
    addSlider ("minLength", "Shortest");
    addChoice ("playMode", "Play");
    addChoice ("followTempo", "Tempo");
    addChoice ("filterType", "Filter");
    addSwitch ("choke", "Choke");
    addSwitch ("reverse", "Reverse");
    addKnobs ({ { "baseNote", "First note" }, { "pitch", "Pitch" }, { "tune", "Tune" }, { "fadeIn", "Fade in" }, { "fadeOut", "Fade out" }, { "velocity", "Velocity" }, { "voices", "Notes" },
                { "cutoff", "Cutoff" }, { "resonance", "Reso" }, { "pan", "Pan" }, { "level", "Level" } });
}

void SlicerView::refresh()
{
    DeviceView::refresh();
    bar.refresh();
    waveform.refresh();

    const auto mode = (SliceMode) device.choice ("sliceMode");
    control ("grid").setVisible (mode == SliceMode::grid);
    control ("parts").setVisible (mode == SliceMode::equal);
    for (auto* id : { "sensitivity", "minLength" }) control (id).setVisible (mode == SliceMode::transients);
    for (auto* id : { "cutoff", "resonance" }) setUsed (id, device.choice ("filterType") != 0);
    setUsed ("voices", ! device.isOn ("choke"));
}

void SlicerView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    bar.setBounds (area.removeFromTop (size::controlHeight));
    area.removeFromTop (6);
    placeKnobs (area.removeFromBottom (ParameterKnob::cellHeight), { "baseNote", "pitch", "tune", "fadeIn", "fadeOut", "velocity", "voices", "cutoff", "resonance", "pan", "level" });
    area.removeFromBottom (8);

    auto choices = area.removeFromBottom (size::controlHeight);
    area.removeFromBottom (6);
    waveform.setBounds (area);

    place ("sliceMode", choices.removeFromLeft (152));
    choices.removeFromLeft (size::gap);
    auto how = choices.removeFromLeft (226).withSizeKeepingCentre (226, ParameterSlider::height);
    place ("grid", how.withSizeKeepingCentre (how.getWidth(), size::controlHeight).withWidth (90));
    place ("parts", how.withWidth (150));
    place ("sensitivity", how.withWidth (111));
    place ("minLength", how.withTrimmedLeft (115));
    choices.removeFromLeft (10);
    place ("playMode", choices.removeFromLeft (112));
    choices.removeFromLeft (10);
    place ("followTempo", choices.removeFromLeft (122));
    choices.removeFromLeft (10);
    place ("reverse", choices.removeFromRight (62));
    choices.removeFromRight (size::gap);
    place ("choke", choices.removeFromRight (54));
    choices.removeFromRight (10);
    place ("filterType", choices);
}
}
