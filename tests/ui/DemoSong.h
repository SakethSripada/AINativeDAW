#pragma once

/** A small song with every kind of thing that the views draw. */
namespace daw::test
{
inline constexpr const char* demoSong = R"(song.tempo = 142
song.key = 'Fm'
k = track.add('Kick')
c = track.add('Clap')
r = track.add('Rim')
h = track.add('Hat closed')
o = track.add('Hat open')
p = track.add('Perc')
b = track.add('808 Glide')
g = track.group('Beat', [k, c, r, h, o, p, b])
g.colour = '#de6f5b'
g.vol = -6.2
rh = track.add('Rhodes Dust')
rh.colour = '#5dadc0'
rh.vol = -9.8
gl = track.add('Glass Lead')
gl.colour = '#8f8fdb'
gl.vol = -12.4
pa = track.add('Tape Pad')
pa.colour = '#b784cd'
pa.vol = -16
vx = track.add('Vox Chop')
vx.colour = '#dd83a6'
vx.vol = -11.1
ri = track.add('Risers')
ri.colour = '#c0ab8c'
ri.vol = -15.2
device.add(k, 'eq')
device.add(k, 'saturator')
device.add(b, 'bass808')
device.add(b, 'saturator')
device.add(b, 'eq')
device.add(g, 'compressor')
device.add(g, 'limiter')
device.add(rh, 'wavetable')
device.add(rh, 'reverb')
off = device.add(rh, 'delay')
off.active = off
device.add(rh, 'eq')
device.add(rh, 'utility')
device.add(vx, 'timegate')
device.add(master, 'eq')
device.add(master, 'limiter')
room = track.add('Room')
device.add(room, 'reverb')
echo = track.add('Echo 1/8')
device.add(echo, 'delay')
send.add(c, to=room, level=-17)
send.add(rh, to=room, level=-16)
send.add(rh, to=echo, level=-24, pre=on)
send.add(vx, to=echo, level=-12)
r.mute = on
h.pan = -20
o.pan = 25
A = pattern.add(g, len=2bar, name='Beat A', notes='Kick: 1 2.75 3.5v110 | 1 1.75v105 3.5v112
Clap: 2 4 | 2 4
Rim: 4.5v90 | 3.75v90 4.75v80
Hat closed: 1v110 1.5v90 2v105 2.5v85 3v112 3.5v95 3.75v60 4.25v80 | 1v110 1.5v92 2v105 2.5v85 3v112 3.5v90 3.75v80 4 4.5:.25*4
Hat open: 4.75 | 4.25
Perc: 1.75v90 3.25v105 4.25v90 | 3.25v100
808 Glide: F1@1:1.25 F1@2.75:.5 Ab1@3.5:1 | F1@1:.75 C2@1.75:1.25 Db2@3.5:1.5')
B = pattern.copy(A, name='Beat B')
I = pattern.add(g, len=2bar, name='Beat intro', notes='Hat closed: 1..4.5/.5 | 1..4.5/.5
Kick: 1 | 1 3.5')
clip.place(I, at=5, len=4bar)
clip.place(A, at=9, len=8bar)
clip.place(B, at=17, len=8bar)
clip.place(A, at=25, len=8bar)
clip.place(A, at=33, len=8bar)
clip.place(B, at=41, len=8bar)
clip.place(A, at=49, len=8bar)
R = pattern.add(rh, len=4bar, name='Rhodes chords', notes='Ab3@1:1.25v96 C4@1:1.25 Eb4@1:1.25v90 G4@1:1.25v92 G3@2.75:.5v70 C4@2.75:.5v72 Eb4@2.75:.5v70 G4@3.75:1v88 Eb4@3.75:1v84 | Ab3@1:1.25v90 C4@1:1.25v92 F4@1:1.25v96 Ab4@1:1.25v98 C4@2.75:.5v70 F4@2.75:.5v70 Ab4@2.75:.5v72 | G3@1:1.25v96 C4@1:1.25v92 Eb4@1:1.25v94 G4@1:1.25v99 Eb4@2.75:.5v70 G4@2.75:.5v72 G4@3.75:1v88 C4@3.75:1v84 | G3@1:1.25v90 Bb3@1:1.25v92 Eb4@1:1.25v90 F4@1:1.25v99 Bb3@2.75:.5v70 Eb4@2.75:.5v74 F4@2.75:.5v70')
clip.place(R, at=1, len=56bar)
L = pattern.add(gl, len=4bar, name='Glass hook', notes='C5@1:.75 Eb5@2:.5 F5@2.75:1 G5@4:.5 | Ab5@1.5:1 G5@3:.75 Eb5@4:.5 | C5@1:.75 Bb4@2.5:.5 C5@3.5:1 | F5@1.75:1 Eb5@3:1.5')
clip.place(L, at=9, len=8bar)
clip.place(L, at=29, len=4bar)
clip.place(L, at=33, len=8bar)
clip.place(L, at=49, len=8bar)
P = pattern.add(pa, len=8bar, name='Pad swell', notes='F3@1:16v70 Ab3@1:16v70 C4@1:16v70 | - | - | - | Db3@1:16v70 F3@1:16v70 Ab3@1:16v70 | - | - | -')
clip.place(P, at=1, len=8bar)
clip.place(P, at=17, len=8bar)
m = clip.place(P, at=25, len=8bar)
m.mute = on
clip.place(P, at=41, len=8bar)
V = pattern.add(vx, len=2bar, name='Chop', notes='F4@1:.5 Ab4@1.75:.25 F4@2.5:.5 C5@3.25:.5 Bb4@4:.75 | F4@1:.5 F4@2:.5 Eb4@2.75:.5 C4@3.5:1')
clip.place(V, at=9, len=8bar)
clip.place(V, at=33, len=8bar)
clip.place(V, at=49, len=8bar)
X = pattern.add(ri, len=2bar, name='Riser', notes='C3@1:8v60')
clip.place(X, at=7, len=2bar)
clip.place(X, at=31, len=2bar)
section.add('Intro', at=1)
section.add('Hook', at=9)
section.add('Verse', at=17)
section.add('Build', at=29)
section.add('Hook 2', at=33)
section.add('Verse 2', at=41)
section.add('Outro', at=49)
)";
}
