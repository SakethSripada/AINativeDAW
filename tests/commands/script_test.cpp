#include "commands/Script.h"
#include <catch2/catch_test_macros.hpp>
#include <random>

using namespace daw::script;

TEST_CASE ("scripts split into calls and assignments", "[script]")
{
    const auto parsed = parse ("## drums\n"
                               "k = track.add('Kick', after=t2)   \n"
                               "# a comment, with a (bracket\n"
                               "clip.add(k, at=5.3, len=4bar,\n"
                               "         notes='1 2 | 3; Hat: 4')\n"
                               "\"Lead Vox\".vol -= 2dB; tracks(name~'hat', vol>-6).vol = -4\n"
                               "clip.copy([c1, c2], to=5)");
    if (! parsed) FAIL (parsed.error().message);
    REQUIRE (parsed->size() == 5);

    const auto& add = (*parsed)[0];
    CHECK (add.binding == "k");
    CHECK (add.command == "track.add");
    CHECK (add.group == "drums");
    CHECK (add.arguments[0].value.type == Expression::Type::text);
    CHECK (add.arguments[1].name == "after");

    const auto& clip = (*parsed)[1];
    CHECK (clip.line == 4);
    CHECK (clip.arguments[1].value.text == "5.3");
    CHECK (clip.arguments[3].value.text == "1 2 | 3; Hat: 4");

    CHECK ((*parsed)[2].target.object == "Lead Vox");
    CHECK ((*parsed)[2].operation == '-');
    CHECK ((*parsed)[2].line == 6);
    CHECK ((*parsed)[3].target.isSelection);
    CHECK ((*parsed)[3].target.filter == "name~'hat', vol>-6");
    CHECK ((*parsed)[4].arguments[0].value.items.size() == 2);
}

TEST_CASE ("script errors list every bad line", "[script]")
{
    const auto parsed = parse ("t1.vol = -4\ntrack.add('Kick'\nt1.vol\nt1.vol = a b");
    REQUIRE (! parsed);
    const auto& message = parsed.error().message;
    CHECK (message.find ("line 2") != std::string::npos);
    CHECK (message.find ("never closed") != std::string::npos);
    CHECK (message.find ("line 1") == std::string::npos);
}

TEST_CASE ("lists nested without end are an error", "[script]")
{
    const auto parsed = parse ("k = track.add(" + std::string (30000, '[') + std::string (30000, ']') + ")");
    REQUIRE (! parsed);
    CHECK (parsed.error().message.find ("nested too deeply") != std::string::npos);
}

TEST_CASE ("random scripts never crash the parser", "[script]")
{
    std::mt19937 random (5);
    const std::string_view characters = "at1.=()[],'\"#;\n+-*~\\ ";

    for (int round = 0; round < 50000; ++round)
    {
        std::string text (random() % 30, ' ');
        for (auto& c : text) c = characters[random() % characters.size()];
        (void) parse (text);
    }
}

TEST_CASE ("properties may contain dots, and so may quoted names", "[script]")
{
    const auto parsed = parse ("d2.b1.freq = 100Hz; \"Kick 1.5\".vol = -4");
    REQUIRE (parsed);
    CHECK ((*parsed)[0].target.object == "d2");
    CHECK ((*parsed)[0].target.property == "b1.freq");
    CHECK ((*parsed)[1].target.object == "Kick 1.5");
    CHECK ((*parsed)[1].target.property == "vol");
}

TEST_CASE ("names with spaces are quoted behind their dot, also as arguments", "[script]")
{
    const auto parsed = parse ("mod.route(m1, d7.'Filter 1 Freq', 20%); automation.set(d7.\"A, B\", '1=2'); d7.'Filter 1 Freq' = 3");
    if (! parsed) FAIL (parsed.error().message);
    CHECK ((*parsed)[0].arguments[1].value.text == "d7.Filter 1 Freq");
    CHECK ((*parsed)[0].arguments.size() == 3);
    CHECK ((*parsed)[1].arguments[0].value.text == "d7.A, B");
    CHECK ((*parsed)[2].target.property == "Filter 1 Freq");
}

TEST_CASE ("a backslash only escapes quotes and itself", "[commands]")
{
    const auto parsed = parse (R"(a.sample = 'C:\new\kick.wav'; b.name = 'Pi\'erre'; c.name = "one\\two")");
    REQUIRE (parsed);
    CHECK (parsed->at (0).value.text == R"(C:\new\kick.wav)");
    CHECK (parsed->at (1).value.text == "Pi'erre");
    CHECK (parsed->at (2).value.text == R"(one\two)");
}

TEST_CASE ("a comment may follow a command, and a sharp or a color is none", "[script]")
{
    const auto parsed = parse ("t.vol = -4  # louder; 'really'\nk = track.add('a # b') # two\nn = clip.add(k, notes='F#1 | # 2')\nt.color = #e06c4f #\nt.root = F#1; a.b = 1 # c");
    REQUIRE (parsed);
    REQUIRE (parsed->size() == 6);
    CHECK ((*parsed)[0].value.text == "-4");
    CHECK ((*parsed)[1].arguments.front().value.text == "a # b");
    CHECK ((*parsed)[2].arguments.back().value.text == "F#1 | # 2");
    CHECK ((*parsed)[3].value.text == "#e06c4f");
    CHECK ((*parsed)[4].value.text == "F#1");
    CHECK ((*parsed)[5].line == 5);
}
