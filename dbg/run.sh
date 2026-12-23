export MSYS2_ARG_CONV_EXCL='*'
one() { o=dbg/o/$(echo $1 | tr / _).obj; x=""; case $1 in *Avx2*) x=-arch:AVX2;; esac
  cl -nologo -std:c++20 -EHsc -MD -O2 -Ob2 -DNDEBUG -DWIN32 -D_WINDOWS -DPFFFT_STATIC_DEFINE $x -Z7 -Isrc -Itests -Itests/dsp -Idbg -Idbg/pffft/include -c $1 -Fo$o > $o.log 2>&1 || { echo "FAILED $1"; grep error $o.log | head -3; }; }
export -f one; mkdir -p dbg/o
(find src/dsp -name "*.cpp"; echo tests/dsp/filter_test.cpp; echo tests/dsp/DeviceTests.cpp; echo tests/dsp/EffectMeasurements.cpp; echo dbg/catch_amalgamated.cpp) | xargs -P4 -I{} bash -c 'one {}'
for f in pffft pffft_common; do cl -nologo -O2 -MD -DNDEBUG -DPFFFT_COMMON_NO_DOUBLE -DPFFFT_DISABLE_WIDE -DPFFFT_STATIC_DEFINE -D_USE_MATH_DEFINES -Idbg/pffft/include -Idbg/pffft/include/pffft -c dbg/pffft/src/$f.c -Fodbg/o/$f.obj > /dev/null; done
"$(dirname "$(which cl)")/link" -nologo -OUT:t.exe -DEBUG -OPT:REF -OPT:ICF -SUBSYSTEM:CONSOLE dbg/o/*.obj | head -20
for t in "a bypassed filter is bit exact at its reported latency" "the ladder oscillates in tune"; do ./t.exe "$t" | tail -8; echo "exit $?"; done
"/c/Program Files (x86)/Windows Kits/10/Debuggers/x64/cdb.exe" -g -G -lines -c ".lines -e; .lastevent; r; r xmm0,xmm1; kn 20; u @rip-60 @rip+20; q" t.exe -b "a bypassed filter is bit exact at its reported latency" | sed -n '/ModLoad.*VCRUNTIME140_1/,$p' | grep -v NatVis
true
