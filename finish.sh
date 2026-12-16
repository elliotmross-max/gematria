#!/bin/sh
# Gematria: finish pass, part 1.
#   A. Adds the missing repo files that need no engine knowledge, fixes the
#      stale description, commits.
#   B. Writes finish-report.txt: the exact code the engine fixes must be
#      written against (leak, tempo, dead controls, legacy, short block).
# Run from the repo root:  sh finish.sh
set -e
[ -f src/gematria.c ] && [ -f module.json ] || { echo "run from the gematria repo root"; exit 1; }
git diff --quiet && git diff --cached --quiet || { echo "tree is dirty: commit first"; exit 1; }

# ---------------------------------------------------------------- A. repo files
if [ ! -f LICENSE ]; then
cat > LICENSE <<'EOF'
MIT License

Copyright (c) 2026 Moongriffin

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
EOF
echo "added LICENSE"
fi

mkdir -p scripts
if [ ! -f scripts/install.sh ]; then
cat > scripts/install.sh <<'EOF'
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
EOF
chmod +x scripts/install.sh
echo "added scripts/install.sh"
fi

mkdir -p .github/workflows
if [ ! -f .github/workflows/ci.yml ]; then
cat > .github/workflows/ci.yml <<'EOF'
name: ci
on: [push, pull_request]
jobs:
  native-harness:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - run: python3 tools/gen.py && git diff --exit-code src/gematria_ui.h src/gematria_names.h
      - run: sh tests/run.sh | tee harness.txt
      - run: "! grep -q FAIL harness.txt"
EOF
echo "added .github/workflows/ci.yml"
fi

python3 - <<'PY'
p = 'module.json'; s = open(p).read()
old = "Three machines on one fixed grid, with a two-character filter, a clocked echo and reverb, and a switchable compressor."
new = "Clocked echo, reverb, filter and compressor with a two-slot mod matrix, locked to host tempo."
if old in s:
    s = s.replace(old, new); open(p, 'w').write(s); print("description updated")
else:
    print("description: not the stale text, left alone")
print("module.json bytes:", len(s.encode()), "(limit 8192)")
PY

git add LICENSE scripts/install.sh .github/workflows/ci.yml module.json
git commit -qm "repo: LICENSE, staged install script, CI, current description" && echo committed || true

# ---------------------------------------------------------------- B. report
set +e          # a grep with no match must not abort the report
R=finish-report.txt
{
echo "### md5"; md5 -q src/gematria.c 2>/dev/null || md5sum src/gematria.c
echo; echo "### harness render length"; grep -n "T \?=\|define T\b\|int T\b\|T = " tests/test_gematria.c | head -5
echo; echo "### create (allocations)"; sed -n '/gematria_create(/,/^}/p' src/gematria.c
echo; echo "### destroy"; sed -n '/void gematria_destroy/,/^}/p' src/gematria.c
echo; echo "### reverb alloc/free"; grep -n "alloc\|free(" src/gematria_reverb.c
echo; echo "### wrapper: host, tempo, process_block"; grep -n "host\b\|host->\|g_host_bpm\|g_note_armed\|g_midi_out\|process_block\|static .*host" src/schwung_gematria.c
sed -n '/static void.*process_block\|static void gmt_process/,/^}/p' src/schwung_gematria.c
echo; echo "### dead controls"; grep -n "p_swing\|p_width\|p_makeup\|sweep_depth" src/gematria.c src/schwung_gematria.c module.json pages.json
echo; echo "### render tail (last-frame handling)"; sed -n '/void gematria_render/,/^}/p' src/gematria.c | tail -40
echo; echo "### legacy"; grep -n "KL_\|HW_\|gm_reloop" src/gematria.c
} > "$R" 2>&1
echo; echo "wrote $R ($(wc -l < $R) lines) - upload it"
