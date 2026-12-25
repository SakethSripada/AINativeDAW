#include "FormerName.h"

namespace daw
{
void takeOver (const juce::File& formerFolder, const juce::File& folder)
{
    if (folder.exists() || ! formerFolder.isDirectory() || ! formerFolder.moveFileTo (folder)) return;

    for (auto& file : folder.findChildFiles (juce::File::findFiles, false, formerFolder.getFileName() + ".*"))
        file.moveFileTo (folder.getChildFile (folder.getFileName() + file.getFileExtension()));
}
}
