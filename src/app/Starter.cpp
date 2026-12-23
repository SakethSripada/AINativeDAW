#include "Starter.h"

namespace daw::app
{
void addStarterTracks (commands::Session& session)
{
    commands::Session::ScriptOptions options;
    options.label = "New project";

    const auto done = session.run (R"(song.tempo = 140
k = track.add('Kick')
k.root = 'C2'
kd = device.add(k, 'bass808')
kd.decay = 260
c = track.add('Clap')
h = track.add('Hat closed')
o = track.add('Hat open')
b = track.add('808')
b.root = 'C2'
device.add(b, 'bass808')
g = track.group('Beat', [k, c, h, o, b])
clip.add(g, at=1, len=1bar, name='Beat A')
)", options);

    jassertquiet (done);
}
}
