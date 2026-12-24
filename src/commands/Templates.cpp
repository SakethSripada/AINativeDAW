#include "Templates.h"
#include "commands/Session.h"
#include "engine/EngineHost.h"
#include "library/TemplateScripts.h"

namespace daw
{
namespace
{
Result<std::unique_ptr<Project>> made (te::Engine& engine, const library::TemplateScript& t)
{
    commands::Session session (createProject (engine));
    if (const auto done = session.run (t.script, { "New from template" }); ! done) return done.error();

    // The starting point isn't something to undo, so its history is left behind.
    return openProject (engine, session.project().edit().state.createCopy());
}
}

Result<std::unique_ptr<Project>> Templates::createDemo (te::Engine& engine)     { return made (engine, library::demoSong()); }

std::array<juce::StringArray, 2> Templates::names() const
{
    std::array<juce::StringArray, 2> names;
    for (auto& t : library::templateScripts()) names[0].add (juce::String::fromUTF8 (t.name.c_str()));
    for (auto& file : folder.findChildFiles (juce::File::findFiles, false, juce::String ("*") + projectfile::extension)) names[1].add (file.getFileNameWithoutExtension());
    names[1].sortNatural();
    return names;
}

Result<std::unique_ptr<Project>> Templates::create (te::Engine& engine, const juce::String& name) const
{
    for (auto& t : library::templateScripts()) if (name == juce::String::fromUTF8 (t.name.c_str())) return made (engine, t);

    return projectfile::open (engine, fileFor (name));
}

Status Templates::save (const projectfile::Snapshot& snapshot, const juce::String& name, bool mayReplace) const
{
    constexpr std::size_t longestName = 120;            // in bytes; systems allow a little over 200
    if (name.trim().isEmpty() || name.startsWithChar ('~') || name.startsWithChar ('.') || name != juce::File::createLegalFileName (name)) return Error { "'" + name.toStdString() + "' can't be the name of a file" };
    if (name.getNumBytesAsUTF8() > longestName) return Error { "the name is too long for a file" };
    if (names()[0].contains (name, true)) return Error { "a template with this name comes with the application; choose another" };
    if (isUsers (name) && ! mayReplace) return Error { "there is a template called '" + name.toStdString() + "' already" };
    if (const auto made = folder.createDirectory(); made.failed()) return Error { "the folder for templates can't be made: " + folder.getFullPathName().toStdString() };

    // What was done to the project is nobody's business who starts from it, and its audio stays where it is.
    return projectfile::write ({ snapshot.state }, fileFor (name), projectfile::Paths::absolute);
}
}
