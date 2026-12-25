#!/bin/bash
# Adds SpritzDAW to the menu of this user, and opens projects with it. The program stays in this folder; run this again
# after moving it. ./install.sh --remove takes the entries away.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
data=${XDG_DATA_HOME:-$HOME/.local/share}
entry=$data/applications/spritzdaw.desktop
type=$data/mime/packages/spritzdaw.xml

if [ "${1:-}" = --remove ]; then
    rm -f "$entry" "$type"
else
    mkdir -p "$(dirname "$entry")" "$(dirname "$type")"
    cat > "$entry" <<END
[Desktop Entry]
Type=Application
Name=SpritzDAW
Comment=Make beats, songs and remixes
Exec="$here/SpritzDAW" %f
Icon=$here/icon.png
Categories=AudioVideo;Audio;Music;Sequencer;
MimeType=application/x-spritz;
END
    cat > "$type" <<END
<?xml version="1.0" encoding="UTF-8"?>
<mime-info xmlns="http://www.freedesktop.org/standards/shared-mime-info">
  <mime-type type="application/x-spritz">
    <comment>SpritzDAW project</comment>
    <glob pattern="*.spritz"/>
  </mime-type>
</mime-info>
END
fi

! command -v update-mime-database > /dev/null || update-mime-database "$data/mime"
! command -v update-desktop-database > /dev/null || update-desktop-database "$data/applications"
