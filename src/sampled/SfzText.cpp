#include "SfzText.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <optional>
#include <set>

namespace daw::sampled
{
namespace fs = std::filesystem;

namespace
{
constexpr std::size_t largestText = 16 << 20;
constexpr int deepestInclude = 16, mostRegions = 20000, mostFiles = 500;

bool isSpace (char c)       { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
bool isWord (char c)        { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

std::string trimmed (std::string_view text)
{
    while (! text.empty() && isSpace (text.front())) text.remove_prefix (1);
    while (! text.empty() && isSpace (text.back())) text.remove_suffix (1);
    return std::string (text);
}

std::string lowerCase (std::string text)
{
    std::transform (text.begin(), text.end(), text.begin(), [] (char c) { return c >= 'A' && c <= 'Z' ? (char) (c + 32) : c; });
    return text;
}

std::optional<float> numberIn (std::string_view text)
{
    float value = 0;

    // Not every standard library has from_chars for floats yet.
    try { value = std::stof (std::string (text)); }
    catch (const std::exception&) { return {}; }

    return std::isfinite (value) ? std::optional (value) : std::nullopt;
}

/** A key as a number or as a name like c#4. */
std::optional<int> keyIn (const std::string& given)
{
    const auto text = lowerCase (given);
    if (text.empty()) return {};
    constexpr std::string_view names = "c d ef g a b";

    if (const auto place = names.find (text[0]); text[0] >= 'a' && text[0] <= 'g' && place != std::string_view::npos)
    {
        std::size_t at = 1;
        int key = (int) place;
        if (at < text.size() && text[at] == '#') { ++key; ++at; }
        else if (at < text.size() && text[at] == 'b') { --key; ++at; }
        const auto octave = numberIn (std::string_view (text).substr (at));
        if (! octave || std::abs (*octave) > 10) return {};
        return key + 12 * ((int) *octave + 1);
    }

    const auto number = numberIn (text);
    return number && std::abs (*number) < 1000 ? std::optional ((int) *number) : std::nullopt;
}

/** Levels are held within what the format allows, because the player takes any number and one that makes no sense
    would come out as a blast. Also when a controller turns them, as in volume_oncc7. */
std::string withinReason (const std::string& name, const std::string& value)
{
    struct Limit { std::string_view name; float low, high; };
    static constexpr Limit limits[] { { "volume", -144, 48 }, { "gain", -144, 48 }, { "group_volume", -144, 48 }, { "master_volume", -144, 48 }, { "global_volume", -144, 48 },
                                      { "amplitude", 0, 10000 }, { "global_amplitude", 0, 10000 }, { "master_amplitude", 0, 10000 }, { "group_amplitude", 0, 10000 },
                                      { "amp_keytrack", -96, 12 }, { "amp_random", 0, 24 }, { "amp_veltrack", -100, 100 }, { "eq", -96, 24 } };

    const auto isLevel = [&] (const Limit& limit)
    {
        if (limit.name == "eq") return name.starts_with ("eq") && name.find ("gain") != std::string::npos;
        return name == limit.name || (name.starts_with (limit.name) && (name.substr (limit.name.size()).starts_with ("_cc") || name.substr (limit.name.size()).starts_with ("_oncc")));
    };

    const auto limit = std::find_if (std::begin (limits), std::end (limits), isLevel);
    const auto number = numberIn (value);
    if (limit == std::end (limits) || (number && *number >= limit->low && *number <= limit->high)) return value;
    return number ? std::to_string (std::clamp (*number, limit->low, limit->high)) : "0";
}

/** The headers whose settings hold for what follows, from the widest to a single region. */
const std::map<std::string, std::size_t> places { { "global", 0 }, { "master", 1 }, { "group", 2 }, { "region", 3 } };

bool isInside (const fs::path& root, const fs::path& file)
{
    const auto place = std::mismatch (root.begin(), root.end(), file.begin(), file.end());
    return place.first == root.end();
}

/** Turns a file into the text the player gets. */
class Reader
{
public:
    Reader (const fs::path& file, const fs::path& rootFolder) : root (rootFolder) { sound.file = file; }

    Status read (const std::string& given, int depth);
    Result<SfzSound> finish();

private:
    struct Level
    {
        std::optional<int> low, high;
        std::optional<std::string> trigger;
    };

    fs::path root;
    SfzSound sound;
    std::map<std::string, std::string> macros;
    std::set<fs::path> samples;
    std::map<std::string, fs::path> known;              // samples by the name they are given
    std::string defaultPath, header;
    std::array<Level, 4> levels;                        // global, master, group, region
    int numFiles = 0, keyOffset = 0;
    std::map<int, std::string> names;
    std::map<int, float> starts;

    std::string expanded (std::string_view) const;
    Status setHeader (const std::string&);
    Status setOpcode (const std::string& name, const std::string& value);
    void endRegion();
    Status write (const std::string& line);
};

std::string Reader::expanded (std::string_view text) const
{
    if (macros.empty() || text.find ('$') == std::string_view::npos) return std::string (text);
    std::string result;

    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] == '$')
        {
            std::size_t length = 0;
            while (i + 1 + length < text.size() && isWord (text[i + 1 + length])) ++length;

            // The longest name that fits, because what follows may be part of the value.
            for (; length > 0; --length)
                if (const auto found = macros.find (std::string (text.substr (i + 1, length))); found != macros.end())
                {
                    result += found->second;
                    break;
                }

            if (length > 0) { i += length; continue; }
        }

        result += text[i];
    }

    return result;
}

Status Reader::write (const std::string& line)
{
    if (sound.text.size() + line.size() > largestText) return Error { "the sound is too large" };
    sound.text += line + "\n";
    return Ok {};
}

void Reader::endRegion()
{
    if (header != "region") return;
    Level all;

    for (auto& level : levels)
    {
        if (level.low) all.low = level.low;
        if (level.high) all.high = level.high;
        if (level.trigger) all.trigger = level.trigger;
    }

    if (all.trigger && all.trigger->starts_with ("release")) return;
    const int low = std::clamp (all.low.value_or (0) + keyOffset, 0, 127), high = std::clamp (all.high.value_or (127) + keyOffset, 0, 127);
    if (all.high && *all.high < 0) return;              // started by a controller, not by a key
    sound.lowestKey = std::min (sound.lowestKey, low);
    sound.highestKey = std::max (sound.highestKey, high);
    for (int key = low; key <= high; ++key)
    {
        sound.keys.set ((std::size_t) key);
        if (high - low < 2) sound.ownKeys.set ((std::size_t) key);
    }
}

Status Reader::setHeader (const std::string& name)
{
    endRegion();
    header = name;

    if (const auto place = places.find (name); place != places.end())
        for (std::size_t i = place->second; i < levels.size(); ++i) levels[i] = {};
    else if (name != "control" && name != "curve" && name != "effect" && name != "midi")
    {
        header = "unknown";                             // what is in it is left out as well
        return Ok {};
    }

    if (name == "region" && ++sound.numRegions > mostRegions) return Error { "it has more than " + std::to_string (mostRegions) + " regions" };
    return write ("<" + name + ">");
}

Status Reader::setOpcode (const std::string& name, const std::string& value)
{
    if (header.empty() || header == "unknown" || name.empty() || value.empty()) return Ok {};
    const auto number = [&] { return numberIn (value); };

    if (header == "control")
    {
        // Paths are written out in full below, so the player gets no default to put in front.
        if (name == "default_path") { defaultPath = value; return Ok {}; }
        if (name == "note_offset")   keyOffset += (int) std::clamp (number().value_or (0), -127.0f, 127.0f);
        if (name == "octave_offset") keyOffset += 12 * (int) std::clamp (number().value_or (0), -10.0f, 10.0f);
        const auto controller = [&] (std::string_view before) { return numberIn (std::string_view (name).substr (before.size())); };

        if (name.starts_with ("label_cc"))
            if (const auto cc = controller ("label_cc"); cc && *cc >= 0 && *cc < 512) names[(int) *cc] = value;
        if (name.starts_with ("set_cc"))
            if (const auto cc = controller ("set_cc"); cc && *cc >= 0 && *cc < 512) starts[(int) *cc] = std::clamp (number().value_or (0) / 127.0f, 0.0f, 1.0f);
        if (name.starts_with ("set_hdcc"))
            if (const auto cc = controller ("set_hdcc"); cc && *cc >= 0 && *cc < 512) starts[(int) *cc] = std::clamp (number().value_or (0), 0.0f, 1.0f);
        return write (name + "=" + value);
    }

    if (const auto place = places.find (header); place != places.end())
    {
        auto& level = levels[place->second];
        if (name == "lokey") level.low = keyIn (value);
        if (name == "hikey") level.high = keyIn (value);
        if (name == "key")   level.low = level.high = keyIn (value);
        if (name == "trigger") level.trigger = value;
        if (name == "loop_mode" || name == "loopmode") sound.playsToTheEnd = sound.playsToTheEnd || value == "one_shot";
        if (name == "ampeg_release") sound.longestRelease = std::clamp (number().value_or (0), sound.longestRelease, 60.0f);
        if (name.ends_with ("cc1")) sound.usesWheel = true;

        if (name == "sample" && ! value.starts_with ('*'))
        {
            auto& path = known[defaultPath + value];

            if (path.empty())
            {
                const auto found = findInside (root, sound.file.parent_path(), defaultPath + value);
                if (! found) return found.error();
                samples.insert (*found);
                path = fs::relative (*found, fs::weakly_canonical (sound.file.parent_path()));
            }

            return write ("sample=" + utf8 (path));
        }
    }

    return write (name + "=" + withinReason (name, value));
}

Status Reader::read (const std::string& given, int depth)
{
    if (depth > deepestInclude || ++numFiles > mostFiles) return Error { "its files include each other without end" };
    const std::string_view text = given;

    for (std::size_t at = 0; at < text.size();)
    {
        const auto rest = text.substr (at);
        const auto lineEnd = [&] { return std::min (text.size(), text.find_first_of ("\r\n", at)); };

        if (isSpace (rest[0]) || (unsigned char) rest[0] < 0x20) { ++at; continue; }
        if (rest.starts_with ("//")) { at = lineEnd(); continue; }
        if (rest.starts_with ("/*")) { const auto end = text.find ("*/", at + 2); at = end == std::string_view::npos ? text.size() : end + 2; continue; }

        if (rest.starts_with ("#include"))
        {
            const auto end = lineEnd(), open = text.find ('"', at), close = open == std::string_view::npos ? open : text.find ('"', open + 1);
            if (close == std::string_view::npos || close > end) return Error { "an include has no file name" };
            const auto name = expanded (text.substr (open + 1, close - open - 1));
            const auto file = findInside (root, sound.file.parent_path(), name);
            if (! file) return file.error();
            const auto more = readWholeFile (*file, largestText);
            if (! more) return more.error();
            if (auto status = read (*more, depth + 1); ! status) return status;
            at = close + 1;
            continue;
        }

        if (rest.starts_with ("#define"))
        {
            const auto next = [&] { while (at < text.size() && (text[at] == ' ' || text[at] == '\t')) ++at;
                                    const auto from = at; while (at < text.size() && ! isSpace (text[at])) ++at;
                                    return std::string (text.substr (from, at - from)); };
            at += 7;
            const auto name = next(), value = next();
            if (name.size() > 1 && name[0] == '$' && macros.size() < 10000 && value.size() < 1000) macros[name.substr (1)] = value;
            continue;
        }

        if (rest[0] == '<')
        {
            const auto end = text.find_first_of (">\r\n", at);
            if (end == std::string_view::npos || text[end] != '>') { at = lineEnd(); continue; }
            if (auto status = setHeader (trimmed (text.substr (at + 1, end - at - 1))); ! status) return status;
            at = end + 1;
            continue;
        }

        // A setting. Its value may have spaces in it and ends where the next setting begins.
        auto equals = at;
        while (equals < text.size() && ! isSpace (text[equals]) && text[equals] != '=' && text[equals] != '<') ++equals;
        if (equals == at || equals >= text.size() || text[equals] != '=') { at = std::max (equals, at + 1); continue; }
        auto end = equals + 1;

        for (; end < text.size() && text[end] != '\r' && text[end] != '\n'; ++end)
        {
            if (text[end] == '<' || (text[end] == '/' && end + 1 < text.size() && text[end + 1] == '/')) break;
            if (text[end] != ' ' && text[end] != '\t') continue;
            auto word = end + 1;
            while (word < text.size() && (isWord (text[word]) || text[word] == '$')) ++word;
            if (word > end + 1 && word < text.size() && text[word] == '=') break;
            if (text.substr (end + 1).starts_with ("#include") || text.substr (end + 1).starts_with ("#define")) break;
        }

        const auto name = lowerCase (expanded (text.substr (at, equals - at)));
        const auto value = trimmed (expanded (text.substr (equals + 1, end - equals - 1)));
        const bool isPlain = std::all_of (name.begin(), name.end(), isWord) && value.find_first_of ("\r\n") == std::string::npos && value.size() < 4000;
        if (isPlain)
            if (auto status = setOpcode (name, value); ! status) return status;
        at = end;
    }

    return Ok {};
}

Result<SfzSound> Reader::finish()
{
    endRegion();
    if (sound.numRegions == 0) return Error { "there is no sound in it" };
    if (sound.lowestKey > sound.highestKey) { sound.lowestKey = 0; sound.highestKey = 127; sound.keys.set(); }
    sound.samples.assign (samples.begin(), samples.end());

    for (auto& [number, name] : names)
        if (const auto start = starts.find (number); number != 1)
            sound.controls.push_back ({ number, name.substr (0, 40), start != starts.end() ? start->second : number == 7 ? 100.0f / 127 : number == 10 ? 0.5f : number == 11 ? 1.0f : 0.0f });

    return std::move (sound);
}
}

//==============================================================================
std::string utf8 (const fs::path& path)
{
    const auto text = path.generic_u8string();
    return { text.begin(), text.end() };
}

Result<std::string> readWholeFile (const fs::path& file, std::size_t largest)
{
    std::error_code problem;
    const auto name = utf8 (file.filename());
    if (! fs::is_regular_file (file, problem)) return Error { "there is no file " + name };
    const auto size = fs::file_size (file, problem);
    if (problem || size > largest) return Error { name + " is too large" };
    std::string text ((std::size_t) size, '\0');
    if (! std::ifstream (file, std::ios::binary).read (text.data(), (std::streamsize) size)) return Error { name + " can't be read" };
    return text;
}

Result<fs::path> findInside (const fs::path& root, const fs::path& folder, std::string name)
{
    std::replace (name.begin(), name.end(), '\\', '/');
    const auto missing = [&] { return Error { "the file " + name.substr (0, 200) + " is missing" }; };
    const auto outside = [&] { return Error { "it asks for " + name.substr (0, 200) + ", which is outside its folder" }; };
    if (name.empty() || name.find ('\0') != std::string::npos) return missing();

    std::error_code problem;
    const auto top = fs::weakly_canonical (root, problem);
    auto wanted = (fs::weakly_canonical (folder, problem) / fs::path (std::u8string (name.begin(), name.end()))).lexically_normal();
    if (problem) return missing();
    if (! isInside (top, wanted)) return outside();

    if (! fs::exists (wanted, problem))
    {
        auto found = top;

        for (const auto& part : wanted.lexically_relative (top))
        {
            auto next = found / part;

            if (! fs::exists (next, problem))
                for (auto entry = fs::directory_iterator (found, problem); entry != fs::directory_iterator(); entry.increment (problem))
                    if (lowerCase (utf8 (entry->path().filename())) == lowerCase (utf8 (part))) { next = entry->path(); break; }

            found = next;
        }

        wanted = found;
    }

    const auto real = fs::canonical (wanted, problem);
    if (problem || ! fs::is_regular_file (real, problem)) return missing();
    return isInside (top, real) ? Result<fs::path> (real) : outside();
}

Result<SfzSound> readSfzText (const std::string& text, const fs::path& file, const fs::path& root)
{
    Reader reader (file, root);
    if (auto status = reader.read (text, 0); ! status) return status.error();
    return reader.finish();
}

Result<SfzSound> readSfz (const fs::path& file, const fs::path& root)
{
    const auto text = readWholeFile (file, largestText);
    return text ? readSfzText (*text, file, root) : Result<SfzSound> (text.error());
}
}
