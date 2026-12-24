#include "FullPage.h"
#include "devices/DevicePlugin.h"

namespace daw::ui
{
namespace
{
constexpr int gapBetween = 10, titleHeight = 24, cell = 62, choiceHeight = 38, lineGap = 6, inset = 8;

juce::StringArray wordsOf (std::string_view name)       { return juce::StringArray::fromTokens (toJuce (name), " ", {}); }
std::string partOf (std::string_view id)                { return std::string (id.substr (0, id.find ('.') == std::string_view::npos ? 0 : id.find ('.'))); }

/** The words that all names begin with, but never a whole name. */
juce::String sharedStart (const std::vector<std::string_view>& names)
{
    auto shared = wordsOf (names.front());
    shared.remove (shared.size() - 1);
    for (auto name : names)
    {
        const auto words = wordsOf (name);
        int same = 0;
        while (same < shared.size() && same < words.size() - 1 && shared[same] == words[same]) ++same;
        shared.removeRange (same, shared.size());
    }
    return shared.joinIntoString (" ");
}
}

std::vector<FullPage::Group> FullPage::groupsOf (const ShownDevice& d, const std::vector<std::string_view>& elsewhere)
{
    // A word that three or more names begin with, such as Sidechain, makes a group too.
    std::map<juce::String, int> first;
    for (int i = 0; i < d.numParameters(); ++i)
        if (const auto words = wordsOf (d.info (i).name); partOf (d.info (i).id).empty() && words.size() > 1) ++first[words[0]];

    struct Part { std::string key; std::vector<const dsp::ParameterInfo*> settings; };
    std::vector<Part> parts;

    for (int i = 0; i < d.numParameters(); ++i)
    {
        const auto& info = d.info (i);
        if (info.id == devices::bypassId || std::ranges::count (elsewhere, info.id) > 0) continue;
        auto key = partOf (info.id);
        if (key.empty())
            if (const auto words = wordsOf (info.name); words.size() > 1 && first[words[0]] >= 3) key = " " + words[0].toStdString();
        const auto known = std::ranges::find (parts, key, &Part::key);
        if (known != parts.end()) known->settings.push_back (&info); else parts.push_back ({ key, { &info } });
    }

    std::vector<Group> groups;
    for (auto& part : parts)
    {
        std::vector<std::string_view> names;
        for (auto* info : part.settings) names.push_back (info->name);
        const auto shared = part.key.empty() ? juce::String() : sharedStart (names);
        Group group { part.key.empty() ? juce::String (d.item() != nullptr ? d.item()->name : juce::String ("Settings")) : shared.isNotEmpty() ? shared : toJuce (part.key), {} };
        for (auto* info : part.settings) group.entries.push_back ({ std::string (info->id), toJuce (info->name).substring (shared.isEmpty() ? 0 : shared.length() + 1) });
        groups.push_back (std::move (group));
    }

    return groups;
}

//==============================================================================
FullPage::Content::Content (ShownDevice& d, std::vector<Group> g) : ControlGroup (d), groups (std::move (g))
{
    for (auto& group : groups)
        for (auto& e : group.entries)
        {
            const auto& info = d.info (d.indexOf (e.id));
            const auto label = e.label.toStdString();
            if (info.choices.empty())                                   addKnobs ({ { e.id, label.c_str() } });
            else if (info.choices.size() == 2 && info.choices[1] == "On")   addSwitch (e.id, label.c_str());
            else                                                        addChoice (e.id);
        }
}

/** Groups fill the width from the left; within one, knobs come first and what is chosen from a list or switched below them. */
int FullPage::Content::arrange (int width)
{
    areas.clear();
    int x = 0, y = 0, rowHeight = 0;

    for (auto& group : groups)
    {
        std::vector<std::string_view> knobs, others;
        for (auto& e : group.entries)
            (device.info (device.indexOf (e.id)).choices.empty() ? knobs : others).push_back (e.id);

        const int most = juce::jmax (1, (width - 2 * inset) / cell);
        const int perRow = juce::jlimit (1, most, juce::jmax ((int) knobs.size() <= most ? (int) knobs.size() : most, juce::jmin (most, 2 * (int) others.size()), 2));
        const int own = perRow == most ? width : perRow * cell + 2 * inset;
        const int perLine = juce::jmax (1, perRow / 2), knobRows = ((int) knobs.size() + perRow - 1) / perRow, otherRows = ((int) others.size() + perLine - 1) / perLine;
        const int height = titleHeight + knobRows * (ParameterKnob::cellHeight + lineGap) + otherRows * (choiceHeight + lineGap) + inset - lineGap;

        if (x > 0 && x + own > width) { x = 0; y += rowHeight + gapBetween; rowHeight = 0; }
        areas.push_back ({ x, y, own, height });

        const auto inner = areas.back().withTrimmedTop (titleHeight).reduced (inset, 0);
        for (int i = 0; i < (int) knobs.size(); ++i)
            place (knobs[(std::size_t) i], { inner.getX() + i % perRow * inner.getWidth() / perRow, inner.getY() + i / perRow * (ParameterKnob::cellHeight + lineGap), inner.getWidth() / perRow, ParameterKnob::cellHeight });

        const int below = inner.getY() + knobRows * (ParameterKnob::cellHeight + lineGap);
        for (int i = 0; i < (int) others.size(); ++i)
        {
            const juce::Rectangle<int> area (inner.getX() + i % perLine * inner.getWidth() / perLine, below + i / perLine * (choiceHeight + lineGap), inner.getWidth() / perLine, choiceHeight);
            place (others[(std::size_t) i], area.withTrimmedTop (choiceHeight - size::controlHeight).withTrimmedRight (6));
        }

        x += own + gapBetween;
        rowHeight = juce::jmax (rowHeight, height);
    }

    const int height = y + rowHeight;
    setSize (width, juce::jmax (1, height));
    return height;
}

void FullPage::Content::refreshIn (juce::Rectangle<int> visible)
{
    for (auto& c : all()) if (c->getBounds().intersects (visible)) c->refresh();
}

void FullPage::Content::paint (juce::Graphics& g)
{
    for (std::size_t i = 0; i < areas.size(); ++i)
    {
        const auto& area = areas[i];
        if (! g.clipRegionIntersects (area)) continue;
        g.setColour (juce::Colours::black.withAlpha (0.16f));
        g.fillRoundedRectangle (area.toFloat(), size::radiusGroup);
        g.setColour (device.look().heading());
        drawText (g, groups[i].title, TextStyle::smallStrong, area.withHeight (titleHeight).reduced (10, 0));
    }

    // Lists have their name above them, because beside it there is no room for both.
    g.setColour (color::text2);
    for (auto& group : groups)
        for (auto& e : group.entries)
            if (auto* choice = dynamic_cast<ParameterChoice*> (&control (e.id)))
                drawText (g, e.label, TextStyle::small, choice->getBounds().withY (choice->getY() - 15).withHeight (13));
}

//==============================================================================
FullPage::FullPage (std::unique_ptr<ShownDevice> d, std::vector<std::string_view> elsewhere) : DeviceView (std::move (d)), content (device, groupsOf (device, elsewhere))
{
    addAndMakeVisible (viewport);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarThickness (12);
    viewport.setScrollBarsShown (true, false);
}

void FullPage::refresh()                    { content.refreshIn (viewport.getViewArea()); }

void FullPage::resized()
{
    const auto area = getLocalBounds().reduced (12, 0).withTrimmedTop (12).withTrimmedBottom (4);
    viewport.setBounds (area);
    if (content.arrange (area.getWidth()) > area.getHeight()) content.arrange (area.getWidth() - viewport.getScrollBarThickness() - 2);
    refresh();
}
}
