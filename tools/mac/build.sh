#!/bin/bash
# Builds the application on this Mac and puts it into the Applications folder.
#
#   tools/mac/build.sh [--sounds <file> | --no-sounds] [--to <folder>]
#
#   --sounds <file>   takes the recorded instruments from this archive (sounds-1.zip)
#   --no-sounds       builds without recorded instruments, so without a piano
#   --to <folder>     puts the application there instead of into Applications
#
# Without --sounds the archive is downloaded once with GitHub's gh tool, which has to be signed in.
set -euo pipefail

stop()
{
    printf '%s\n' "$@" >&2
    exit 1
}

sounds=(-DDAW_FETCH_SOUNDS=ON -DDAW_SOUND_ARCHIVE=)
fetches=yes
folder=/Applications

while [ $# -gt 0 ]; do
    case $1 in
        --sounds)
            [ -f "${2:-}" ] || stop "There is no file '${2:-}'."
            sounds=(-DDAW_FETCH_SOUNDS=OFF "-DDAW_SOUND_ARCHIVE=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")")
            fetches=no
            shift 2 ;;
        --no-sounds)
            sounds=(-DDAW_FETCH_SOUNDS=OFF -DDAW_SOUND_ARCHIVE=)
            fetches=no
            shift ;;
        --to)
            [ -d "${2:-}" ] || stop "There is no folder '${2:-}'."
            folder=$(cd "$2" && pwd)
            shift 2 ;;
        *)
            sed -n '2,11s/^# \{0,1\}//p' "$0" >&2
            exit 2 ;;
    esac
done

[ "$(uname)" = Darwin ] || stop "This script is for macOS; README.md says how to build elsewhere."
[ -w "$folder" ] || stop "You can't write to $folder. Choose another place, for example: --to ~/Applications"

# Everything that is missing is named at once.
missing=()
xcrun --find clang++ > /dev/null 2>&1 || missing+=("Apple's compiler: xcode-select --install")
command -v ninja > /dev/null || missing+=("Ninja: brew install ninja")

if ! command -v cmake > /dev/null; then
    missing+=("CMake: brew install cmake")
else
    version=$(cmake --version | sed -n '1s/[^0-9]*\([0-9]*\)\.\([0-9]*\).*/\1 \2/p')
    [ "${version% *}" -gt 3 ] || [ "${version#* }" -ge 28 ] || missing+=("CMake 3.28 or newer: brew upgrade cmake")
fi

if [ $fetches = yes ]; then
    if ! command -v gh > /dev/null; then
        missing+=("GitHub's tool, for the sounds: brew install gh, then gh auth login (or build with --no-sounds)")
    elif ! gh auth status > /dev/null 2>&1; then
        missing+=("Signing in to GitHub, for the sounds: gh auth login (or build with --no-sounds)")
    fi
fi

[ ${#missing[@]} -eq 0 ] || stop "Install these first, then run this again:" "${missing[@]/#/  }"

cd "$(dirname "$0")/../.."
build=build-mac
name=AINativeDAW.app

cmake -S . -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDAW_BUILD_TESTS=OFF "${sounds[@]}"
cmake --build $build --target AINativeDAW daw-mcp
tools/mac/pack.sh $build "$build/$name"

! pgrep -x AINativeDAW > /dev/null || stop "It is built. Quit the running AINativeDAW, then run this again to replace it."

rm -rf "${folder:?}/$name"
ditto "$build/$name" "$folder/$name"
echo "Done: $folder/$name"
