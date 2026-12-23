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
h = track.add('Hat closed')
hd = device.add(h, 'drum')
hd.model = 'Closed hat'
o = track.add('Hat open')
od = device.add(o, 'drum')
od.model = 'Open hat'
o.choke = h
b = track.add('808')
b.root = 'C2'
device.add(b, 'bass808')
g = track.group('Beat', [k, c, h, o, b])
g.vol = -4dB
clip.add(g, at=1, len=1bar, name='Beat A')
)", options);

    jassertquiet (done);
}
}
