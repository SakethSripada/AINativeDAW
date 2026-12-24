#pragma once

#include "model/Project.h"

/** The audio files that a project uses, for bringing them along, finding missing ones and listing them. */
namespace daw::commands
{
struct FileUse
{
    Ref object;                             // a clip or a device
    std::string property;                   // the one that holds the file
    juce::File file;
    int take = 0;                           // of a clip, one that doesn't play
};

std::vector<FileUse> filesUsed (const Project&);

struct Replacement { juce::File from, to; };

/** A script that makes the project use other files, to be one undo step. Empty if it uses none of them. */
std::string scriptToReplace (const Project&, const std::vector<Replacement>&);
}
