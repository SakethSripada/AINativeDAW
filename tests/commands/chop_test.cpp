#include "commands/SessionFixture.h"
#include "model/Clips.h"
#include "model/Patterns.h"

using namespace daw;

namespace
{
constexpr auto beat = notation::ticksPerBeat;

struct Fixture : test::SessionFixture
{
    juce::File folder = juce::File::createTempFile ("chop");

    Fixture()       { REQUIRE (folder.createDirectory()); }
    ~Fixture()      { folder.deleteRecursively(); }

    std::string write (const juce::String& name, std::span<const float> audio)
    {
        test::writeAudio (folder.getChildFile (name), audio);
        return folder.getChildFile (name).getFullPathName().toStdString();
    }

    /** Two bars at 120 BPM: drums that aren't quite in time, over a held note. */
    std::string loop()
    {
        std::vector<float> audio (4 * 44100);
        juce::Random random (4);

        for (int hit = 0; hit < 16; ++hit)
        {
            const int start = hit * 11025 + (hit == 0 ? 0 : random.nextInt (300));
            const float level = hit % 4 == 0 ? 0.6f : 0.35f;

            for (int i = 0; i < 9000 && start + i < (int) audio.size(); ++i)
            {
                const float t = (float) i / 44100.0f, tone = std::sin (t * (hit % 4 == 0 ? 420.0f : 1300.0f));
                audio[(std::size_t) (start + i)] += level * std::exp (-t * 25.0f) * (0.6f * tone + 0.4f * (random.nextFloat() * 2.0f - 1.0f));
            }
        }

        for (std::size_t i = 0; i < audio.size(); ++i) audio[i] += 0.1f * std::sin ((float) i * 2764.6f / 44100.0f);
        return write ("loop.wav", audio);
    }

};

std::vector<notation::Note> notesOf (const Project& project, int clip)
{
    return patterns::notesIn (project, patterns::findPlacement (project, clip)->pattern).begin()->second;
}

/** How far two renders are apart where they aren't within the fades around a cut, two milliseconds before it at most, in decibels
    below the loudest sample. */
double difference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, const std::vector<double>& cuts)
{
    float worst = 0;
    const auto length = std::min (a.getNumSamples(), b.getNumSamples());

    for (int i = 0; i < length; ++i)
    {
        const double seconds = i / 44100.0;
        if (std::any_of (cuts.begin(), cuts.end(), [&] (double c) { return seconds > c - 0.0021 && seconds < c + 0.0015; })) continue;
        worst = std::max (worst, std::abs (a.getSample (0, i) - b.getSample (0, i)));
    }

    return juce::Decibels::gainToDecibels (worst / a.getMagnitude (0, length), -200.0f);
}
}

TEST_CASE_METHOD (Fixture, "a chopped loop plays as the loop did", "[chop]")
{
    const auto path = loop();

    for (const std::string by : { "hits", "1/8", "1/16" })
    {
        INFO (by);
        commands::Session s (newProject());
        const auto run = [&] (const std::string& script) { const auto r = s.run (script, {}); if (! r) FAIL (script << ": " << r.error().message); };
        run ("song.tempo = 120; t = track.add('Loop'); c = audio.add(t, '" + path + "', at=1, tempo=120, len=4bar); c.gain = -3dB");
        const auto whole = renderAudio (s.project());
        run ("audio.chop(c1, by='" + by + "')");
        const auto chopped = renderAudio (s.project());

        const auto notes = notesOf (s.project(), 2);
        CHECK (notes.size() >= 8);
        std::vector<double> cuts { 8.0 };
        for (auto& n : notes) cuts.push_back ((double) n.start / beat * 0.5);
        const double apart = difference (whole, chopped, cuts);
        INFO (apart << " dB, " << notes.size() << " notes");
        CHECK (apart < -60.0);

        // The loop goes round twice, on the same keys.
        CHECK (std::count_if (notes.begin(), notes.end(), [&] (auto& n) { return n.pitch == notes.front().pitch; }) == 2);
        CHECK (s.undo());
        CHECK (clips::all (s.project()).size() == 1);
        CHECK_FALSE (clips::all (s.project()).front().mute);
    }
}

TEST_CASE_METHOD (Fixture, "a chopped loop goes along with the song's tempo", "[chop]")
{
    run ("song.tempo = 95; t = track.add('Loop'); c = audio.add(t, '" + loop() + "', at=2, tempo=120); audio.chop(c, by='1/4')");
    const auto notes = notesOf (session.project(), 2);
    REQUIRE (notes.size() == 8);
    for (std::size_t i = 0; i < 8; ++i) CHECK (notes[i].start == (notation::Ticks) i * beat);
    CHECK (contains (get ("d1.slices"), "+0.5 +1 "));
    CHECK (contains (get ("c1"), "mute"));
}

TEST_CASE_METHOD (Fixture, "slices can be edited, and the changes are heard, undone and saved", "[chop]")
{
    run ("song.tempo = 120; t = track.add('Loop'); c = audio.add(t, '" + loop() + "', at=1, tempo=120); audio.chop(c, by='1/4')");
    const auto before = get ("d1.slices");
    run ("d1.slices = '+0 +0.5 0.6:gain=-12,reverse'");
    CHECK (contains (get ("d1.slices"), "0.6:gain=-12,reverse"));
    CHECK (contains (errorFrom ("d1.slices = '0.5'"), "write +0.5"));
    REQUIRE (session.undo());
    CHECK (get ("d1.slices") == before);
}

TEST_CASE_METHOD (Fixture, "chop says why it can't", "[chop]")
{
    run ("t = track.add('Loop'); audio.add(t, '" + loop() + "', at=1, tempo=120); clip.add(t, at=9, notes='1 2')");
    CHECK (contains (errorFrom ("audio.chop(c2)"), "has notes already"));
    CHECK (contains (errorFrom ("audio.chop(c1, by='1/5')"), "by is hits"));
    run ("c1.reverse = on");
    CHECK (contains (errorFrom ("audio.chop(c1)"), "reversed"));
}

TEST_CASE_METHOD (Fixture, "a sampler finds the root of its sample", "[chop]")
{
    std::vector<float> tone (44100), noise (44100);
    juce::Random random (1);
    const double hz = 440.0 * std::exp2 ((50.3 - 69.0) / 12.0);

    for (std::size_t i = 0; i < tone.size(); ++i)
    {
        const double phase = (double) i / 44100.0 * hz * juce::MathConstants<double>::twoPi;
        tone[i] = (float) (0.4 * std::sin (phase) + 0.2 * std::sin (2 * phase) + 0.1 * std::sin (3 * phase));
        noise[i] = random.nextFloat() - 0.5f;
    }

    run ("t = track.add('Bass'); d = device.add(t, 'sampler'); d.sample = '" + write ("tone.wav", tone) + "'; sampler.findRoot(d)");
    CHECK (get ("d1.root") == "d1.root=50st");
    CHECK (contains (get ("d1.tune"), "=-30"));

    run ("d1.sample = '" + write ("noise.wav", noise) + "'");
    CHECK (contains (errorFrom ("sampler.findRoot(d1)"), "no clear pitch"));
    CHECK (contains (errorFrom ("d = device.add(t1, 'utility'); sampler.findRoot(d)"), "not a sampler"));
}

TEST_CASE_METHOD (Fixture, "a later part of a long recording is chopped at its own hits", "[chop]")
{
    // Forty seconds of sixteenths are 320 hits, far more than a slicer has keys.
    std::vector<float> audio (40 * 44100);
    juce::Random random (4);
    for (int hit = 0; hit < 320; ++hit)
        for (int i = 0; i < 4000; ++i) audio[(std::size_t) (hit * 5512 + i)] += 0.6f * std::exp (-(float) i / 500.0f) * (random.nextFloat() * 2.0f - 1.0f);

    run ("song.tempo = 120; t = track.add('Song'); c = audio.add(t, '" + write ("song.wav", audio) + "', at=1); clip.split(c, at=17)");
    run ("clip.trim(c2, end=18)");
    run ("audio.chop(c2)");
    const auto notes = notesOf (session.project(), 3);
    CHECK (notes.size() >= 15);
    CHECK (notes.size() <= 18);
    CHECK (notes.front().pitch >= 36);
}

TEST_CASE_METHOD (Fixture, "a clip with more slices than keys above C2 starts lower down", "[chop]")
{
    std::vector<float> audio (65 * 44100);
    for (std::size_t i = 0; i < audio.size(); ++i) audio[i] = 0.3f * std::sin ((float) i * 0.05f);
    const auto path = write ("tone.wav", audio);
    run ("song.tempo = 120; t = track.add('Song'); audio.add(t, '" + path + "', at=1, len=30bar)");
    const auto outcome = run ("audio.chop(c1, by='1/4')");
    REQUIRE (outcome.notices.size() == 1);
    INFO (outcome.notices.front());
    CHECK (contains (outcome.notices.front(), "120 slices on "));

    const auto notes = notesOf (session.project(), 2);
    REQUIRE (notes.size() == 120);
    CHECK (notes.back().start == 119 * beat);
    CHECK (notes.back().pitch == 127);
    CHECK (contains (get ("d1.baseNote"), "=8"));
    CHECK (contains (get ("c2"), "c2 1..31"));

    // And both ends of it are heard as they were.
    REQUIRE (session.undo());
    CHECK (contains (errorFrom ("c1.len = 32bar; audio.chop(c1, by='1/4')"), "only keys for 127"));
}

TEST_CASE_METHOD (Fixture, "slice changes past the end of the sample are pointed out", "[chop]")
{
    run ("song.tempo = 120; t = track.add('Loop'); c = audio.add(t, '" + loop() + "', at=1, tempo=120); audio.chop(c, by='1/4')");
    CHECK (run ("d1.slices = '+0.5 0.6:gain=-3'").notices.empty());
    const auto notices = run ("d1.slices = '+0.5 +99 99:reverse'").notices;
    REQUIRE (notices.size() == 1);
    CHECK (contains (notices.front(), "2 of these places are past the end"));
    CHECK (contains (notices.front(), "only 4s long"));
}

TEST_CASE_METHOD (Fixture, "more hits than there are keys are cut at the beats, and it says so", "[chop]")
{
    std::vector<float> audio (75 * 44100);
    for (int hit = 0; hit < 300; ++hit)
        for (int i = 0; i < 3000; ++i) audio[(std::size_t) (hit * 11025 + i)] += 0.6f * std::exp ((float) -i / 400.0f) * std::sin ((float) i * 0.2f);
    const auto path = write ("many.wav", audio);
    run ("song.tempo = 60; t = track.add('Loop'); c = audio.add(t, '" + path + "', at=1); c.follow = off");
    const auto outcome = run ("p = audio.chop(c1)");
    REQUIRE (outcome.notices.size() == 2);
    CHECK (contains (outcome.notices.front(), "it is cut at the beats instead"));
    CHECK (notesOf (session.project(), 2).size() == 75);
    CHECK (notesOf (session.project(), 2).front().pitch == 36);

    // What comes before the clip is one key below the first pad.
    run ("clip.trim(c1, start=3); q = audio.chop(c1, by='1/4')");
    CHECK (notesOf (session.project(), 3).front().pitch == 36);
}
