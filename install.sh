#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 giacintop89
# Replaces BrickTable on the card of a TrimUI connected to the Mac in USB Storage mode.
# Backup first, personal settings and tables kept, copy verified. Usage: ./install.sh [--wait] [volume]
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
WAIT=0; [ "${1:-}" = "--wait" ] && { WAIT=1; shift; }
VOLUME=${1:-/Volumes/SDCARD}
DEST="$VOLUME/Apps/BrickTable"; SRC="$HERE/Apps/BrickTable"
PRESETS="FILTER.txt" # USER.txt and any other file belong to the user
FILES="bricktable launch.sh config.json icon.png README.txt LICENSE.txt"
if [ "$WAIT" = 1 ]; then until [ -f "$DEST/launch.sh" ]; do sleep 3; done; sleep 3; fi
[ -f "$DEST/launch.sh" ] || { echo "BrickTable not found in $DEST: connect the TrimUI in USB Storage mode."; exit 1; }
BACKUP="$HERE/backup/card-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$BACKUP" # Tables is left out: only its AKWF folder is written, and it is part of the package
for item in "$DEST"/*; do case "$(basename "$item")" in Tables) ;; *) cp -RX "$item" "$BACKUP/";; esac; done
echo "Backup: $BACKUP"
for f in $FILES; do # copy beside the old file, verify, then replace it
    cp -X "$SRC/$f" "$DEST/$f.new"
    cmp "$SRC/$f" "$DEST/$f.new"
    mv -f "$DEST/$f.new" "$DEST/$f"
done
chmod +x "$DEST/bricktable" "$DEST/launch.sh" 2>/dev/null || true
mkdir -p "$DEST/Tables/AKWF" "$DEST/Presets" "$DEST/Phrases" # Phrases belongs to the user
for f in $PRESETS; do cp -X "$SRC/Presets/$f" "$DEST/Presets/$f"; done
for f in "$SRC/Tables/AKWF"/*; do cp -X "$f" "$DEST/Tables/AKWF/"; done
sync
for f in $PRESETS; do cmp "$SRC/Presets/$f" "$DEST/Presets/$f"; done
for f in "$SRC/Tables/AKWF"/*; do cmp "$f" "$DEST/Tables/AKWF/$(basename "$f")"; done
for f in $FILES; do cmp "$SRC/$f" "$DEST/$f"; done
if [ -f "$BACKUP/settings.cfg" ]; then cmp "$BACKUP/settings.cfg" "$DEST/settings.cfg"; echo "Settings kept."; fi
echo "Installed and verified: $(strings -a "$DEST/bricktable" | grep -oE 'BrickTable 0\.[0-9.]+' | head -1). Eject the card before unplugging."
