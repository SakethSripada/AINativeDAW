#!/bin/bash
# Makes the finished application out of a build: with daw-mcp and the sounds inside, and signed.
#   tools/mac/pack.sh <build folder> <where the application goes, ending in .app>
#
# SIGN_IDENTITY names a Developer ID certificate in the keychain. Without it the application is signed only for the
# machine it runs on, and a Mac that downloads it asks before opening it the first time.
set -euo pipefail

if [ $# -ne 2 ]; then
    sed -n '2,6s/^# *//p' "$0" >&2
    exit 2
fi

build=$1
app=$2
built=$build/src/app/SpritzDAW_artefacts/Release/SpritzDAW.app
identity=${SIGN_IDENTITY:--}

# Notarization asks for the hardened runtime and a time from Apple's server.
options=()
[ "$identity" = - ] || options=(--options runtime --timestamp)

# Works on a copy, since a signature would be broken by the next build.
rm -rf "$app"
ditto "$built" "$app"
cp "$build/src/mcp/daw-mcp" "$app/Contents/MacOS/"

codesign --force --sign "$identity" ${options[@]+"${options[@]}"} "$app/Contents/MacOS/daw-mcp"
codesign --force --sign "$identity" ${options[@]+"${options[@]}"} --entitlements "$(dirname "$0")/application.entitlements" "$app"
codesign --verify --deep --strict "$app"
