#include "PluginCheck.h"
#include "base/Text.h"
#include "commands/Properties.h"
#include "commands/Query.h"
#include "engine/EngineHost.h"
#include "engine/Export.h"
#include "engine/ProjectFile.h"
#include "plugins/PluginParameters.h"
#include "../../ui/PendingMessages.h"
#include "ui/devices/plugins/PluginWindow.h"
#include <cmath>

namespace daw::test
{
namespace
{
double decibels (double factor)         { return 20.0 * std::log10 (std::max (factor, 1.0e-10)); }

float loudest (const juce::AudioBuffer<float>& a)       { return a.getMagnitude (0, a.getNumSamples()); }

/** The largest difference, as decibels below the louder of the two. */
double difference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
{
    float most = 0;
    for (int c = 0; c < std::min (a.getNumChannels(), b.getNumChannels()); ++c)
        for (int i = 0; i < std::min (a.getNumSamples(), b.getNumSamples()); ++i) most = std::max (most, std::abs (a.getSample (c, i) - b.getSample (c, i)));
    return decibels (most / std::max (1.0e-6f, std::max (loudest (a), loudest (b))));
}

void wait (int milliseconds)            { handleMessagesFor (milliseconds); }
}

PluginCheck::PluginCheck (te::Engine& e, const juce::PluginDescription& d) : engine (e), plugin (d) {}

void PluginCheck::expect (bool isTrue, const std::string& what)
{
    if (! isTrue) failed.push_back (what);
}

std::string PluginCheck::ask (const commands::Session& s, const std::string& query) const
{
    const auto text = commands::read (s, query);
    return text ? text->substr (text->find ('\n') + 1) : "error: " + text.error().message;
}

bool PluginCheck::apply (const std::string& script)
{
    const auto done = session->run (script, {});
    if (! done) failed.push_back (script + ": " + done.error().message);
    return (bool) done;
}

te::ExternalPlugin* PluginCheck::external (const commands::Session& s) const
{
    for (int i = 1; i < 6; ++i)
        if (auto* found = dynamic_cast<te::ExternalPlugin*> (s.project().device (i))) return found;
    return nullptr;
}

/** What can be automated, in the plugin's own words: it may keep a switch in the middle as on. */
std::vector<std::pair<std::string, std::string>> PluginCheck::values (const commands::Session& s, int device) const
{
    std::vector<std::pair<std::string, std::string>> list;
    if (const auto* p = dynamic_cast<te::ExternalPlugin*> (s.project().device (device)); p != nullptr && p->getAudioPluginInstance() != nullptr)
        for (auto* parameter : p->getAutomatableParameters())
            if (auto* raw = plugins::parameterInPlugin (*p, *parameter); raw != nullptr && ! plugins::isEngines (*p, parameter))
                list.emplace_back (parameter->getParameterName().toStdString(), plugins::displayedValue (*p, *parameter, raw->getValue()));
    return list;
}

void PluginCheck::compare (const std::vector<std::pair<std::string, std::string>>& before, const std::vector<std::pair<std::string, std::string>>& after, const std::string& where)
{
    int different = 0;
    std::string first;
    for (std::size_t i = 0; i < std::min (before.size(), after.size()); ++i)
        if (before[i] != after[i] && ++different == 1) first = before[i].first + " " + before[i].second + " > " + after[i].second;
    expect (before.size() == after.size(), "it has " + std::to_string (after.size()) + " parameters " + where + " and not " + std::to_string (before.size()));
    expect (different == 0, std::to_string (different) + " parameters are different " + where + ", such as " + first);
}

PluginCheck::Audio PluginCheck::render (const commands::Session& s)
{
    juce::TemporaryFile file (".wav");
    ExportOptions options;
    options.file = file.getFile();
    options.bitDepth = 32;
    options.ending = ExportOptions::Ending::cut;
    auto job = Export::create (s.project(), options);
    if (! job) { failed.push_back ("export: " + job.error().message); return {}; }

    std::optional<Status> result;
    (*job)->start ([&] (Status status) { result = status; });
    for (int i = 0; i < 6000 && ! result; ++i) wait (10);
    if (! result || ! *result) { failed.push_back (result ? "export: " + result->error().message : std::string ("the export didn't finish")); return {}; }

    const std::unique_ptr<juce::AudioFormatReader> reader (juce::WavAudioFormat().createReaderFor (file.getFile().createInputStream().release(), true));
    if (reader == nullptr) { failed.push_back ("export: no file"); return {}; }
    Audio audio ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
    return audio;
}

//==============================================================================
void PluginCheck::run()
{
    session = std::make_unique<commands::Session> (createProject (engine));
    const auto name = plugin.createIdentifierString().toStdString();
    const auto began = juce::Time::getMillisecondCounterHiRes();

    // Effects get a synth in front of them.
    apply ("k = track.add('Keys'); clip.add(k, at=1, len=2bar, notes='C4@1:1.5 E4@2:.5 G3@3:2 | [C4 E4]@1:2')");
    if (! plugin.isInstrument) apply ("device.add(t1, 'wavetable')");
    if (! apply ("device.add(t1, " + quoteText (name) + ")")) return;
    const auto took = juce::Time::getMillisecondCounterHiRes() - began;

    auto* p = external (*session);
    if (p == nullptr || p->getAudioPluginInstance() == nullptr) { failed.push_back ("not loaded: " + ask (*session, "devices")); return; }

    auto* instance = p->getAudioPluginInstance();
    wait (100);
    about = plugin.name.toStdString() + " (" + plugin.pluginFormatName.toStdString() + (plugin.isInstrument ? ", instrument" : "") + "): loaded in " + std::to_string ((int) took) + " ms, "
              + std::to_string (instance->getParameters().size()) + " parameters, " + std::to_string (instance->getNumPrograms()) + " programs, "
              + std::to_string (instance->getTotalNumInputChannels()) + " in, " + std::to_string (instance->getTotalNumOutputChannels()) + " out in " + std::to_string (instance->getBusCount (false)) + " buses";

    checkSound();
    checkParameters();
    checkUndo();
    checkState();
    checkCopy();
    checkBypass();
}

void PluginCheck::checkSound()
{
    const auto first = render (*session);
    const float peak = loudest (first);
    about += ", peak " + std::to_string (juce::roundToInt (decibels (peak))) + " dB";
    expect (peak > 1.0e-4f, "it makes no sound");
    expect (std::isfinite (peak) && peak < 100, "its sound isn't finite");

    const auto second = render (*session);
    const double same = difference (first, second);
    about += ", twice " + std::to_string (juce::roundToInt (same)) + " dB";
}

void PluginCheck::checkParameters()
{
    auto* p = external (*session);
    int tried = 0, wrongPlace = 0, unreadable = 0;
    std::string firstWrong, firstUnreadable;

    for (auto* parameter : p->getAutomatableParameters())
    {
        if (plugins::isEngines (*p, parameter) || ++tried > 60) continue;
        const auto name = parameter->getParameterName().toStdString();
        if (name.find ('\'') != std::string::npos || name.empty()) continue;
        const float before = parameter->getCurrentValue();

        // The text that it shows has to find the way back.
        const auto text = ask (*session, "d" + std::to_string (Project::numberOf (p->state)) + "." + name);
        const auto ref = Ref { Kind::device, Project::numberOf (p->state) };
        const auto shown = commands::findProperty (session->project(), ref, name);
        if (! shown) { failed.push_back ("no property for " + name + ": " + shown.error().message); continue; }
        const auto value = shown->get (session->project(), ref);

        if (! session->setProperty (ref, name, "@0.3")) { ++wrongPlace; if (firstWrong.empty()) firstWrong = name; continue; }
        const auto wanted = parameter->getCurrentValue();
        auto& raw = *plugins::parameterInPlugin (*p, *parameter);
        if (! raw.isDiscrete() && std::abs (wanted - raw.getValue()) > 0.01f) { ++wrongPlace; if (firstWrong.empty()) firstWrong = name; }
        if (! session->setProperty (ref, name, value)) { ++unreadable; if (firstUnreadable.empty()) firstUnreadable = name + " = " + value + " (" + std::to_string (raw.getNumSteps()) + " steps, " + raw.getText (0.0f, 50).toStdString() + " to " + raw.getText (1.0f, 50).toStdString() + ", reads as " + std::to_string (raw.getValueForText (value)) + ")"; }
        juce::ignoreUnused (session->setProperty (ref, name, "@" + std::to_string (before)));
    }

    expect (wrongPlace == 0, std::to_string (wrongPlace) + " parameters don't take a value, such as " + firstWrong);
    expect (unreadable == 0, std::to_string (unreadable) + " parameters don't take their own text, such as " + firstUnreadable);
}

void PluginCheck::checkUndo()
{
    auto* p = external (*session);
    for (auto* parameter : p->getAutomatableParameters())
    {
        if (plugins::isEngines (*p, parameter)) continue;
        const Ref ref { Kind::device, Project::numberOf (p->state) };
        wait (60);
        const float before = parameter->getCurrentValue();
        const float target = before > 0.5f ? 0.1f : 0.9f;
        const auto property = commands::propertyBehind (session->project(), ref, *parameter);
        if (! property || ! session->setProperty (ref, property->name, "@" + std::to_string (target))) continue;
        wait (60);
        expect ((bool) session->undo(), "undo fails");
        wait (60);
        expect (std::abs (parameter->getCurrentValue() - before) < 0.02f, "undo doesn't set " + property->name + " back");
        break;
    }
}

void PluginCheck::checkState()
{
    // Any setting that differs from the default, so that a reset would show.
    auto* p = external (*session);
    int number = 0;
    for (auto* parameter : p->getAutomatableParameters())
        if (! plugins::isEngines (*p, parameter) && ++number <= 40)
            if (const auto property = commands::propertyBehind (session->project(), { Kind::device, Project::numberOf (p->state) }, *parameter);
                property && ! juce::String (property->name).containsIgnoreCase ("bypass") && ! juce::String (property->name).containsIgnoreCase ("volume") && ! juce::String (property->name).containsIgnoreCase ("gain"))
                juce::ignoreUnused (session->setProperty ({ Kind::device, Project::numberOf (p->state) }, property->name, "@" + std::to_string (0.35 + 0.01 * (number % 20))));

    wait (100);
    const auto sound = render (*session);
    juce::TemporaryFile file (projectfile::extension);
    expect ((bool) projectfile::save (session->project(), file.getFile()), "the song can't be saved");
    const auto before = values (*session, Project::numberOf (p->state));      // some plugins know new values only once they were saved
    auto opened = projectfile::open (engine, file.getFile());
    if (! opened) { failed.push_back ("the song can't be opened"); return; }
    const commands::Session again (std::move (*opened));
    wait (100);

    if (external (again) == nullptr || external (again)->getAudioPluginInstance() == nullptr) { failed.push_back ("it isn't loaded with its song"); return; }
    compare (before, values (again, Project::numberOf (p->state)), "when its song is opened");
    const auto soundAgain = render (again);
    const double reopened = difference (sound, soundAgain);
    about += ", reopened " + std::to_string (juce::roundToInt (reopened)) + " dB";
}

void PluginCheck::checkCopy()
{
    auto* p = external (*session);
    const auto made = session->run ("copy = device.copy(d" + std::to_string (Project::numberOf (p->state)) + ")", {});
    if (! made) { failed.push_back ("copy: " + made.error().message); return; }
    wait (60);
    auto* copy = dynamic_cast<te::ExternalPlugin*> (session->project().device (made->bindings.at ("copy").number));
    if (copy == nullptr || copy->getAudioPluginInstance() == nullptr) { failed.push_back ("the copy isn't loaded"); return; }
    compare (values (*session, Project::numberOf (p->state)), values (*session, Project::numberOf (copy->state)), "in a copy");
    expect ((bool) session->undo(), "undo of the copy fails");
}

void PluginCheck::checkBypass()
{
    if (plugin.isInstrument) return;
    const auto ref = "d" + std::to_string (Project::numberOf (external (*session)->state));
    if (! apply (ref + ".active = off")) return;
    const auto off = render (*session);
    const auto on = (juce::ignoreUnused (session->undo()), render (*session));
    if (! apply ("device.delete(" + ref + ")")) return;
    const auto without = render (*session);
    const double same = difference (off, without);

    // Where the first note begins. The engine makes up for what the plugin says of its latency.
    const auto begin = [] (const Audio& a)
    {
        const float level = 0.05f * loudest (a);
        for (int i = 0; i < a.getNumSamples(); ++i) if (std::abs (a.getSample (0, i)) > level) return i;
        return 0;
    };

    about += ", first note " + std::to_string (begin (on) - begin (without)) + " samples late";
    expect (same < -60, "turned off it still changes the sound, by " + std::to_string (juce::roundToInt (same)) + " dB");
    juce::ignoreUnused (session->undo());
}

//==============================================================================
void PluginCheck::runWindow()
{
    auto* p = external (*session);
    if (p == nullptr || p->getAudioPluginInstance() == nullptr || ! p->getAudioPluginInstance()->hasEditor()) { about += ", no window"; return; }
    setPluginWindowFactory (engine, [] (te::Plugin& each) { return ui::PluginWindow::create (each); });

    for (int i = 0; i < 3; ++i)
    {
        p->showWindowExplicitly();
        wait (700);
        auto* window = p->windowState->pluginWindow.get();
        if (window == nullptr) { failed.push_back ("its window doesn't open"); return; }
        if (i == 0) about += ", window " + std::to_string (window->getWidth()) + "x" + std::to_string (window->getHeight());
        if (i == 2)
            if (const auto to = juce::SystemStats::getEnvironmentVariable ("DAW_SHOTS", {}); to.isNotEmpty())
                juce::ChildProcess().start (juce::StringArray { "import", "-window", "root", to + "/" + juce::File::createLegalFileName (plugin.name + " " + plugin.pluginFormatName) + ".png" }), wait (900);
        p->windowState->closeWindowExplicitly();
        wait (100);
    }

    setPluginWindowFactory (engine, {});
}
}
