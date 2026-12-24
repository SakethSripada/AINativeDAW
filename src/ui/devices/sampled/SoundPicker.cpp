#include "SoundPicker.h"
#include "commands/SoundCommands.h"
#include "sampled/InstrumentDevice.h"

namespace daw::ui
{
using sampled::InstrumentDevice;

namespace
{
constexpr auto importable = "*.sf2;*.sf3;*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3";
constexpr int lowestShown = 21, highestShown = 108;     // the keys of a piano

bool isSfz (const juce::String& path)                   { return juce::File (path).hasFileExtension ("sfz"); }
bool isBlack (int key)                                  { return ((1 << (key % 12)) & 0b010101001010) != 0; }

/** What the menu shows, in its order. */
std::vector<sampled::Sound> soundsByCategory()
{
    std::vector<sampled::Sound> sounds;
    for (auto& pack : sampled::installedPacks()) sounds.insert (sounds.end(), pack.sounds.begin(), pack.sounds.end());
    std::stable_sort (sounds.begin(), sounds.end(), [] (auto& a, auto& b) { return a.category != b.category ? a.category < b.category : a.isRough < b.isRough; });
    return sounds;
}

juce::String heading (const std::string& category)
{
    const auto text = category.empty() ? juce::String ("other") : toJuce (category);
    return text.substring (0, 1).toUpperCase() + text.substring (1);
}
}

SoundPicker::SoundPicker (ShownDevice& d) : device (d)
{
    for (auto* b : { &choose, &previous, &next }) addAndMakeVisible (b);
    choose.setIconAfterLabel (true);
    choose.onClick = [this] { openMenu(); };
    previous.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
}

void SoundPicker::refresh()
{
    const auto* builtIn = device.builtIn();
    const auto* instrument = device.processor<InstrumentDevice>();
    if (builtIn == nullptr || instrument == nullptr) return;

    const auto newSound = builtIn->dataText (InstrumentDevice::soundName), newFile = builtIn->dataText (InstrumentDevice::soundFile);
    const auto newProblem = toJuce (builtIn->dataError (newFile.empty() ? InstrumentDevice::soundName : InstrumentDevice::soundFile));
    const auto playing = instrument->sound();
    const bool isOther = newSound != soundId || newFile != file || newProblem != problem || isFirst;
    if (! isOther && playing == sound) return;

    soundId = newSound;
    file = newFile;
    problem = newProblem;
    sound = playing;
    if (isOther) describe();
    isFirst = false;
    repaint();
}

/** Its name, and who made it. Reads the packs, so it isn't for every frame. */
void SoundPicker::describe()
{
    name = about = {};
    const auto packs = sampled::installedPacks();
    hasPacks = ! packs.empty();

    if (! file.empty())
    {
        name = juce::File (toJuce (file)).getFileNameWithoutExtension();
        about = "Your own file";
    }
    else if (! soundId.empty())
    {
        name = toJuce (soundId).fromLastOccurrenceOf ("/", false, false);
        for (auto& pack : packs)
            if (std::any_of (pack.sounds.begin(), pack.sounds.end(), [&] (auto& s) { return s.id == soundId; }))
            {
                juce::StringArray authors;
                for (auto& credit : pack.credits) if (! credit.author.empty()) authors.addIfNotAlreadyThere (toJuce (credit.author));
                about = toJuce (pack.name) + (authors.isEmpty() ? juce::String() : ", recorded by " + authors.joinIntoString (", "));
            }
    }

    choose.setLabel (title());
}

void SoundPicker::pick (const std::string& newSound, const std::string& newFile)
{
    const auto ref = deviceRef (device.number);
    device.begin ("Choose a sound");
    device.changeProperties ({ { ref, "file", newFile.empty() ? "none" : newFile }, { ref, "sound", newSound } });
    device.end (true);
}

void SoundPicker::step (int by)
{
    const auto sounds = soundsByCategory();
    if (sounds.empty()) return;
    const auto current = std::find_if (sounds.begin(), sounds.end(), [&] (auto& s) { return s.id == soundId; });
    const int size = (int) sounds.size(), at = current != sounds.end() ? (int) (current - sounds.begin()) : by > 0 ? -1 : 0;
    pick (sounds[(std::size_t) ((at + by + size) % size)].id, {});
}

/** The packs may have been put there since the last time. */
void SoundPicker::openPackFolder()
{
    const juce::File folder (toJuce (sampled::packFolder().string()));
    if (const auto made = folder.createDirectory(); ! made) return device.workspace.report (Error { "the folder for sound packs can't be made: " + made.getErrorMessage().toStdString() });
    folder.revealToUser();
}

void SoundPicker::openMenu()
{
    describe();
    repaint();
    juce::PopupMenu menu, group;
    const auto sounds = soundsByCategory();
    bool hasCurrent = false;

    for (std::size_t i = 0; i < sounds.size(); ++i)
    {
        const bool isCurrent = file.empty() && sounds[i].id == soundId;
        hasCurrent = hasCurrent || isCurrent;
        if (sounds[i].isRough && (group.getNumItems() == 0 || ! sounds[i - 1].isRough)) group.addSectionHeader ("More, less polished");
        group.addItem (toJuce (sounds[i].name), true, isCurrent, [safe = SafePointer (this), id = sounds[i].id] { if (safe != nullptr) safe->pick (id, {}); });
        if (i + 1 < sounds.size() && sounds[i + 1].category == sounds[i].category) continue;
        menu.addSubMenu (heading (sounds[i].category), std::exchange (group, {}), true, nullptr, std::exchange (hasCurrent, false));
    }

    if (sounds.empty()) menu.addItem ("No sound packs are installed", false, false, nullptr);
    menu.addSeparator();
    if (! sampled::packFolder().empty()) menu.addItem ("Show the folder for sound packs", [safe = SafePointer (this)] { if (safe != nullptr) safe->openPackFolder(); });
    menu.addItem ("Open an SFZ file...", [safe = SafePointer (this)] { if (safe != nullptr) safe->openChooser (false); });
    menu.addItem ("Import a SoundFont or samples...", [safe = SafePointer (this)] { if (safe != nullptr) safe->openChooser (true); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (choose).withMinimumWidth (choose.getWidth()).withStandardItemHeight (24));
}

void SoundPicker::openChooser (bool isImport)
{
    using Browser = juce::FileBrowserComponent;
    chooser = std::make_unique<juce::FileChooser> (isImport ? "Import a SoundFont, or samples with one note each" : "Open an SFZ file", juce::File(), isImport ? importable : "*.sfz");
    chooser->launchAsync (Browser::openMode | Browser::canSelectFiles | (isImport ? Browser::canSelectMultipleItems : 0), [this] (const juce::FileChooser& c)
    {
        juce::StringArray files;
        for (auto& f : c.getResults()) files.add (f.getFullPathName());
        if (! files.isEmpty()) use (files);
    });
}

void SoundPicker::use (const juce::StringArray& files)
{
    if (files.size() == 1 && isSfz (files[0])) return pick ({}, files[0].toStdString());

    commands::SoundImport::Args args;
    for (auto& f : files) args.files.push_back (f.toStdString());
    args.name = juce::File (files[0]).getFileNameWithoutExtension().toStdString();
    if (! device.workspace.perform<commands::SoundImport> (args)) return;

    // The first of the new sounds plays at once.
    for (auto& pack : sampled::installedPacks())
        if (juce::String (toJuce (pack.name)).equalsIgnoreCase (toJuce (args.name)) && ! pack.sounds.empty()) return pick (pack.sounds.front().id, {});
}

bool SoundPicker::isInterestedInFileDrag (const juce::StringArray& files)
{
    if (files.size() == 1 && isSfz (files[0])) return true;
    const bool isFont = files.size() == 1 && juce::File (files[0]).hasFileExtension ("sf2;sf3");
    return isFont || (! files.isEmpty() && std::all_of (files.begin(), files.end(), [] (auto& f) { return juce::File (f).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3"); }));
}

void SoundPicker::filesDropped (const juce::StringArray& files, int, int)
{
    isDropTarget = false;
    repaint();
    use (files);
}

//==============================================================================
void SoundPicker::resized()
{
    auto top = getLocalBounds().withHeight (size::controlHeight);
    next.setBounds (top.removeFromRight (24));
    previous.setBounds (top.removeFromRight (24));
    top.removeFromRight (4);
    choose.setBounds (top);
}

juce::String SoundPicker::text() const
{
    if (! hasPacks && sound == nullptr) return "No recorded sounds are installed yet. Add a sound pack with the menu above, or drop a SoundFont or your own recordings here.";
    if (problem.isNotEmpty()) return problem;
    return sound == nullptr ? juce::String ("Choose a sound, or drop files here") : about;
}

void SoundPicker::paint (juce::Graphics& g)
{
    const auto area = display();
    drawSunk (g, area.toFloat(), size::radiusControl);
    auto inside = area.reduced (10, 8);
    const auto keys = inside.removeFromBottom (24);

    g.setColour (problem.isNotEmpty() && hasPacks ? color::meterHigh : color::text2);
    for (auto& line : wrapText (text(), TextStyle::body, inside.getWidth(), inside.getHeight() / 18)) drawText (g, line, TextStyle::body, inside.removeFromTop (18));
    drawKeys (g, keys);
}

/** The keys of a piano. Those the sound has recordings for are light. */
void SoundPicker::drawKeys (juce::Graphics& g, juce::Rectangle<int> area) const
{
    int numWhite = 0;
    for (int key = lowestShown; key <= highestShown; ++key) numWhite += isBlack (key) ? 0 : 1;
    const float width = (float) area.getWidth() / (float) numWhite;

    for (const bool drawsBlack : { false, true })
    {
        float x = (float) area.getX();
        for (int key = lowestShown; key <= highestShown; ++key)
        {
            const bool plays = sound != nullptr && key >= sound->lowestKey && key <= sound->highestKey;
            if (! isBlack (key))
            {
                if (! drawsBlack)
                {
                    g.setColour (plays ? device.color() : color::control);
                    g.fillRect (x, (float) area.getY(), width - 1.0f, (float) area.getHeight());
                }
                x += width;
            }
            else if (drawsBlack)
            {
                g.setColour (color::well);
                g.fillRect (x - width * 0.35f, (float) area.getY(), width * 0.6f, (float) area.getHeight() * 0.6f);
            }
        }
    }
}

void SoundPicker::paintOverChildren (juce::Graphics& g)
{
    if (isDropTarget) drawSolidRing (g, display().toFloat(), size::radiusControl);
}

Hint SoundPicker::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    return { problem.isNotEmpty() ? problem : about.isNotEmpty() ? name + ": " + about : juce::String ("Recorded instrument"), { { "Click", "choose a sound" }, { "Drop", "use your own files" } } };
}
}
