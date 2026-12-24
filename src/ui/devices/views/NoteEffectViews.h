#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/ArpSteps.h"
#include "ui/devices/displays/NotesDisplay.h"

namespace daw::ui
{
/** What the views of note effects share: a picture of their notes and the choice of a key. */
class NoteEffectView : public DeviceView
{
public:
    void refresh() override;

protected:
    NoteEffectView (std::unique_ptr<ShownDevice>, std::vector<commands::PlayedNote> example, double beats);

    NotesDisplay notes;

    void addKey();
    void placeKey (juce::Rectangle<int> row);

    /** The device's own key counts only where the song has none, or isn't followed. */
    void setKeyUsed (bool isKeyUsed);
};

class ArpView final : public NoteEffectView
{
public:
    explicit ArpView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 720; }
    void refresh() override;
    void resized() override;

private:
    ArpSteps steps { device };
};

class ChordView final : public NoteEffectView
{
public:
    explicit ChordView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 600; }
    void refresh() override;
    void resized() override;
};

/** The twelve notes and where each of them goes. */
class ScaleDisplay final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

    void refresh() override;

private:
    juce::String key;

    void draw (juce::Graphics&) override;
};

class ScaleView final : public NoteEffectView
{
public:
    explicit ScaleView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 420; }
    void refresh() override;
    void resized() override;

private:
    ScaleDisplay map { device };
};

class HumanizeView final : public NoteEffectView
{
public:
    explicit HumanizeView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 420; }
    void resized() override;
};

class NoteEchoView final : public NoteEffectView
{
public:
    explicit NoteEchoView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 440; }
    void refresh() override;
    void resized() override;
};
}
