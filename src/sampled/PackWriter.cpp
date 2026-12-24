#include "PackWriter.h"
#include "sampled/SfzText.h"
#include <fstream>
#include <nlohmann/json.hpp>

namespace daw::sampled
{
namespace fs = std::filesystem;
using nlohmann::json;

namespace
{
fs::path pathOf (const std::string& text)               { return fs::path (std::u8string (text.begin(), text.end())); }

std::string inJson (const std::string& text)            { return json (text).dump (-1, ' ', false, json::error_handler_t::replace); }

Status problemWith (const fs::path& file)               { return Error { utf8 (file) + " can't be written" }; }
}

std::string fileNameFor (std::string_view text)
{
    std::string name;

    for (char c : text.substr (0, 60))
    {
        const bool isFine = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '+';
        if (isFine) name += c;
        else if (! name.empty() && name.back() != ' ') name += ' ';
    }

    while (name.ends_with (' ')) name.pop_back();
    return name.empty() ? "Sound" : name;
}

PackWriter::PackWriter (fs::path working, fs::path goal, std::string packName)
    : folder (std::move (working)), destination (std::move (goal)), name (std::move (packName)) {}

PackWriter::~PackWriter()
{
    std::error_code ignored;
    if (! folder.empty()) fs::remove_all (folder, ignored);
}

Result<PackWriter> PackWriter::create (const fs::path& packs, const std::string& given, bool mayReplace, const std::string& name)
{
    if (packs.empty()) return Error { "there is no folder for sound packs" };
    const auto id = fileNameFor (given);
    if (belongsToApplication (id)) return Error { "the application has a sound pack called " + id + "; choose another name" };
    std::error_code problem;
    if (fs::exists (packs / id, problem) && ! mayReplace) return Error { "there already is a sound pack called " + id };

    const auto working = packs / (id + ".unfinished");
    fs::remove_all (working, problem);
    fs::create_directories (working, problem);
    if (problem) return Error { "the folder " + utf8 (packs) + " can't be written to" };
    return PackWriter (working, packs / id, name.empty() ? id : name);
}

Status PackWriter::write (const std::string& path, std::string_view content)
{
    const auto file = folder / pathOf (path);
    std::error_code problem;
    fs::create_directories (file.parent_path(), problem);
    std::ofstream stream (file, std::ios::binary);
    stream.write (content.data(), (std::streamsize) content.size());
    stream.close();
    return stream ? Status (Ok {}) : problemWith (file);
}

Status PackWriter::copy (const fs::path& from, const std::string& path)
{
    const auto file = folder / pathOf (path);
    std::error_code problem;
    fs::create_directories (file.parent_path(), problem);
    fs::copy_file (from, file, fs::copy_options::overwrite_existing, problem);
    return problem ? problemWith (file) : Status (Ok {});
}

void PackWriter::add (Sound s, const std::string& path)
{
    sounds += (sounds.empty() ? "" : ",") + ("\n    { \"name\": " + inJson (s.name)) + ", \"file\": " + inJson (path)
                + ", \"category\": " + inJson (s.category) + ", \"words\": " + inJson (s.words) + " }";
}

void PackWriter::add (Credit c, const std::string& licensePath)
{
    credits += (credits.empty() ? "" : ",") + ("\n    { \"work\": " + inJson (c.work)) + ", \"author\": " + inJson (c.author)
                 + ", \"license\": " + inJson (c.license) + ", \"source\": " + inJson (c.source) + ", \"licenseFile\": " + inJson (licensePath) + " }";
}

Result<std::string> PackWriter::finish()
{
    const auto text = "{\n  \"name\": " + inJson (name) + ",\n  \"version\": \"1\",\n  \"sounds\": [" + sounds + "\n  ],\n  \"credits\": [" + credits + "\n  ]\n}\n";
    if (auto status = write ("pack.json", text); ! status) return status.error();

    std::error_code problem;
    fs::remove_all (destination, problem);
    fs::rename (folder, destination, problem);
    if (problem) return problemWith (destination).error();
    folder.clear();
    return utf8 (destination.filename());
}
}
