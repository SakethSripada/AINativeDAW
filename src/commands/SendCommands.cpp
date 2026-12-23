#include "SendCommands.h"
#include "commands/DeviceCommands.h"
#include "commands/Properties.h"
#include "commands/Routing.h"

namespace daw::commands
{
namespace
{
constexpr double silent = -100.0, loudest = 6.0;

te::AuxSendPlugin& sendAt (const Project& p, Ref ref)      { return *dynamic_cast<te::AuxSendPlugin*> (p.device (ref.number)); }

int positionOf (te::AuxSendPlugin& send)                   { return send.getOwnerList()->indexOf (&send); }

bool isBeforeFader (const Project& p, te::AuxSendPlugin& send)
{
    return positionOf (send) < p.deviceListOf (channelOf (p, send))->indexOf (p.volumeOf (channelOf (p, send)));
}

/** Makes a track listen on the bus that carries its own number. */
void makeReceiver (Transaction& t, te::Track& track)
{
    for (auto* plugin : track.pluginList)
        if (dynamic_cast<te::AuxReturnPlugin*> (plugin) != nullptr) return;

    const auto state = te::createValueTree (te::IDs::PLUGIN, te::IDs::type, te::AuxReturnPlugin::xmlTypeName,
                                            te::IDs::busNum, Project::numberOf (track.state));
    track.pluginList.insertPlugin (t.project.edit().getPluginCache().createNewPlugin (state), 0, nullptr);

    // Otherwise soloing a track would also silence the reverb it goes through.
    track.state.setProperty (te::IDs::soloIsolate, true, &t.project.undo());
}

Result<te::Track*> receiver (const Transaction& t, Ref ref)
{
    auto* track = t.project.track (ref.number);
    if (ref.kind != Kind::track || track == nullptr) return Error { "a send goes to a track or group" };
    return track;
}
}

Status placeSend (Transaction& t, te::AuxSendPlugin& send, Ref channel, bool pre)
{
    if (channel.kind == Kind::master) return Error { "the master can't have sends" };
    auto* list = t.project.deviceListOf (channel);
    if (list == nullptr) return Error { "there is no " + channel.toString() };

    for (auto* other : t.project.sendsOn (channel))
        if (other != &send && Project::targetOf (*other) == Project::targetOf (send))
            return Error { channel.toString() + " already sends there with " + Ref { Kind::device, Project::numberOf (other->state) }.toString() };

    const te::Plugin::Ptr keepAlive (&send);
    if (send.getOwnerList() != nullptr) send.removeFromParent();
    return insertDevice (t, send, channel, list->indexOf (t.project.volumeOf (channel)) + (pre ? 0 : 1));
}

Result<DeviceRef> SendAdd::run (Transaction& t, const Args& a)
{
    const auto target = receiver (t, a.to);
    if (! target) return target.error();
    makeReceiver (t, **target);

    auto state = te::AuxSendPlugin::create();
    state.setProperty (te::IDs::busNum, a.to.number, nullptr);
    const auto send = t.project.edit().getPluginCache().createNewPlugin (state);
    auto* sender = dynamic_cast<te::AuxSendPlugin*> (send.get());
    if (sender == nullptr) return Error { "the send could not be created" };

    if (auto status = placeSend (t, *sender, a.from, a.pre); ! status) return status.error();
    const auto ref = t.project.assignRef (send->state, Kind::device);
    setParameter (t, *sender->gain, te::decibelsToVolumeFaderPosition ((float) a.level));
    t.added (ref);
    return DeviceRef { ref.number };
}

std::vector<PropertyInfo> sendProperties()
{
    auto to = textProperty (Kind::device, "to", "Track or group it sends to",
        [] (const Project& p, Ref ref) { return Ref { Kind::track, Project::targetOf (sendAt (p, ref)) }.toString(); },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto found = t.project.find (text, { Kind::track });
            if (! found) return found.error();
            const auto target = receiver (t, *found);
            if (! target) return target.error();

            makeReceiver (t, **target);
            auto& send = sendAt (t.project, ref);
            send.state.setProperty (te::IDs::busNum, found->number, &t.project.undo());
            return placeSend (t, send, channelOf (t.project, send), isBeforeFader (t.project, send));
        });
    to.type = PropertyInfo::Type::object;

    return {
        automatable (numberProperty (Kind::device, "level", "How much it sends", { silent, loudest, Unit::decibels },
            [] (const Project& p, Ref ref) { return (double) te::volumeFaderPositionToDB (sendAt (p, ref).gain->getCurrentExplicitValue()); },
            [] (Transaction& t, Ref ref, double value) { setParameter (t, *sendAt (t.project, ref).gain, te::decibelsToVolumeFaderPosition ((float) value)); }),
            [] (const Project& p, Ref ref) { return sendAt (p, ref).gain.get(); }, faderDecibels, faderPosition),
        std::move (to),
        toggleProperty (Kind::device, "pre", "On sends the same amount wherever the track's fader is",
            [] (const Project& p, Ref ref) { return isBeforeFader (p, sendAt (p, ref)); },
            [] (Transaction& t, Ref ref, bool value)
            {
                auto& send = sendAt (t.project, ref);
                (void) placeSend (t, send, channelOf (t.project, send), value);     // the same track again, so it can't fail
            })
    };
}

std::string describeSends (const Project& project, Ref channel)
{
    std::string text;

    for (auto* send : project.sendsOn (channel))
    {
        const Ref ref { Kind::device, Project::numberOf (send->state) };
        text += (text.empty() ? "" : ", ") + ref.toString() + " " + Ref { Kind::track, Project::targetOf (*send) }.toString() + " "
              + printNumber (te::volumeFaderPositionToDB (send->gain->getCurrentExplicitValue()), Unit::decibels)
              + (isBeforeFader (project, *send) ? " pre" : "") + (send->isEnabled() ? "" : " off");
    }

    return text;
}

void removeSendsTo (Transaction& t, const te::Track& deleted)
{
    for (auto* track : t.project.tracks())
    {
        if (track == &deleted || track->isAChildOf (deleted)) continue;

        for (auto* send : t.project.sendsOn ({ Kind::track, Project::numberOf (track->state) }))
        {
            const auto* target = t.project.track (Project::targetOf (*send));
            if (target != nullptr && target != &deleted && ! target->isAChildOf (deleted)) continue;
            t.removed ({ Kind::device, Project::numberOf (send->state) });
            send->deleteFromParent();
        }
    }
}

void addSendCommands (Registry& r)      { r.add<SendAdd>(); }
}
