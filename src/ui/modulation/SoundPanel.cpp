#include "SoundPanel.h"
#include "ui/browser/PresetPicker.h"
#include "ui/devices/DevicePanel.h"
#include "ui/modulation/Movement.h"

namespace daw::ui
{
using modulation::Modulator;
using modulation::Type;

namespace
{
/** The device whose preset is the sound of the track, or 0. */
int instrumentOn (const Workspace& w, int channel)
{
    if (channel == 0 || channel == masterChannel) return 0;
    for (auto* plugin : w.session.project().devicesOn (channelRef (channel)))
        if (plugin->isSynth() && dynamic_cast<const devices::DevicePlugin*> (plugin) != nullptr) return Project::numberOf (plugin->state);
    return 0;
}
}

MacroKnob::MacroKnob (std::unique_ptr<ShownDevice> d)
    : ParameterControl (*d, "value", {}), shown (std::move (d)),
      knob (parameterSpec (info(), "Macro"), Knob::Size::large), chip (shown->number, {}, color::on)
{
    addAndMakeVisible (knob);
    addAndMakeVisible (chip);
    connect (knob, device, index);
    knob.onMenu = [this] { showMenu ([this] { knob.showEditor(); }); };
}

void MacroKnob::refresh()
{
    const double before = knob.getValue();
    show (knob);
    if (knob.getValue() != before) repaint();
    knob.setArcColor (device.color());
    if (const auto* m = device.modulator(); m != nullptr && knob.spec().name != m->getName())
    {
        chip.setLabel (m->getName());
        knob.rename (m->getName());
    }
}

void MacroKnob::resized()
{
    auto area = getLocalBounds();
    knob.setBounds (area.removeFromTop ((int) Knob::Size::large + 2));
    chip.setBounds (area.removeFromTop (20));
}

void MacroKnob::paint (juce::Graphics& g)
{
    g.setColour (color::text2);
    drawText (g, knob.text(), TextStyle::small, getLocalBounds().withTrimmedTop (chip.getBottom()).withHeight (13), juce::Justification::centred);
}

//==============================================================================
SoundPanel::SoundPanel (Workspace& w) : workspace (w)
{
    for (auto* c : std::initializer_list<juce::Component*> { &name, &before, &after, &add, &viewport }) addAndMakeVisible (c);
    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    name.setHeading (true);
    name.setIconAfterLabel (true);
    name.setIconSize (12.0f);
    name.onClick = [this] { showPresetPicker (workspace, instrument, name, name.getScreenBounds()); };
    before.onClick = [this] { stepPreset (-1); };
    after.onClick = [this] { stepPreset (1); };
    add.setTooltip ("Something that moves knobs: a macro, an LFO, an envelope and more");
    add.onClick = [this] { showTypes(); };
}

SoundPanel::~SoundPanel() = default;

MacroKnob* SoundPanel::macro (int modulator) const
{
    for (auto& m : macros) if (m->handle().id == modulator) return m.get();
    return nullptr;
}

SourceChip* SoundPanel::chip (int modulator) const
{
    if (auto* m = macro (modulator)) return &m->handle();
    for (auto& c : chips) if (c->id == modulator) return c.get();
    return nullptr;
}

void SoundPanel::connect (SourceChip& c)
{
    c.onChoose = [this, id = c.id] { if (onChoose) onChoose (id); };
    c.onMenu = [this, id = c.id] { showModulatorMenu (workspace, id, *this); };
    c.onDrag = [this, id = c.id] (juce::Point<int> at) { if (onDrag) onDrag (id, at); };
    c.onDrop = [this] { if (onDrop) onDrop(); };
}

void SoundPanel::show (int newChannel)
{
    channel = newChannel;
    instrument = instrumentOn (workspace, channel);

    const auto* device = instrument != 0 ? workspace.session.project().device (instrument) : nullptr;
    presetName = device != nullptr ? device->state[ids::presetName].toString() : juce::String();
    name.setLabel (presetName.isNotEmpty() ? presetName : device != nullptr ? juce::String ("Choose a preset") : juce::String());
    for (auto* b : { &name, &before, &after }) b->setVisible (device != nullptr);

    // Macros in the order of their preset, then the others as they were made.
    auto all = modulatorsOn (workspace, channel);
    const auto place = [] (const Modulator* m) { return m->type() != Type::macro ? 1000 : m->state.getProperty (ids::macroNumber, 999).operator int(); };
    std::ranges::stable_sort (all, {}, place);
    std::vector<int> numbers;
    for (auto* m : all) numbers.push_back (Project::numberOf (m->state));

    if (std::exchange (shownNumbers, numbers) != numbers)
    {
        macros.clear();
        chips.clear();

        for (auto* m : all)
        {
            const int number = Project::numberOf (m->state);

            if (m->type() == Type::macro)
            {
                auto& made = *macros.emplace_back (std::make_unique<MacroKnob> (std::make_unique<ShownDevice> (workspace, modulatorRef (number))));
                connect (made.handle());
                addAndMakeVisible (made);
            }
            else
            {
                auto& made = *chips.emplace_back (std::make_unique<SourceChip> (number, m->getName(), colorOf (*m)));
                connect (made);
                content.addAndMakeVisible (made);
            }
        }
    }

    for (auto* m : all)
        if (auto* c = chip (Project::numberOf (m->state)))
        {
            c->setName (m->getName());
            c->setCount (te::getAllParametersBeingModifiedBy (m->edit, *m).size());
            c->setChosen (c->id == chosen);
        }

    refresh();
    resized();
    repaint();
}

void SoundPanel::setChosen (int modulator)
{
    if (auto* c = chip (std::exchange (chosen, modulator))) c->setChosen (false);
    if (auto* c = chip (chosen)) c->setChosen (true);
}

void SoundPanel::refresh()
{
    for (auto& m : macros) m->refresh();

    for (auto& c : chips)
        if (auto* m = findModulator (workspace, c->id))
        {
            const auto reach = reachOf (*m);
            c->setLevel (reach.isEmpty() ? 0.0f : (m->getCurrentValue() - reach.getStart()) / reach.getLength());
        }
}

void SoundPanel::stepPreset (int by)
{
    const auto* device = workspace.scene.device (instrument);
    if (device == nullptr) return;
    const PresetShelf shelf;
    const auto isInstrument = [] (auto& e) { return e.isInstrument; };
    const auto* track = workspace.scene.track (channel);
    const int now = shelf.find (device->type, presetName.toStdString());
    const int next = now >= 0 ? shelf.beside (now, by, isInstrument) : shelf.startFor (device->type, track != nullptr ? track->name : juce::String(), isInstrument);
    if (next < 0) return;
    if (usePreset (workspace, instrument, shelf[next]) && ! workspace.transport.isPlaying() && workspace.onAudition) workspace.onAudition (&shelf[next].preset);
}

void SoundPanel::showTypes()
{
    juce::PopupMenu menu;
    addTypes (menu, [this] (Type type) { addModulator (workspace, channel, type); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (add).withMinimumWidth (180).withStandardItemHeight (24));
}

//==============================================================================
/** Two rows, as long as there are no more than eight: they are read more easily than one long row. */
int SoundPanel::numColumns() const
{
    const int count = (int) macros.size();
    return count <= 2 ? count : juce::jmax (2, (count + 1) / 2);
}

int SoundPanel::idealWidth() const          { return juce::jmax (196, numColumns() * MacroKnob::cellWidth + 2 * DeviceView::margin); }

void SoundPanel::resized()
{
    auto header = getLocalBounds().removeFromTop (DevicePanel::headerHeight).reduced (4, 2);
    after.setBounds (header.removeFromRight (22));
    before.setBounds (header.removeFromRight (22));
    name.setBounds (header.withWidth (juce::jmin (header.getWidth(), name.idealWidth())));

    auto area = getLocalBounds().withTrimmedTop (DevicePanel::headerHeight).reduced (DeviceView::margin);
    const int columns = numColumns();

    for (std::size_t i = 0; i < macros.size(); i += (std::size_t) columns)
    {
        auto row = area.removeFromTop (MacroKnob::cellHeight);
        const int each = row.getWidth() / columns;
        for (std::size_t k = i; k < juce::jmin (macros.size(), i + (std::size_t) columns); ++k) macros[k]->setBounds (row.removeFromLeft (each).withSizeKeepingCentre (MacroKnob::cellWidth, MacroKnob::cellHeight));
    }

    add.setBounds (area.removeFromBottom (size::controlHeight).withWidth (juce::jmin (area.getWidth(), add.idealWidth())));
    area.removeFromBottom (size::gap);
    viewport.setBounds (area);

    // As many beside each other as fit. The first pass finds out whether there has to be room for the bar.
    for (const int width : { area.getWidth(), area.getWidth() - viewport.getScrollBarThickness() })
    {
        int x = 0, y = 0;
        for (auto& c : chips)
        {
            const int wanted = juce::jmin (width, c->idealWidth());
            if (x > 0 && x + wanted > width) { x = 0; y += SourceChip::height + size::gap; }
            c->setBounds (x, y, wanted, SourceChip::height);
            x += wanted + size::gap;
        }

        content.setSize (width, juce::jmax (1, y + (chips.empty() ? 0 : SourceChip::height)));
        if (content.getHeight() <= area.getHeight()) break;
    }
}

void SoundPanel::paint (juce::Graphics& g)
{
    const auto header = getLocalBounds().removeFromTop (DevicePanel::headerHeight);
    g.setColour (color::panel);
    g.fillRect (getLocalBounds().withTrimmedTop (DevicePanel::headerHeight));
    drawRaised (g, header.toFloat(), shade::header, size::radiusSheet, topCorners);

    if (instrument == 0)
    {
        g.setColour (color::text);
        drawText (g, "Macros and movement", TextStyle::strong, header.withTrimmedLeft (DeviceView::margin));
    }

    if (! macros.empty() || ! chips.empty()) return;
    g.setColour (color::text3);
    const auto lines = wrapText ("Nothing moves here yet. Add a macro or an LFO, then drag its name onto any knob.", TextStyle::body, getWidth() - 2 * DeviceView::margin, 4);
    for (int i = 0; i < lines.size(); ++i)
        drawText (g, lines[i], TextStyle::body, { DeviceView::margin, DevicePanel::headerHeight + DeviceView::margin + i * 17, getWidth() - 2 * DeviceView::margin, 17 });
}

void SoundPanel::paintOverChildren (juce::Graphics& g)      { drawSheetCorners (g, getLocalBounds(), color::recess); }
}
