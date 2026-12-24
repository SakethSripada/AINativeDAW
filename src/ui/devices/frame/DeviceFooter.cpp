#include "DeviceFooter.h"

namespace daw::ui
{
namespace
{
constexpr int sliderWidth = 104, meterWidth = 96;

bool has (const ShownDevice& d, std::string_view id)
{
    for (int i = 0; i < d.numParameters(); ++i) if (d.info (i).id == id) return true;
    return false;
}
}

std::vector<std::string_view> DeviceFooter::settingsOf (const ShownDevice& d)
{
    std::vector<std::string_view> ids;
    if (has (d, "width") && has (d, "mix") && ! has (d, "distance")) ids.push_back ("width");      // elsewhere it is the width of something else, such as a pair of microphones
    if (has (d, "output")) ids.push_back ("output");
    if (has (d, "level"))  ids.push_back ("level");
    if (has (d, "mix"))    ids.push_back ("mix");
    return ids;
}

DeviceFooter::DeviceFooter (ShownDevice& d) : ControlGroup (d)
{
    setInterceptsMouseClicks (false, true);
    addAndMakeVisible (pages);
    pages.onChange = [this] (int page) { if (onPage) onPage (page == 0 ? Page::simple : Page::full); };

    for (auto id : settingsOf (d))
    {
        shown.emplace_back (id);
        addSlider (id, std::string (d.info (d.indexOf (id)).name).c_str());
    }

    if (auto* device = d.builtIn(); device != nullptr && device->processor() != nullptr)
        for (std::size_t i = 0; i < device->processor()->meters().size(); ++i)
            if (device->processor()->meters()[i].id == "outputLevel") meter = (int) i;
}

void DeviceFooter::setPage (Page p)         { pages.setSelected (p == Page::full ? 1 : 0); repaint(); }
void DeviceFooter::setHasMore (bool m)      { if (std::exchange (more, m) != m) repaint(); }

void DeviceFooter::refresh()
{
    ControlGroup::refresh();
    if (meter < 0) return;
    level.update (device.workspace.transport.isPlaying() ? device.meter ((std::size_t) meter) : -100.0f, juce::Time::getMillisecondCounterHiRes() * 0.001);
    if (const int now = meterPixels (level.level, meterWidth) * 1000 + meterPixels (level.peak, meterWidth); std::exchange (shownPixels, now) != now) repaint (meterArea);
}

void DeviceFooter::resized()
{
    auto row = getLocalBounds().reduced (12, 0).withTrimmedTop (1);
    pages.setBounds (row.removeFromLeft (pages.idealWidth() + 6).withSizeKeepingCentre (pages.idealWidth(), 24));
    for (auto id = shown.rbegin(); id != shown.rend(); ++id)
    {
        place (*id, row.removeFromRight (sliderWidth).withSizeKeepingCentre (sliderWidth, ParameterSlider::height));
        row.removeFromRight (8);
    }
    meterArea = meter < 0 ? juce::Rectangle<int>() : row.removeFromRight (meterWidth + 4).withSizeKeepingCentre (meterWidth + 4, 6).withWidth (meterWidth);
}

void DeviceFooter::paint (juce::Graphics& g)
{
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.fillRect (PixelGrid (g).across (12.0f, 0.0f, (float) getWidth() - 24.0f));
    if (meter >= 0) drawMeterBar (g, meterArea.toFloat(), level.level, level.peak, false);
    if (more && pages.getSelected() == 0) drawDot (g, { (float) pages.getRight() + 7.0f, (float) pages.getBounds().getCentreY() }, 5.0f, device.look().accent);
}
}
