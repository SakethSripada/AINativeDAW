#include "KitView.h"
#include "engine/Transport.h"
#include "model/MusicalKey.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
namespace kit = dsp::kit;

namespace
{
/** In the order of a drummer's hands: kicks and snares below, cymbals and percussion above. */
constexpr int places[] { 15, 16, 17, 18, 19, 9, 10, 11, 12, 13, 4, 6, 7, 8, 14, 0, 1, 2, 3, 5 };

juce::String nameOf (int pad)       { return juce::String (kit::pads[pad].name.data(), kit::pads[pad].name.size()); }
}

KitPads::KitPads (ShownDevice& d) : device (d)      { setOpaque (true); }

juce::Rectangle<int> KitPads::areaOf (int pad) const
{
    const int place = (int) (std::find (std::begin (places), std::end (places), pad) - std::begin (places)), column = place % columns, row = place / columns;
    const auto at = [] (int size, int count, int i) { return i * (size + gap) / count; };
    const int left = at (getWidth(), columns, column), top = at (getHeight(), rows, row);
    return { left, top, at (getWidth(), columns, column + 1) - gap - left, at (getHeight(), rows, row + 1) - gap - top };
}

int KitPads::padAt (juce::Point<int> p) const
{
    for (int i = 0; i < (int) kit::numPads; ++i) if (areaOf (i).contains (p)) return i;
    return -1;
}

void KitPads::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);

    for (int i = 0; i < (int) kit::numPads; ++i)
    {
        const bool isShown = i == shown;
        const auto area = areaOf (i);
        drawRaised (g, area.toFloat(), isShown ? shade::of (device.color()) : shade::face, size::radiusControl);
        g.setColour (isShown ? color::ink : color::text);
        drawText (g, nameOf (i), TextStyle::small, area.reduced (3, 0), juce::Justification::centred);
    }
}

void KitPads::mouseDown (const juce::MouseEvent& e)
{
    const int pad = padAt (e.getPosition());
    if (pad < 0) return;

    if (const int track = device.workspace.scene.channelOf (device.number); track > 0)
    {
        const auto area = areaOf (pad);
        device.workspace.transport.audition (track, kit::pads[pad].key, juce::jlimit (30, 127, 127 - (e.y - area.getY()) * 97 / area.getHeight()), Transport::Audition::held);
        isPlaying = true;
    }

    if (std::exchange (shown, pad) == pad) return;
    repaint();
    if (onChoose != nullptr) onChoose (pad);
}

void KitPads::release()
{
    if (std::exchange (isPlaying, false)) device.workspace.transport.endAudition();
}

Hint KitPads::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (const int pad = padAt (p); pad >= 0) return { nameOf (pad) + ", " + pitchName (kit::pads[pad].key), { { "Click", "Play and edit" } } };
    return {};
}

//==============================================================================
PadPage::PadPage (ShownDevice& d, std::size_t pad) : PrefixedPage (d, std::string (kit::pads[pad].id) + "."), hit (d, pad)
{
    addAndMakeVisible (hit);
    addChoice (id ("model"));
    addChoice (id ("choke"), "Choke");
    for (auto [name, label] : { std::pair { "length", "Length" }, std::pair { "snap", "Snap" }, std::pair { "body", "Body" }, std::pair { "noise", "Noise" }, std::pair { "brightness", "Bright" },
                                std::pair { "transpose", "Transpose" }, std::pair { "drive", "Drive" }, std::pair { "pan", "Pan" }, std::pair { "level", "Level" } }) addKnob (name, label);
}

void PadPage::Hit::copySettings (dsp::DrumDevice& copy) const
{
    using D = dsp::drum::Parameter;
    constexpr std::array<D, kit::choke> own { D::model, D::transpose, D::length, D::snap, D::body, D::noise, D::brightness, D::drive, D::pan, D::level };
    for (std::size_t i = 0; i < own.size(); ++i) copy.setParameter (own[i], device.value ((int) kit::of (pad, (kit::PadParameter) i)));
    copy.setParameter (D::tune, device.value ((int) kit::tune));
    copy.setParameter (D::width, device.value ((int) kit::width));
}

void PadPage::refresh()
{
    ControlGroup::refresh();
    hit.refresh();
}

void PadPage::resized()
{
    auto area = getLocalBounds();
    auto top = area.removeFromTop (size::controlHeight);
    place (id ("model"), top.removeFromLeft (120));
    place (id ("choke"), top.removeFromRight (110));
    area.removeFromTop (6);
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "transpose", "drive", "pan", "level" });
    area.removeFromBottom (4);
    placeRow (area.removeFromBottom (ParameterKnob::cellHeight), { "length", "snap", "body", "noise", "brightness" });
    area.removeFromBottom (6);
    hit.setBounds (area);
}

//==============================================================================
KitView::KitView (std::unique_ptr<ShownDevice> d) : DeviceView (std::move (d))
{
    addAndMakeVisible (keys);
    addKnobs ({ { "velocity", "Velocity" }, { "variation", "Variation" }, { "width", "Width" }, { "tune", "Tune" }, { "level", "Level" } });

    for (std::size_t i = 0; i < kit::numPads; ++i)
    {
        pages.push_back (std::make_unique<PadPage> (device, i));
        addChildComponent (*pages.back());
    }

    pages.front()->setVisible (true);
    keys.onChoose = [this] (int pad)
    {
        for (int i = 0; i < (int) pages.size(); ++i) pages[(std::size_t) i]->setVisible (i == pad);
        pages[(std::size_t) pad]->refresh();
    };
}

void KitView::refresh()
{
    DeviceView::refresh();
    for (auto& p : pages) if (p->isVisible()) p->refresh();
}

void KitView::resized()
{
    auto area = getLocalBounds().reduced (margin);
    auto left = area.removeFromLeft (400);
    area.removeFromLeft (columnGap);
    placeKnobs (left.removeFromBottom (ParameterKnob::cellHeight), { "velocity", "variation", "width", "tune", "level" });
    left.removeFromBottom (6);
    keys.setBounds (left);
    for (auto& p : pages) p->setBounds (area);
}
}
