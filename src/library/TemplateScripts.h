#pragma once

#include <string>
#include <vector>

/** Projects to start from that come with the application: scripts of commands, in assets/templates. The first line
    is a comment that says what one is. */
namespace daw::library
{
struct TemplateScript
{
    std::string name, description, script;
};

/** Styles in the order of their names, then the others. */
const std::vector<TemplateScript>& templateScripts();

/** A whole song, made only with what the application brings, in assets/demo. It isn't among the templates. */
const TemplateScript& demoSong();
}
