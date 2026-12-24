#include "Picker.h"
#include "ui/devices/plugins/PluginSearchMenu.h"
#include "ui/theme/Surface.h"

/** Where the parts of the picker are, how it is drawn, and its keyboard. */
namespace daw::ui
{
namespace
{
constexpr int margin = 12, headerHeight = 44, footerHeight = 46, placesWidth = 200, chipHeight = 20, mostChipRows = 2;
}

void Picker::placeBeside (juce::Rectangle<int> f, juce::Rectangle<int> keepClear)
{
    from = f;
    clear = keepClear;
    resized();
    if (list.chosenRow() >= 0) list.box().scrollToEnsureRowIsOnscreen (list.chosenRow());
}

void Picker::resized()
{
    // Right of what has to stay in view if there is room for it, and as near to what was clicked as the window allows.
    const auto window = getLocalBounds().reduced (8);
    const int height = juce::jmin (highest, window.getHeight()), width = juce::jmin (widest, window.getWidth());
    const int left = juce::jmax (from.getRight(), clear.getRight()) + 8;
    const int x = juce::jlimit (window.getX(), juce::jmax (window.getX(), window.getRight() - width), left);
    const bool isTight = window.getRight() - left < width && window.getRight() - left >= 620;       // rather narrower than over the tracks
    box = isTight ? juce::Rectangle<int> (left, 0, window.getRight() - left, height) : juce::Rectangle<int> (x, 0, width, height);
    box.setY (juce::jlimit (window.getY(), juce::jmax (window.getY(), window.getBottom() - height), from.getY() - 8));

    auto area = box.reduced (margin, 0);
    auto header = area.removeFromTop (headerHeight);
    cross.setBounds (header.removeFromRight (24).withSizeKeepingCentre (24, 24));
    header.removeFromRight (8);
    search.setBounds (header.removeFromRight (juce::jmin (300, header.getWidth() / 2)).withSizeKeepingCentre (juce::jmin (300, header.getWidth()), 26));

    auto footer = area.removeFromBottom (footerHeight);
    add.setBounds (footer.removeFromRight (juce::jmax (84, add.idealWidth() + 16)).withSizeKeepingCentre (juce::jmax (84, add.idealWidth() + 16), 28));
    footer.removeFromRight (12);
    if (target.isVisible()) target.setBounds (footer.removeFromRight (150).withSizeKeepingCentre (150, size::controlHeight));
    if (target.isVisible()) footer.removeFromRight (70);
    if (save.isVisible()) save.setBounds (footer.removeFromLeft (save.idealWidth()).withSizeKeepingCentre (save.idealWidth(), size::controlHeight));
    if (phrase.isVisible()) phrase.setBounds (footer.removeFromLeft (juce::jmin (footer.getWidth(), phrase.idealWidth())).withSizeKeepingCentre (juce::jmin (footer.getWidth(), phrase.idealWidth()), size::controlHeight));

    places.setVisible (rows.query.device.empty());      // the presets of one device need no kinds
    if (places.isVisible())
    {
        places.setBounds (area.removeFromLeft (placesWidth).withTrimmedBottom (8));
        area.removeFromLeft (margin);
    }
    inputList.setBounds (area);

    const bool hasWords = ! showsInputs() && rows.query.page != SoundRows::Page::samples && rows.query.words().isEmpty() && rows.query.device.empty();
    for (auto* menu : { &feel, &style }) menu->setVisible (hasWords);
    auto line = area.removeFromTop (hasWords ? size::controlHeight : 0);
    style.setBounds (line.removeFromRight (104));
    line.removeFromRight (6);
    feel.setBounds (line.removeFromRight (104));
    line.removeFromRight (12);

    int cx = line.getX(), row = 0;
    for (auto& chip : seconds)
    {
        const int w = chip->idealWidth();
        if (cx + w > line.getRight() && cx > line.getX()) { cx = line.getX(); ++row; }
        chip->setVisible (hasWords && row < mostChipRows);
        chip->setBounds (cx, line.getY() + 1 + row * (chipHeight + 4), w, chipHeight);
        cx += w + size::gap;
    }

    if (hasWords) area.removeFromTop (juce::jmin (row, mostChipRows - 1) * (chipHeight + 4) + 8);
    if (bar.isVisible()) bar.setBounds (area.removeFromBottom (PreviewBar::height));
    list.setBounds (area);
}

void Picker::paint (juce::Graphics& g)
{
    drawFloating (g, box.toFloat(), color::panel);
    auto header = box.reduced (margin, 0).removeFromTop (headerHeight);
    g.setColour (color::text);
    drawText (g, getTitle(), TextStyle::title, header.withRight (search.getX() - 8));

    const auto footer = box.reduced (margin, 0).removeFromBottom (footerHeight);
    drawGroove (g, footer.withHeight (1), 0, 0);
    g.setColour (color::text2);
    if (target.isVisible()) drawText (g, "Goes to", TextStyle::small, footer.withRight (target.getX() - 6).withLeft (target.getX() - 66), juce::Justification::centredRight);

    // What just happened, or what is going on, beside the choices.
    auto said = added;
    if (const auto status = pluginStatus (workspace); status.isNotEmpty()) said = status;
    if (said.isEmpty() && ! phrase.isVisible() && ! save.isVisible() && ! showsInputs()) said = (list.canHear() ? "Up and Down to hear, Enter to " : "Enter to ") + juce::String (goal.isChange() ? "use" : "add") + ", Space plays the song";
    int left = footer.getX();
    for (auto* c : std::initializer_list<juce::Component*> { &phrase, &save }) if (c->isVisible()) left = juce::jmax (left, c->getRight() + 12);
    const int right = target.isVisible() ? target.getX() - 72 : add.getX() - 12;
    g.setColour (added.isNotEmpty() ? color::text : color::text3);
    if (right - left > 60) drawText (g, said, TextStyle::small, footer.withLeft (left).withRight (right));

    if (places.chosen() == emptyTrack)
    {
        g.setColour (color::text2);
        drawText (g, "A track without a sound, for a plugin or for recording", TextStyle::body, list.getBounds().withHeight (60), juce::Justification::centred);
    }
}

void Picker::paintOverChildren (juce::Graphics& g)
{
    g.setColour (color::text2);
    drawIcon (g, Icon::search, search.getBounds().removeFromLeft (28).toFloat(), 13.0f);
}

//==============================================================================
void Picker::mouseDown (const juce::MouseEvent& e)          { if (! box.contains (e.getPosition())) close(); }

void Picker::takeKeyboard()
{
    if (showsInputs() || places.chosen() == emptyTrack) places.grabKeyboardFocus();
    else list.takeKeyboard();
}

bool Picker::pressInSearch (const juce::KeyPress& key)
{
    if (key.getKeyCode() == juce::KeyPress::returnKey)
    {
        // What was typed last may not have reached the list yet.
        if (search.getText() != rows.query.files.words) searchFor (search.getText());
        addChosen (key.getModifiers().isShiftDown());
        return true;
    }

    if (key != juce::KeyPress::downKey && key != juce::KeyPress::upKey) return false;
    list.takeKeyboard();
    if (list.chosen() == nullptr) (void) list.chooseFirst(); else list.step (key == juce::KeyPress::downKey ? 1 : -1);
    return true;
}

/** What nobody here has used. Space, and whatever is pressed with Command or Control, belongs to the song; nothing
    else may reach it while the list is open. */
bool Picker::keyPressed (const juce::KeyPress& key)
{
    const auto mods = key.getModifiers();
    if (key == juce::KeyPress::escapeKey)   { close(); return true; }
    if (key == juce::KeyPress::spaceKey || mods.isCommandDown() || mods.isCtrlDown()) return false;
    if (key == juce::KeyPress::leftKey)     { places.grabKeyboardFocus(); return true; }

    if (showsInputs() && (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)) { inputList.step (key == juce::KeyPress::upKey ? -1 : 1); return true; }
    if (key.getKeyCode() == juce::KeyPress::returnKey) { addChosen (mods.isShiftDown()); return true; }

    // Letters start a search from anywhere.
    if (const auto typed = key.getTextCharacter(); typed > ' ' && typed != 127 && list.isVisible() && ! search.hasKeyboardFocus (true)) list.onType (typed);
    return true;
}
}
