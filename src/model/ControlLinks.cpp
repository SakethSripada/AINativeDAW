#include "ControlLinks.h"

namespace daw::controls
{
namespace
{
juce::ValueTree treeOf (const Project& project)     { return project.edit().state.getChildWithName (ids::project); }

bool isFor (const juce::ValueTree& link, Ref target, const std::string& property)
{
    return link.hasType (ids::controlLink) && link[ids::linkTarget].toString().toStdString() == target.toString() && link[ids::linkProperty].toString().toStdString() == property;
}
}

std::vector<Link> linksOf (const Project& project)
{
    std::vector<Link> links;

    for (auto link : treeOf (project))
        if (link.hasType (ids::controlLink))
            if (const auto target = Ref::parse (link[ids::linkTarget].toString().toStdString()); target && project.exists (*target))
                links.push_back ({ { link[ids::linkKnob], link[ids::channel] }, *target, link[ids::linkProperty].toString().toStdString() });

    return links;
}

void connect (Project& project, const Link& link)
{
    disconnect (project, link.target, link.property);
    juce::ValueTree tree (ids::controlLink);
    tree.setProperty (ids::linkKnob, link.knob.number, nullptr);
    tree.setProperty (ids::channel, link.knob.channel, nullptr);
    tree.setProperty (ids::linkTarget, juce::String (link.target.toString()), nullptr);
    tree.setProperty (ids::linkProperty, juce::String (link.property), nullptr);
    treeOf (project).appendChild (tree, &project.undo());
}

void disconnect (Project& project, Ref target, const std::string& property)
{
    auto tree = treeOf (project);
    for (int i = tree.getNumChildren(); --i >= 0;)
        if (isFor (tree.getChild (i), target, property)) tree.removeChild (i, &project.undo());
}

//==============================================================================
juce::File generalLinksFile (te::Engine& engine)        { return engine.getPropertyStorage().getAppPrefsFolder().getChildFile ("Controllers.txt"); }

/** One in each line: "74 0 filter.cutoff". */
std::vector<GeneralLink> generalLinks (te::Engine& engine)
{
    std::vector<GeneralLink> links;

    for (auto& line : juce::StringArray::fromLines (generalLinksFile (engine).loadFileAsString()))
    {
        const auto words = juce::StringArray::fromTokens (line.trim(), " ", {});
        const auto what = words.joinIntoString (" ", 2).trim();
        const int number = words[0].getIntValue(), channel = words[1].getIntValue();
        if (words.size() >= 3 && what.isNotEmpty() && number >= 0 && number < 128 && channel >= 0 && channel <= 16) links.push_back ({ { number, channel }, what.toStdString() });
    }

    return links;
}

Status setGeneralLinks (te::Engine& engine, const std::vector<GeneralLink>& links)
{
    juce::String text;
    for (auto& link : links) text << link.knob.number << " " << link.knob.channel << " " << juce::String (link.what) << "\n";
    const auto file = generalLinksFile (engine);
    if (file.getParentDirectory().createDirectory().failed() || ! file.replaceWithText (text)) return Error { file.getFullPathName().toStdString() + " could not be written" };
    return Ok {};
}

std::string describe (const Knob& knob)     { return "cc" + std::to_string (knob.number) + (knob.channel > 0 ? " channel " + std::to_string (knob.channel) : ""); }
}
