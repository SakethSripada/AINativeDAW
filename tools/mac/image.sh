#!/bin/bash
# Makes the disk image that people download: the application beside a link to the Applications folder.
#   tools/mac/image.sh <SpritzDAW.app> <image, ending in .dmg>
#
# With SIGN_IDENTITY the image is signed. With APPLE_ID, APPLE_TEAM and APPLE_PASSWORD, an app-specific password, Apple
# also notarizes it, which takes a few minutes, and the answer is stapled to it so that it opens without a connection.
set -euo pipefail

if [ $# -ne 2 ]; then
    sed -n '2,6s/^# *//p' "$0" >&2
    exit 2
fi

app=$1
image=$2
folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT

ditto "$app" "$folder/SpritzDAW.app"
ln -s /Applications "$folder/Applications"
rm -f "$image"
hdiutil create -volname SpritzDAW -srcfolder "$folder" -fs HFS+ -format ULFO -quiet "$image"

if [ -n "${SIGN_IDENTITY:-}" ]; then
    codesign --force --sign "$SIGN_IDENTITY" --timestamp "$image"

    if [ -n "${APPLE_ID:-}" ]; then
        xcrun notarytool submit "$image" --apple-id "$APPLE_ID" --team-id "$APPLE_TEAM" --password "$APPLE_PASSWORD" --wait
        xcrun stapler staple "$image"
        spctl --assess --type open --context context:primary-signature --verbose "$image"
    fi
fi
