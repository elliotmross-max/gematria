#!/bin/sh
# Gematria: one-shot audit against HANDOFF.md. Read-only except the first commit.
# Run from the repo root:  sh audit.sh
cd "$(dirname "$0")" 2>/dev/null
[ -f src/gematria.c ] || { echo "run this from the gematria repo root"; exit 1; }

echo "== COMMIT pending echo work"
git add -A && git commit -qm "echo: fractional fade offsets (no effect on measured step)" && echo committed || echo "nothing to commit"

echo; echo "== TEST CONSTANTS (render length vs block size)"
grep -n "define T \|define T\t\|define BLK\|define SR\|define NA" tests/test_gematria.c

echo; echo "== SHORT BLOCK: fixed sizes in engine/wrapper"
grep -n "128\|\[BLK\]\|GM_BLOCK\|tmp_l\[\|frames_max" src/gematria.c src/schwung_gematria.c | head -15

echo; echo "== 6.1 LEAK: free() in destroy vs allocations"
printf "frees in gematria_destroy: "; sed -n '/void gematria_destroy/,/^}/p' src/gematria.c | grep -c "free("
grep -c "malloc\|calloc" src/gematria.c src/gematria_reverb.c

echo; echo "== 6.2 TEMPO"
grep -n "get_bpm\|g_host_bpm" src/schwung_gematria.c | head

echo; echo "== 6.3 PARAMS (uses=1 means setter only, no DSP)"
for k in swing predelay width filt_type order shape sweep_depth link dyn_sens makeup; do
  printf "%-12s uses=%s\n" "$k" "$(grep -c "p_$k\b" src/gematria.c)"
done

echo; echo "== 6.7 LEGACY"
printf "KL_/HW_/gm_reloop refs: "; grep -c "KL_\|HW_\|gm_reloop" src/gematria.c
ls src/gematria_state.h 2>&1

echo; echo "== 8 REPO FILES"
for f in LICENSE .github/workflows scripts/install.sh help.json vendor/schwung/audio_fx_api_v2.h; do
  [ -e "$f" ] && echo "present  $f" || echo "MISSING  $f"
done
printf "module.json bytes (limit 8192): "; wc -c < module.json
grep -o '"description": *"[^"]*"' module.json | head -1

echo; echo "== GATES"
printf "build errors/warnings: "; ./build.sh 2>&1 | grep -cE "error|warning"
tests/run.sh 2>&1 | grep -E "FAIL|steps>1500: [1-9]" | head -5
git status --short | head
echo "== done"
