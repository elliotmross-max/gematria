#!/usr/bin/env bash
set -euo pipefail
sum() { shasum -a 256 "$1" | cut -d' ' -f1; }
want() { [ "$(sum "$1")" = "$2" ] || { echo "MISMATCH: $1 is not the expected pre-image"; exit 1; }; }
want src/gematria.c         690268e02aeb8b756c88d7385138b7e3828c3a4b8240b4a31f43b6b98c87bb26
want src/schwung_gematria.c 978e7054d5919b8933005bd75feec133bc2bc9b7edc0522927ef3c9ef4c2d4ec
want tests/test_gematria.c  da08ebb02413764ccab3cdabd28895276487c877af0dc3b36d59aa60cb3a7288
git apply --check gematria-speed-fix.patch && git apply gematria-speed-fix.patch && echo applied
