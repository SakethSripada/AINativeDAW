#include "FullPage.h"
#include "devices/DevicePlugin.h"

namespace daw::ui
{
namespace
{
constexpr int gapBetween = 10, titleHeight = 24, cell = 62, widestCell = 96, choiceHeight = 38, lineGap = 6, inset = 8;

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
        for (auto* info : part.settings)
        {
            const auto rest = toJuce (info->name).substring (shared.isEmpty() ? 0 : shared.length() + 1);
            group.entries.push_back ({ std::string (info->id), rest.substring (0, 1).toUpperCase() + rest.substring (1) });
        }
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

/** Groups stand in rows that fill the width; within one, knobs come first and what is chosen from a list or switched below them. */
int FullPage::Content::arrange (int width)
{
    struct Box { std::vector<std::string_view> knobs, others; int width = 0, perRow = 1, knobRows = 0, height = 0; };
    const int most = juce::jmax (1, (width - 2 * inset) / cell);
    std::vector<Box> boxes;

    for (auto& group : groups)
    {
        Box box;
        for (auto& e : group.entries) (device.info (device.indexOf (e.id)).choices.empty() ? box.knobs : box.others).push_back (e.id);
        const int knobs = (int) box.knobs.size(), others = (int) box.others.size();
        box.perRow = juce::jlimit (juce::jmin (2, most), most, juce::jmax (knobs, 2 * others));
        box.width = box.perRow == most ? width : box.perRow * cell + 2 * inset;
        box.knobRows = (knobs + box.perRow - 1) / box.perRow;
        const int perLine = juce::jmax (1, box.perRow / 2), otherRows = (others + perLine - 1) / perLine;
        box.height = titleHeight + box.knobRows * (ParameterKnob::cellHeight + lineGap) + otherRows * (choiceHeight + lineGap) + inset - lineGap;
        boxes.push_back (std::move (box));
    }

    areas.clear();
    int y = 0;
    for (std::size_t first = 0; first < boxes.size();)
    {
        int used = boxes[first].width, height = boxes[first].height;
        std::size_t end = first + 1;
        for (; end < boxes.size() && used + gapBetween + boxes[end].width <= width; ++end)
        {
            used += gapBetween + boxes[end].width;
            height = juce::jmax (height, boxes[end].height);
        }

        int x = 0;
        const int count = (int) (end - first), left = width - used;
        for (int i = 0; i < count; ++i)
        {
            const auto& box = boxes[first + (std::size_t) i];
            areas.push_back ({ x, y, box.width + (i + 1) * left / count - i * left / count, height });
            x = areas.back().getRight() + gapBetween;

            const auto inner = areas.back().withTrimmedTop (titleHeight).reduced (inset, 0);
            const int step = juce::jmin (widestCell, inner.getWidth() / box.perRow), perLine = juce::jmax (1, box.perRow / 2);
            for (int k = 0; k < (int) box.knobs.size(); ++k)
                place (box.knobs[(std::size_t) k], { inner.getX() + k % box.perRow * step, inner.getY() + k / box.perRow * (ParameterKnob::cellHeight + lineGap), step, ParameterKnob::cellHeight });

            const int below = inner.getY() + box.knobRows * (ParameterKnob::cellHeight + lineGap);
            for (int k = 0; k < (int) box.others.size(); ++k)
                place (box.others[(std::size_t) k], { inner.getX() + k % perLine * 2 * step, below + k / perLine * (choiceHeight + lineGap) + choiceHeight - size::controlHeight, 2 * step - 6, size::controlHeight });
        }

        y += height + gapBetween;
        first = end;
    }

    setSize (width, juce::jmax (1, y - gapBetween));
    return y - gapBetween;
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
