#include "commands/SessionFixture.h"
#include "commands/TrackSound.h"
#include "library/Catalog.h"
#include "model/Patterns.h"

using namespace daw;
using namespace daw::commands;

namespace
{
struct Beat : test::SessionFixture
{
    int parentOf (int track) const
    {
        const auto* parent = session.project().track (track)->getParentTrack();
        return parent != nullptr ? Project::numberOf (parent->state) : 0;
    }

    std::string name (int track) const      { return session.project().nameOf ({ Kind::track, track }); }

    static float difference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        float most = 0;
        for (int c = 0; c < std::min (a.getNumChannels(), b.getNumChannels()); ++c)
            for (int i = 0; i < std::min (a.getNumSamples(), b.getNumSamples()); ++i) most = std::max (most, std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return most;
    }
};
}

TEST_CASE_METHOD (Beat, "a drum added to a single drum makes a beat of two that sounds as before", "[sounds][drums]")
{
    run ("k = sound.add('Clean Kick'); clip.add(k, at=1, len=2bar, loop=1bar, notes='1 2.5 3')");
    const auto before = state();
    const auto heard = renderAudio (session.project());
    REQUIRE (heard.getMagnitude (0, heard.getNumSamples()) > 0.05f);

    const auto done = run ("s = drum.add(t1, 'Crack Snare')");
    const int snare = done.bindings.at ("s").number, group = parentOf (snare);
    REQUIRE (group != 0);
    CHECK (parentOf (1) == group);
    CHECK (name (group) == "Kick");
    CHECK (name (1) == "Clean Kick");
    CHECK (name (snare) == "Snare");
    CHECK (kindOf (session.project(), *session.project().track (group)) == TrackKind::drums);

    // The clip is the beat of both now.
    const auto pattern = patterns::all (session.project()).front();
    CHECK (Project::numberOf (patterns::ownerOf (session.project(), pattern)->state) == group);
    CHECK (difference (heard, renderAudio (session.project())) < 1.0e-4f);

    // Another one joins them, whether the group is named or one of its drums.
    const auto more = run ("a = drum.add(t1, 'Crisp Hat'); b = drum.add(t" + std::to_string (group) + ", 'Tight Clap')");
    CHECK (parentOf (more.bindings.at ("a").number) == group);
    CHECK (parentOf (more.bindings.at ("b").number) == group);
    CHECK (parentOf (group) == 0);

    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (state() == before);
}

TEST_CASE_METHOD (Beat, "an empty drum waits for its sample, and only drums take drums", "[sounds][drums]")
{
    run ("k = sound.add('Clean Kick')");
    const auto done = run ("s = drum.add(t1, name='Vinyl'); device.add(s, 'sampler')");
    const int added = done.bindings.at ("s").number;
    CHECK (name (added) == "Vinyl");
    CHECK (kindOf (session.project(), *session.project().track (parentOf (added))) == TrackKind::drums);

    const auto bass = run ("b = sound.add('Clean 808')").bindings.at ("b").toString();
    CHECK (contains (errorFrom ("drum.add(" + bass + ", 'Crack Snare')"), "doesn't play drums"));
}

TEST_CASE_METHOD (Beat, "a drum added to a recorded kit leaves its beat as it was, and another kit keeps every hit", "[sounds][drums][sampled]")
{
    if (! library::Catalog::get().find ("starter-drums/Starter Kit")) SKIP ("no sound pack is installed");
    run ("k = sound.add('starter-drums/Starter Kit'); clip.add(k, at=1, len=2bar, loop=1bar, notes='C2@1 F#2@1.5 D2@2 F#2@2.5 C2@3 D2@4')");
    const auto notes = [&] { return patterns::all (session.project()).front().createCopy(); };
    const auto written = notes();
    const auto heard = renderAudio (session.project());
    REQUIRE (heard.getMagnitude (0, heard.getNumSamples()) > 0.02f);

    // Hits vary from one time to the next as a drummer's do, so what is compared is which are played and how loud all is.
    const auto loudness = [] (const juce::AudioBuffer<float>& audio) { return audio.getRMSLevel (0, 0, audio.getNumSamples()); };
    const auto hits = [&]
    {
        std::vector<std::pair<int, double>> all;
        for (auto& e : render (session.project())) all.emplace_back (e.pitch, e.seconds);
        return all;
    };

    const auto played = hits();
    CHECK (played.size() == 12);
    run ("s = drum.add(t1, 'Crack Snare')");
    CHECK (hits() == played);
    CHECK (std::abs (loudness (renderAudio (session.project())) / loudness (heard) - 1.0f) < 0.1f);
    REQUIRE (session.undo());

    if (library::Catalog::get().find ("core-drums/Studio Kit"))
    {
        run ("sound.use('core-drums/Studio Kit', on=t1)");
        CHECK (notes().isEquivalentTo (written));
        CHECK (difference (heard, renderAudio (session.project())) > 0.01f);
    }
}
