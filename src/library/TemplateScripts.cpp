#include "TemplateScripts.h"
#include "TemplateFiles.h"
#include <algorithm>
#include <juce_core/juce_core.h>

namespace daw::library
{
namespace
{
constexpr const char* demoName = "First Light";

const std::vector<TemplateScript>& allScripts()
{
    static const auto list = []
    {
        std::vector<TemplateScript> scripts;

        for (int i = 0; i < TemplateFiles::namedResourceListSize; ++i)
        {
            int size = 0;
            const auto* data = TemplateFiles::getNamedResource (TemplateFiles::namedResourceList[i], size);
            const auto text = juce::String::fromUTF8 (data, size);
            scripts.push_back ({ juce::String::fromUTF8 (TemplateFiles::originalFilenames[i]).upToLastOccurrenceOf (".", false, false).toStdString(),
                                 text.upToFirstOccurrenceOf ("\n", false, false).trimCharactersAtStart ("# ").toStdString(), text.toStdString() });
        }

        // What isn't a style of music comes last, and the demo song behind everything.
        const auto rank = [] (const TemplateScript& t) { return std::pair (t.name == "Record a Voice" ? 1 : t.name == "Empty with Groups" ? 2 : t.name == demoName ? 3 : 0, t.name); };
        std::ranges::sort (scripts, [&] (auto& a, auto& b) { return rank (a) < rank (b); });
        return scripts;
    }();

    return list;
}
}

const std::vector<TemplateScript>& templateScripts()
{
    static const std::vector<TemplateScript> list (allScripts().begin(), allScripts().end() - 1);
    return list;
}

const TemplateScript& demoSong()        { return allScripts().back(); }
}
