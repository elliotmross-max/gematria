#!/usr/bin/env bash
set -euo pipefail
export COPYFILE_DISABLE=1
cd "$(dirname "$0")"
IMAGE="${GEMATRIA_BUILD_IMAGE:-gematria-builder}"
docker build -t "$IMAGE" -f scripts/Dockerfile .
docker run --rm -v "$PWD":/w -w /w "$IMAGE" bash -lc '
  set -euo pipefail
  mkdir -p build/pack
  aarch64-linux-gnu-gcc -Ofast -shared -fPIC -march=armv8-a -mtune=cortex-a72 \
      -fomit-frame-pointer -fno-stack-protector -DNDEBUG -fvisibility=hidden \
      -I vendor/schwung -I src -o build/pack/gematria.so \
      src/schwung_gematria.c src/gematria.c src/gematria_reverb.c -lm
  aarch64-linux-gnu-strip --strip-unneeded build/pack/gematria.so
  echo "--- exported symbols ---"
  aarch64-linux-gnu-nm -D --defined-only build/pack/gematria.so | awk "{print \$3}"
  aarch64-linux-gnu-nm -D --defined-only build/pack/gematria.so | awk "{print \$3}" | grep -qx move_audio_fx_init_v2 \
    || { echo "FATAL: move_audio_fx_init_v2 not exported" >&2; exit 1; }
  echo "OK: entry point is move_audio_fx_init_v2"
  [ -f src/help.json ] && cp src/help.json build/pack/
cp module.json build/pack/
'
cp web_ui.html remote-ui.css remote-ui.js remote-ui-schema.json build/pack/
rm -rf dist/gematria dist/gematria-module.tar.gz
mkdir -p dist/gematria
cp build/pack/* dist/gematria/
(cd dist && tar --no-mac-metadata -czf gematria-module.tar.gz gematria/)
echo "packaged"; ls -la dist/gematria
