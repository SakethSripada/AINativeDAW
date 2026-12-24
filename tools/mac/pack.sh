#!/bin/bash
# Makes the finished application out of a build: with daw-mcp and the sounds inside, and signed.
#   tools/mac/pack.sh <build folder> <where the application goes, ending in .app>
set -euo pipefail

if [ $# -ne 2 ]; then
    sed -n '2,3s/^# *//p' "$0" >&2
    exit 2
fi

build=$1
app=$2
built=$build/src/app/AINativeDAW_artefacts/Release/AINativeDAW.app

# Works on a copy, since a signature would be broken by the next build.
rm -rf "$app"
ditto "$built" "$app"
cp "$build/src/mcp/daw-mcp" "$app/Contents/MacOS/"

# Signed only for the machine it runs on. A Mac that downloads it asks before opening it the first time.
codesign --force --sign - "$app/Contents/MacOS/daw-mcp"
codesign --force --sign - --entitlements "$(dirname "$0")/application.entitlements" "$app"
codesign --verify --deep --strict "$app"
