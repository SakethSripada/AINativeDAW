#include "dsp/core/Numbers.h"
#include "dsp/synth/SynthEngine.h"

/** The texts that every synth has: its connections, the names of its macros and the curves of its LFOs. */
namespace daw::dsp::polysynth
{
namespace
{
/** Names are only shown, so the device has nothing to do with them. */
struct MacroNames final : PreparedData {};

std::string checkNames (std::string_view text)
{
    constexpr std::size_t longest = 24;
    int count = 1;

    for (;; ++count)
    {
        const auto comma = text.find (',');
        if (const auto name = trimmed (text.substr (0, comma)); name.size() > longest)
            return "'" + std::string (name) + "' is longer than " + std::to_string (longest) + " characters";
        if (comma == std::string_view::npos) break;
        text.remove_prefix (comma + 1);
    }

    return count > numMacros ? "there are only " + std::to_string (numMacros) + " macros" : std::string();
}
}

DataResult SynthEngine::prepareData (std::size_t index, std::string_view text) const
{
    const int i = (int) index;

    if (i >= text::numShared)
        return prepareOwnData (i - text::numShared, text);

    if (i == text::connections)
    {
        auto parsed = parseConnections (controls, text);
        return { std::move (parsed.list), std::move (parsed.error) };
    }

    if (i == text::macroNames)
    {
        if (auto error = checkNames (text); ! error.empty()) return { nullptr, std::move (error) };
        return { std::make_shared<MacroNames>() };
    }

    auto parsed = PointCurve::parse (trimmed (text).empty() ? defaultLfoCurve : text);
    if (! parsed.error.empty()) return { nullptr, std::move (parsed.error) };

    auto result = std::make_shared<CurveData>();
    result->curve = std::move (parsed.curve);
    return { result };
}

void SynthEngine::setData (std::size_t index, std::shared_ptr<const PreparedData> data)
{
    const int i = (int) index;
    if (i >= text::numShared)                   return setOwnData (i - text::numShared, std::move (data));
    if (i == text::connections)                 return connections.publish (std::static_pointer_cast<const ConnectionList> (std::move (data)));
    if (i >= text::lfoCurve)                    curves[(std::size_t) (i - text::lfoCurve)].publish (std::static_pointer_cast<const CurveData> (std::move (data)));
}

/** Takes over what has arrived. LFOs glide to a new curve, so that no jump is heard. */
void SynthEngine::takeTexts()
{
    if (connections.update())
    {
        patch.setConnections (*connections.latest());
        releaseSeconds.store (patch.longestRelease(), std::memory_order_relaxed);
    }

    for (std::size_t i = 0; i < curves.size(); ++i)
        if (curves[i].update())
            curveFades[i] = (int) std::lround (0.04 * context.sampleRate);
}
}
