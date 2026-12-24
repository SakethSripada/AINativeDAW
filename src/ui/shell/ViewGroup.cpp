#include "ViewGroup.h"
#include "ui/shell/LayoutMenu.h"

namespace daw::ui
{
ViewGroup::ViewGroup (Views& v, Host h) : views (v), host (std::move (h))
{
    setOpaque (true);
    for (auto* c : std::initializer_list<juce::Component*> { &strip, &title, &maximize, &fold }) addChildComponent (c);

    strip.onChange = [this] (int i) { host.choose (viewAt (i)); };
    strip.onDoubleClick = [this] (int i) { toggleMaximized (viewAt (i)); };
    strip.onMenu = [this] (int i) { showMenu (viewAt (i)); };
    strip.onDrag = [this] (int i, const juce::MouseEvent& e) { host.drag (viewAt (i), i < 0, e); };
    strip.onDrop = [this] { host.drop(); };
    maximize.onClick = [this] { toggleMaximized (front()); };
    fold.onClick = [this] { views.fold (front(), ! isFolded); };
}

bool ViewGroup::holds (View v) const        { return node.contains (v); }

void ViewGroup::show (const layout::Node& n, const layout::Placed& placed)
{
    node = n;
    isFolded = placed.isFolded;
    isUpright = placed.isUpright;

    const bool hasTabs = tabsHeight() > 0, hasRow = hasTabs && ! (isFolded && isUpright);
    strip.setVisible (hasTabs);
    maximize.setVisible (hasRow && ! isFolded);
    fold.setVisible (hasRow && ! holds (View::song) && ! views.isMaximized());
    maximize.setTooltip (views.isMaximized() ? "Restore\tEsc" : "Maximize\tDouble click");
    fold.setIcon (! isUpright ? Icon::panelBottom : placed.area.getCentreX() < views.area().getCentreX() ? Icon::panelLeft : Icon::panelRight);
    fold.setTooltip (isFolded ? "Show the view" : "Fold to its tabs");

    if (! isFolded)
    {
        auto& pane = *views.pane (front());
        pane.onCaptionChanged = [this] { resized(); repaint (captionArea()); };
        addAndMakeVisible (pane);
        pane.toBack();
    }

    updateTitles();
    resized();
    repaint();
}

void ViewGroup::updateTitles()
{
    std::vector<TabStrip::Tab> tabs;
    juce::StringArray names;
    for (auto v : node.views)
    {
        tabs.push_back ({ Views::iconOf (v), views.title (v), shortcutText (Views::actionOf (v)) });
        names.add (views.title (v));
    }

    setTitle (names.joinIntoString (", "));
    strip.setTitle (getTitle());
    strip.setTabs (std::move (tabs), ! isFolded ? TabStrip::Form::row : isUpright ? TabStrip::Form::foldedColumn : TabStrip::Form::foldedRow);
    strip.setSelected (node.current);
}

void ViewGroup::toggleMaximized (View v)    { views.maximize (v, ! views.isMaximized()); }

void ViewGroup::showMenu (View v)
{
    layoutmenu::forView (views, v).showMenuAsync (juce::PopupMenu::Options().withMousePosition().withStandardItemHeight (24));
}

//==============================================================================
void ViewGroup::place (juce::Rectangle<int> area, bool shouldGlide)
{
    if (area == goal && shouldGlide) return;
    goal = area;
    const auto from = getBounds();
    shouldGlide = shouldGlide && ! motion::isReduced && isVisible() && ! from.isEmpty();
    contentSize = shouldGlide ? juce::Point<int> (juce::jmax (from.getWidth(), area.getWidth()), juce::jmax (from.getHeight(), area.getHeight()))
                              : juce::Point<int> (area.getWidth(), area.getHeight());

    const int edges[] { area.getX(), area.getY(), area.getRight(), area.getBottom() };
    for (std::size_t i = 0; i < 4; ++i) if (shouldGlide) sides[i].to (edges[i], motion::time::panel); else sides[i].jump (edges[i]);
    if (shouldGlide) return resized();
    setBounds (area);
    resized();
}

void ViewGroup::step (double seconds)
{
    bool isMoving = false;
    for (auto& s : sides) isMoving = s.step (seconds, 0.5) || isMoving;
    if (! isMoving && getBounds() == goal) return;
    if (! isMoving) return place (goal, false);

    const auto at = [this] (std::size_t i) { return juce::roundToInt (sides[i].value()); };
    setBounds (juce::Rectangle<int>::leftTopRightBottom (at (0), at (1), juce::jmax (at (0), at (2)), juce::jmax (at (1), at (3))));
}

void ViewGroup::resized()
{
    if (node.views.empty()) return;

    if (isFolded && isUpright) strip.setBounds (getLocalBounds());
    else
    {
        auto top = getLocalBounds().removeFromTop (tabsHeight());
        top.removeFromRight (6);
        for (auto* b : { &fold, &maximize }) if (b->isVisible()) b->setBounds (top.removeFromRight (24).withSizeKeepingCentre (24, size::controlHeight));

        // The caption gets what is free. Without one, all of it is there to drag the group by.
        const bool hasCaption = ! isFolded && views.pane (front())->caption().has_value();
        strip.setBounds (hasCaption ? top.withWidth (juce::jmin (top.getWidth(), strip.idealWidth())) : top);
    }

    title.setVisible (! isFolded && (tabsHeight() == 0 || views.pane (front())->caption().has_value()));
    if (isFolded) return;
    auto& pane = *views.pane (front());
    pane.setBounds (0, tabsHeight(), contentSize.x, juce::jmax (0, contentSize.y - tabsHeight()));
    title.setBounds (tabsHeight() == 0 ? pane.titleArea() : captionArea());
}

juce::Rectangle<int> ViewGroup::captionArea() const
{
    const int left = strip.getRight() + 12;
    return { left, 0, juce::jmax (0, (maximize.isVisible() ? maximize.getX() - 6 : getWidth()) - left), tabsHeight() };
}

void ViewGroup::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    const auto caption = isFolded ? std::nullopt : views.pane (front())->caption();
    auto area = captionArea();
    if (! caption || area.getWidth() < 80 || tabsHeight() == 0) return;

    fillRounded (g, area.removeFromLeft (9).withSizeKeepingCentre (9, 9).toFloat(), caption->color, size::radiusNote);
    area.removeFromLeft (6);
    g.setColour (color::text);
    drawText (g, caption->name, TextStyle::strong, area.removeFromLeft (juce::jmin (area.getWidth(), juce::roundToInt (textWidth (caption->name, TextStyle::strong)) + 12)));
    g.setColour (color::text2);
    drawText (g, caption->detail, TextStyle::body, area);
}

//==============================================================================
void ViewGroup::TitleHandle::mouseDown (const juce::MouseEvent& e)
{
    isDragging = false;
    if (e.mods.isPopupMenu()) group.showMenu (group.front()); else group.host.choose (group.front());
}

void ViewGroup::TitleHandle::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || (! isDragging && e.getDistanceFromDragStart() < TabStrip::startOfDrag)) return;
    isDragging = true;
    group.host.drag (group.front(), true, e);
}

void ViewGroup::TitleHandle::mouseUp (const juce::MouseEvent&)              { if (std::exchange (isDragging, false)) group.host.drop(); }
void ViewGroup::TitleHandle::mouseDoubleClick (const juce::MouseEvent&)     { group.toggleMaximized (group.front()); }

Hint ViewGroup::TitleHandle::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    return { group.views.title (group.front()), { { "Drag", "Move" }, { "Double click", "Maximize" }, { "Right click", "Menu" } } };
}
}
