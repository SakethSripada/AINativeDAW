#include "MultibandFace.h"

namespace daw::ui
{
using dsp::multiband::maxBands;

namespace
{
/** The rows of the table that are filled fields, by the setting of a band and what stands before them. */
constexpr std::array<std::pair<std::string_view, const char*>, 10> rows
{{
    { "threshold", "Threshold" }, { "ratio", "Ratio" }, { "lowThreshold", "Low thresh." }, { "lowRatio", "Low ratio" }, { "attack", "Attack" },
    { "release", "Release" }, { "knee", "Knee" }, { "range", "Range" }, { "gain", "Gain" }, { "lowMode", "Quiet sound" }
}};
}

MultibandPanel::MultibandPanel (ShownDevice& d, int b, bool row) : ControlGroup (d), band (b), isRow (row)
{
    addKnobs ({ { idOf ("threshold"), "Threshold" }, { idOf ("ratio"), "Ratio" }, { idOf ("lowThreshold"), isRow ? "Low thresh." : "Threshold" }, { idOf ("lowRatio"), isRow ? "Low ratio" : "Ratio" }, { idOf ("gain"), "Gain" } });
    addSwitch (idOf ("solo"), "Solo");
    addSwitch (idOf ("mute"), "Mute");
    dynamic_cast<ParameterSwitch&> (control (idOf ("solo"))).setOnColor (color::solo);
    dynamic_cast<ParameterSwitch&> (control (idOf ("mute"))).setOnColor (color::mute);
    if (! isRow)
    {
        addKnobs ({ { idOf ("knee"), "Knee" }, { idOf ("range"), "At most" }, { idOf ("attack"), "Attack" }, { idOf ("release"), "Release" } });
        addChoice (idOf ("lowMode"));
        addSwitch (idOf ("sidechain"), "Sidechain");
    }
    for (auto& c : all()) if (auto* k = dynamic_cast<ParameterKnob*> (c.get())) k->setArcColor (knobColor());
    if (isRow) for (auto& c : all()) if (auto* k = dynamic_cast<ParameterKnob*> (c.get())) k->setFaceSize (Knob::Size::medium);
    refresh();
}

void MultibandPanel::refresh()
{
    ControlGroup::refresh();
    const bool hasLow = device.value (idOf ("lowRatio")) > 1.0f;
    setUsed (idOf ("lowThreshold"), hasLow);
    if (! isRow) setUsed (idOf ("lowMode"), hasLow);
}

void MultibandPanel::resized()
{
    if (isRow)
    {
        place (idOf ("solo"), { 0, 8, 50, 22 });
        place (idOf ("mute"), { 0, 36, 50, 22 });
        const int each = (getWidth() - 56) / 5;
        int i = 0;
        for (auto* id : { "threshold", "ratio", "lowThreshold", "lowRatio", "gain" }) place (idOf (id), { 56 + each * i++, 0, each, ParameterKnob::heightFor (Knob::Size::medium) });
        return;
    }

    clearHeadings();
    auto area = getLocalBounds().reduced (10, 8);
    auto top = area.removeFromTop (size::controlHeight).withTrimmedLeft (30);
    place (idOf ("mute"), top.removeFromRight (52));
    top.removeFromRight (size::gap);
    place (idOf ("solo"), top.removeFromRight (50));
    top.removeFromRight (size::gap);
    place (idOf ("sidechain"), top.removeFromRight (80));

    area.removeFromTop (6);
    auto heading = area.removeFromTop (headingHeight);
    const int half = area.getWidth() / 2;
    addHeading ("When it is loud", heading.removeFromLeft (half));
    addHeading ("When it is quiet", heading);
    auto first = area.removeFromTop (ParameterKnob::cellHeight + 4).withTrimmedTop (4);
    placeKnobs (first.removeFromLeft (half).withTrimmedRight (8), { idOf ("threshold"), idOf ("ratio"), idOf ("range") });
    placeKnobs (first.withWidth (first.getWidth() * 2 / 3), { idOf ("lowThreshold"), idOf ("lowRatio") });
    place (idOf ("lowMode"), first.withTrimmedLeft (first.getWidth() * 2 / 3 + 4).withHeight (size::controlHeight).translated (0, 8));

    area.removeFromTop (8);
    placeKnobs (area.removeFromTop (ParameterKnob::cellHeight), { idOf ("attack"), idOf ("release"), idOf ("knee"), idOf ("gain") });
}

void MultibandPanel::paint (juce::Graphics& g)
{
    if (isRow) return;
    g.setColour (juce::Colours::black.withAlpha (0.16f));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), size::radiusGroup);
    ControlGroup::paint (g);

    const juce::Rectangle<int> badge (10, 10, 20, 20);
    drawDot (g, badge.toFloat().getCentre(), 20.0f, knobColor());
    g.setColour (color::ink);
    drawText (g, juce::String (band + 1), TextStyle::strong, badge, juce::Justification::centred);
    g.setColour (color::text);
    drawText (g, "Band " + juce::String (band + 1), TextStyle::strong, { 38, 10, 120, 20 });
}

//==============================================================================
MultibandFace::MultibandFace (std::unique_ptr<ShownDevice> d) : DeviceFace (std::move (d))
{
    addAndMakeVisible (graph);
    addAndMakeVisible (sidechain);
    sidechain.setWords ("Listens to", "This track");
    graph.onBandChosen = [this] { resized(); };
    addKnobs ({ { "amount", "Amount" }, { "input", "Input" }, { "downward", "Loud down" }, { "upward", "Quiet up" }, { "time", "Time" }, { "stereoLink", "Link" }, { "mix", "Mix" } });
    addChoice ("bands", "Bands");
    addChoice ("kind", "Cut by");
    for (int i = 1; i < maxBands; ++i) addSlider ("split" + std::to_string (i), ("Split " + std::to_string (i)).c_str());

    for (int band = 0; band < maxBands; ++band)
    {
        const auto idOf = [band] (std::string_view id) { return MultibandGraph::idOf (band, id); };
        for (auto& [id, name] : rows)
            if (id == "lowMode") addChoice (idOf (id)); else addSlider (idOf (id), "");
        addSwitch (idOf ("sidechain"), "Side");
        addSwitch (idOf ("solo"), "Solo");
        addSwitch (idOf ("mute"), "Mute");
        dynamic_cast<ParameterSwitch&> (control (idOf ("solo"))).setOnColor (color::solo);
        dynamic_cast<ParameterSwitch&> (control (idOf ("mute"))).setOnColor (color::mute);
    }
}

juce::Rectangle<int> MultibandFace::columnOf (int band) const
{
    const int left = 12 + nameWidth, width = 868 - left;
    return juce::Rectangle<int> (left + band * width / maxBands, tableTop, width / maxBands, 0).withHeight (24 + ((int) rows.size() + 1) * rowStep + 8);
}

void MultibandFace::showPanel (Page page)
{
    const int band = graph.currentBand();
    if (band == shownBand && page == shownPage) return;
    shownBand = band;
    shownPage = page;
    ValueControl::finishWheelEdit();                    // a knob that goes away can't end it anymore
    panel = page == Page::full ? nullptr : std::make_unique<MultibandPanel> (device, band, page == Page::docked);
}

void MultibandFace::layOut (Page page, juce::Point<int> size)
{
    showPanel (page);

    if (page == Page::docked)
    {
        const int more = size.y - 300;
        put ("bands", { 8, 36, 110, 22 });
        put ("kind", { 130, 36, 170, 22 });
        putComponent (sidechain, { size.x - 228, 36, 220, 22 });
        putComponent (graph, { 8, 64, size.x - 16, 148 + more });
        putComponent (*panel, { 8, 219 + more, 406, 73 });
        putKnobs ({ 422, 270 + more, size.x - 430, 0 }, Knob::Size::medium, { "amount", "time", "input", "mix" });
        return;
    }

    put ("bands", { 12, 48, 120, 24 });
    put ("kind", { 148, 48, 190, 24 });
    putComponent (sidechain, { 628, 48, 240, 24 });
    if (page == Page::full) return layOutTable();

    putComponent (graph, { 12, 80, 856, 228 });
    putComponent (*panel, { 12, 318, 500, 194 });
    putGroup ({ 522, 318, 346, 194 }, "All bands");
    putKnob ("amount", 582, 480, Knob::Size::hero, 110);
    putKnobs ({ 640, 389, 224, 0 }, Knob::Size::normal, { "input", "time", "stereoLink" });
    putKnobs ({ 640, 467, 224, 0 }, Knob::Size::normal, { "downward", "upward" });
}

void MultibandFace::layOutTable()
{
    const int left = 12 + nameWidth;
    for (int i = 1; i < maxBands; ++i)
        put ("split" + std::to_string (i), { left + (i - 1) * (868 - left) / (maxBands - 1), 82, (868 - left) / (maxBands - 1) - 6, ParameterSlider::height });

    for (int band = 0; band < maxBands; ++band)
    {
        const auto idOf = [band] (std::string_view id) { return MultibandGraph::idOf (band, id); };
        auto column = columnOf (band).reduced (3, 0).withTrimmedTop (24);
        for (auto& [id, name] : rows) put (idOf (id), column.removeFromTop (rowStep).withHeight (id == "lowMode" ? 21 : ParameterSlider::height));
        auto row = column.removeFromTop (rowStep).withTrimmedTop (1);
        const int each = row.getWidth() / 3;
        for (auto* id : { "sidechain", "solo", "mute" }) put (idOf (id), row.removeFromLeft (each).withTrimmedRight (1));
    }

    putGroup ({ 12, 402, 856, 110 }, "All bands");
    putKnobs ({ 12, 480, 856, 0 }, Knob::Size::medium, { "input", "amount", "downward", "upward", "time", "stereoLink" });
}

/** What the chosen band has there counts for all of them. */
bool MultibandFace::isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const
{
    const auto point = id.find ('.');
    return DeviceFace::isOnSimplePage (point == std::string_view::npos ? id : MultibandGraph::idOf (shownBand, id.substr (point + 1)), shown);
}

void MultibandFace::refresh()
{
    DeviceFace::refresh();
    sidechain.refresh();
    if (page() != Page::full && graph.currentBand() != shownBand) resized();            // the chosen one may be gone
    if (panel != nullptr) panel->refresh();

    if (page() != Page::full) return;
    const int used = graph.numBands();
    for (int i = 1; i < maxBands; ++i) setUsed ("split" + std::to_string (i), i < used);
    for (int band = 0; band < maxBands; ++band)
    {
        const bool hasLow = device.value (MultibandGraph::idOf (band, "lowRatio")) > 1.0f;
        for (auto& [id, name] : rows) setUsed (MultibandGraph::idOf (band, id), band < used && (hasLow || (id != "lowThreshold" && id != "lowMode")));
        for (auto* id : { "sidechain", "solo", "mute" }) setUsed (MultibandGraph::idOf (band, id), band < used);
    }
}

void MultibandFace::paint (juce::Graphics& g)
{
    DeviceFace::paint (g);
    if (page() != Page::full) return;

    // The heads of the columns, and the names of the rows before them.
    for (int band = 0; band < maxBands; ++band)
    {
        const bool isUsed = band < graph.numBands();
        const auto column = columnOf (band).translated (0, -windowTop);
        g.setColour (juce::Colours::black.withAlpha (isUsed ? 0.18f : 0.08f));
        g.fillRoundedRectangle (column.toFloat().reduced (1.0f, 0.0f), size::radiusGroup);
        const auto badge = column.withHeight (22).withSizeKeepingCentre (16, 16);
        drawDot (g, badge.toFloat().getCentre(), 16.0f, isUsed ? MultibandGraph::colorOf (band) : color::control);
        g.setColour (isUsed ? color::ink : color::text3);
        drawText (g, juce::String (band + 1), TextStyle::smallStrong, badge, juce::Justification::centred);
    }

    g.setColour (color::text2);
    auto names = juce::Rectangle<int> (12, tableTop - windowTop + 24, nameWidth - 4, 0);
    drawText (g, "Splits", TextStyle::small, { 12, 82 - windowTop, nameWidth, ParameterSlider::height });
    for (auto& [id, name] : rows) { drawText (g, name, TextStyle::small, names.withHeight (ParameterSlider::height)); names.translate (0, rowStep); }
}
}
