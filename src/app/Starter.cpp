#include "Starter.h"

namespace daw::app
{
void addStarterTracks (commands::Session& session)
{
    commands::Session::ScriptOptions options;
    options.label = "New project";

    const auto done = session.run (R"(song.tempo = 140
k = track.add('Kick')
kd = device.add(k, 'drum')
c = track.add('Clap')
cd = device.add(c, 'drum')
cd.model = 'Clap'
h = track.add('Closed hat')
hd = device.add(h, 'drum')
hd.model = 'Closed hat'
o = track.add('Open hat')
od = device.add(o, 'drum')
od.model = 'Open hat'
o.choke = h
r = track.add('Rim')
rd = device.add(r, 'drum')
rd.model = 'Rim'
g = track.group('Drums', [k, c, h, o, r])
g.vol = -4dB
device.add(master, 'limiter')
)", options);

    jassertquiet (done);
}
}
