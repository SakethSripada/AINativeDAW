#include "NotesDisplay.h"
#include "commands/NoteRun.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
using Type = dsp::NoteEvent::Type;

std::vector<NoteOut> playThrough (const ShownDevice& device, const std::vector<commands::PlayedNote>& notes, double beats, double tempo)
{
    std::vector<NoteOut> result;
    auto* plugin = device.builtIn();
    if (plugin == nullptr || plugin->processor() == nullptr) return result;

    const dsp::Setup setup { 48000, 1024, true };
    dsp::Transport transport { .beatsPerMinute = tempo, .isPlaying = true };
    devices::setKey (transport, plugin->edit);
    const double samplesPerBeat = setup.sampleRate * 60 / transport.beatsPerMinute;
    std::vector<dsp::NoteEvent> events;
    std::int32_t id = 0;

    for (auto& n : notes)
    {
        events.push_back ({ .type = Type::on, .sampleOffset = (int) (n.start * samplesPerBeat), .noteId = ++id, .pitch = n.pitch, .velocity = n.velocity });
        events.push_back ({ .type = Type::off, .sampleOffset = (int) ((n.start + n.length) * samplesPerBeat), .noteId = id, .pitch = n.pitch });
    }

    std::stable_sort (events.begin(), events.end(), [] (auto& a, auto& b) { return a.sampleOffset != b.sampleOffset ? a.sampleOffset < b.sampleOffset : a.type > b.type; });
    const auto copy = commands::copyForNotes (*plugin, setup, true);
    if (! device.isOn (devices::bypassId)) events = commands::runNoteEffects (std::array { copy.get() }, events, setup, transport, (int) (beats * samplesPerBeat));

    std::map<std::int32_t, std::size_t> open;
    const auto beatOf = [&] (const dsp::NoteEvent& e) { return (float) (e.sampleOffset / samplesPerBeat); };

    for (auto& e : events)
    {
        if (e.type == Type::on)
        {
            open[e.noteId] = result.size();
            result.push_back ({ beatOf (e), (float) beats, e.pitch, e.velocity });
        }
        else if (const auto found = open.find (e.noteId); e.type == Type::off && found != open.end())
        {
            result[found->second].end = beatOf (e);
            open.erase (found);
        }
    }

    return result;
}

NotesDisplay::NotesDisplay (ShownDevice& d, std::vector<commands::PlayedNote> notes, double length)
    : DeviceDisplay (d), example (std::move (notes)), beats (length) {}

/** Where the song is now. */
double NotesDisplay::tempo() const      { return device.workspace.scene.tempoAt (device.workspace.transport.position()); }

void NotesDisplay::refresh()
{
    DeviceDisplay::refresh();
    auto* plugin = device.builtIn();
    if (plugin == nullptr || plugin->processor() == nullptr) return;

    auto now = device.workspace.scene.key() + " " + juce::String (tempo());
    if (! plugin->processor()->data().empty()) now += " " + toJuce (plugin->dataText (0));
    if (std::exchange (context, now) == now) return;
    valuesChanged();
    repaint();
}

void NotesDisplay::valuesChanged()       { result = playThrough (device, example, beats, tempo()); }

void NotesDisplay::draw (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat().reduced (1.0f, 6.0f);
    float low = 200, high = -100;
    for (auto& n : example) { low = std::min (low, n.pitch); high = std::max (high, n.pitch); }
    for (auto& n : result)  { low = std::min (low, n.pitch); high = std::max (high, n.pitch); }

    // At least an octave, so that a few notes aren't as thick as bars.
    const float missing = std::max (0.0f, 12.0f - (high - low));
    low -= std::floor (missing / 2);
    high += std::ceil (missing / 2);
    const float row = area.getHeight() / (high - low + 1);

    const PixelGrid grid (g);
    for (int i = 1; i < (int) (beats * 4); ++i)
    {
        g.setColour (i % 4 == 0 ? color::line : color::lineBar);
        g.fillRect (grid.down (area.getX() + area.getWidth() * (float) i / (float) (beats * 4), area.getY() - 6.0f, area.getHeight() + 12.0f));
    }

    const auto boxOf = [&] (float start, float end, float pitch)
    {
        const float x = area.getX() + area.getWidth() * start / (float) beats, height = std::min (row, 12.0f);
        const float right = area.getX() + area.getWidth() * std::min (end, (float) beats) / (float) beats;
        return juce::Rectangle<float> (x, area.getY() + (high - pitch + 0.5f) * row - height / 2, std::max (3.0f, right - x - 1.0f), std::max (4.0f, height - 1.0f));
    };

    for (auto& n : example)
        fillRounded (g, boxOf ((float) n.start, (float) (n.start + n.length), n.pitch).expanded (0.0f, 2.0f), color::text.withAlpha (0.10f), size::radiusNote);

    for (auto& n : result)
        drawNote (g, boxOf (n.start, n.end, n.pitch), device.color().interpolatedWith (color::well, 0.65f * (1.0f - juce::jlimit (0.0f, 1.0f, n.velocity))));
}
}
