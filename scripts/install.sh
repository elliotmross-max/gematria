#!/bin/sh
# Staged, atomic install to the Move. Never overwrites a mapped .so in place.
set -e
cd "$(dirname "$0")/.."
HOST=${MOVE_HOST:-ableton@move.local}
[ -f dist/gematria/gematria.so ] || { echo "run ./build.sh first"; exit 1; }
tar czf dist/gematria-module.tar.gz -C dist gematria
scp dist/gematria-module.tar.gz "$HOST":/tmp/
ssh "$HOST" 'set -e
D=/data/UserData/schwung/modules/audio_fx/gematria
S=/data/UserData/.gm-stage
rm -rf "$S"; mkdir -p "$D" "$S"
tar xzf /tmp/gematria-module.tar.gz -C "$S"
mv -f "$S/gematria/gematria.so"  "$D/gematria.so"
mv -f "$S/gematria/module.json"  "$D/module.json"
rm -rf "$S"; sync
/data/UserData/schwung/restart-move.sh
echo installed-and-restarted'
