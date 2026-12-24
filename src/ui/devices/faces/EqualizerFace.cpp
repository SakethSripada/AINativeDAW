#include "EqualizerFace.h"

namespace daw::ui
{
EqualizerFace::EqualizerFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    for (auto* c : std::initializer_list<juce::Component*> { &graph, &tabs, &previous, &next, &another, &rangeChoice, &compare }) addAndMakeVisible (c);
    graph.onBandChosen = [this] { showCard(); };        // at once, since a turn of the wheel goes on to the card
    graph.onWheel = [this] (auto& e, auto& details) { if (card != nullptr) card->wheel (e, details); };
    tabs.onChoose = [this] (int band) { graph.setCurrentBand (band); };
    tabs.onAdd = another.onClick = [this] { graph.addBand(); };
    previous.onClick = [this] { go (-1); };
    next.onClick = [this] { go (1); };

    addChoice ("phase", "Quality");
    addChoice ("linearPhaseLength");
    dynamic_cast<ParameterChoice&> (control ("phase")).setLabelWidth (52);
    addSlider ("gainScale", "All gains");
    addKnobs ({ { "mix", "Mix" } });

    const juce::String plusMinus = juce::CharPointer_UTF8 ("\xc2\xb1");
    rangeChoice.setItems ({ { 6, plusMinus + "6 dB" }, { 12, plusMinus + "12 dB" }, { 18, plusMinus + "18 dB" }, { 30, plusMinus + "30 dB" } });
    rangeChoice.setSelected (graph.decibelRange());
    rangeChoice.onChange = [this] (int range) { graph.setDecibelRange (range); };
    compare.onChange = [this] (int number)
    {
        juce::Colour ofTrack;
        for (auto& t : device.workspace.scene.trackList())
            for (auto& other : device.workspace.scene.devicesOn (t.number)) if (other.number == number) ofTrack = t.color;
        graph.spectrum().compareWith (juce::jmax (0, number), ofTrack);
        graph.repaint();
    };
    updateComparable();
    showCard();
}

/** What each band has on the simple page counts for all of them, whichever is shown. */
bool EqualizerFace::isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const
{
    const auto point = id.find ('.');
    if (point == std::string_view::npos) return DeviceFace::isOnSimplePage (id, shown);
    constexpr std::array onCard { "on", "type", "freq", "gain", "q", "dynamicRange", "solo" };
    return std::ranges::count (onCard, id.substr (point + 1)) > 0;
}

void EqualizerFace::go (int by)
{
    const auto used = graph.usedBands();
    if (used.empty()) return;
    const int count = (int) used.size(), now = (int) (std::ranges::find (used, graph.currentBand()) - used.begin());
    graph.setCurrentBand (used[(std::size_t) (now == count ? 0 : (now + by + count) % count)]);
}

/** Other tracks that have an equalizer: it is what sends their spectrum. */
void EqualizerFace::updateComparable()
{
    const auto& scene = device.workspace.scene;
    std::vector<int> found;
    std::vector<Dropdown::Item> items { { -1, "Input behind it" } };

    for (auto& t : scene.trackList())
        for (auto& d : scene.devicesOn (t.number))
            if (d.type == "eq" && d.number != device.number)
            {
                items.push_back ({ d.number, t.name, t.color, found.empty() });
                found.push_back (d.number);
                break;
            }

    if (found == comparable && compare.getSelected() != 0) return;
    comparable = found;
    auto& sound = graph.spectrum();
    if (std::ranges::count (found, sound.comparedDevice()) == 0) sound.compareWith (0);
    compare.setItems (std::move (items));
    compare.setSelected (sound.comparedDevice() != 0 ? sound.comparedDevice() : -1);
}

/** Made anew for each band, because a control belongs to one setting. */
void EqualizerFace::showCard()
{
    if ((card != nullptr ? card->band : -1) == graph.currentBand()) return;
    ValueControl::finishWheelEdit();                    // a knob that goes away can't end it anymore
    card.reset();
    if (graph.currentBand() >= 0)
    {
        card = std::make_unique<EqBandCard> (device, graph.currentBand());
        addAndMakeVisible (*card, 0);                   // the tabs and arrows, which stay, stand on it
        card->setPage (page());
    }
    if (getWidth() > 0) resized();
}

void EqualizerFace::layOut (Page page, juce::Point<int> size)
{
    const bool isDocked = page == Page::docked;
    const int more = isDocked ? size.y - 300 : 0;
    graph.setSmall (isDocked);
    if (isDocked) putComponent (graph, { 8, 38, size.x - 16, 172 + more });
    else          putComponent (graph, { 12, 48, 796, page == Page::simple ? 324 : 258 });

    const juce::Rectangle<int> area = isDocked ? juce::Rectangle<int> (8, 218 + more, size.x - 16, 74)
                                    : page == Page::simple ? juce::Rectangle<int> (12, 382, 796, 82) : juce::Rectangle<int> (12, 316, 540, 146);
    putGroup (area, "");
    if (card != nullptr)
    {
        card->setPage (page);
        putComponent (*card, area);
    }
    cardArea = area.translated (0, isDocked ? -dockedTop : -windowTop);

    if (isDocked)
    {
        putKnob ("mix", size.x - 44, 271 + more, Knob::Size::medium, 66);
        return;
    }

    if (page == Page::simple)
    {
        if (card != nullptr)
        {
            putComponent (previous, { 24, 432, 22, 22 });
            putComponent (next, { 122, 432, 22, 22 });
        }
        putComponent (another, { 744, 412, 60, 24 });
        return;
    }

    putComponent (tabs, { 20, 321, 524, 20 });
    putGroup ({ 562, 316, 246, 146 }, "Whole equalizer");
    put ("phase", { 572, 344, 156, 22 });
    put ("linearPhaseLength", { 732, 344, 66, 22 });
    putComponent (rangeChoice, { 660, 372, 138, 22 });
    putComponent (compare, { 660, 400, 138, 22 });
    put ("gainScale", { 572, 432, 226, ParameterSlider::height });
}

void EqualizerFace::refresh()
{
    updateComparable();
    graph.refresh();                                    // may choose another band
    DeviceFace::refresh();
    setUsed ("linearPhaseLength", device.isOn ("phase"));

    const auto used = graph.usedBands();
    tabs.show (used, graph.currentBand());
    another.setEnabled ((int) used.size() < dsp::eq::numBands);
    if (card == nullptr) return;
    card->setPlace ((int) (std::ranges::find (used, card->band) - used.begin()) + 1, (int) used.size());
    card->refresh();
}

void EqualizerFace::paint (juce::Graphics& g)
{
    DeviceFace::paint (g);
    g.setColour (color::text2);
    if (card == nullptr) drawText (g, "Double-click the graph to add a band", TextStyle::body, cardArea, juce::Justification::centred);
    if (page() != Page::full) return;

    const auto label = [&] (const char* text, juce::Component& c) { drawText (g, text, TextStyle::body, c.getBounds().withX (572).withWidth (84)); };
    label ("Range", rangeChoice);
    label ("Compare with", compare);
}
}
