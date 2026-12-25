#!/bin/bash
# Makes the archive that people download: a folder with the program, its sounds and a script that adds it to the menu.
#   tools/linux/pack.sh <build folder> <archive, ending in .tar.xz>
set -euo pipefail

if [ $# -ne 2 ]; then
    sed -n '2,3s/^# *//p' "$0" >&2
    exit 2
fi

root=$(cd "$(dirname "$0")/../.." && pwd)
built=$1/src/app/SpritzDAW_artefacts/Release
folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT

mkdir "$folder/SpritzDAW"
cp "$built/SpritzDAW" "$1/src/mcp/daw-mcp" "$root/LICENSE" "$1/Licenses.txt" "$root/tools/linux/install.sh" "$folder/SpritzDAW/"
strip "$folder/SpritzDAW/SpritzDAW" "$folder/SpritzDAW/daw-mcp"
cp -r "$built/Sounds" "$folder/SpritzDAW/"
cp "$root/assets/icon/app.png" "$folder/SpritzDAW/icon.png"
tar -C "$folder" --owner=0 --group=0 -cJf "$2" SpritzDAW
