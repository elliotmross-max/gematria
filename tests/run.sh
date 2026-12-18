#!/usr/bin/env bash
# Build the module natively (host compiler, not the aarch64 cross build) and
# run the harness against the real library. No Docker, no device.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/native
${CC:-cc} -O1 -g -Wall -Wextra -fPIC -shared -Werror -Wno-comment -I vendor/schwung -I src \
    -o build/native/gematria.so src/schwung_gematria.c src/gematria.c src/gematria_reverb.c -lm
${CC:-cc} -O1 -g -I vendor/schwung -Wno-comment -o build/native/test_gematria tests/test_gematria.c -ldl -lm
build/native/test_gematria build/native/gematria.so
