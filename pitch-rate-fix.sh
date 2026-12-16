#!/bin/sh
# Gematria: correct the Pitch Voice read rate.
#
# Convention, confirmed in the source:
#   read = (echo_w + (unsigned)echo_rd_l) & mask
#   echo_w advances 1 per output sample
# so the offset must advance by (pr - 1), not by -pr.
#
# Current:  echo_rd_l -= pr        -> absolute read advance 1 - pr
# Correct:  echo_rd_l += pr - 1.0  -> absolute read advance pr
#
# Expect, measured in isolation: 220 / ~293 / 440 / 660 / 880 Hz.
#
# Run from the repo root:  sh pitch-rate-fix.sh
set -e
[ -f src/gematria.c ] || { echo "run from the repo root"; exit 1; }

python3 - <<'PYEOF'
p = 'src/gematria.c'
s = open(p).read()
old = "            s->echo_rd_l -= (double)pr;\n            s->echo_rd_r -= (double)pr;"
new = ("            /* Offset is measured against echo_w, which already advances one\n"
       "             * per sample, so it must advance by (pr - 1). The old -= pr\n"
       "             * gave an absolute advance of 1 - pr: right only at pr 0.5. */\n"
       "            s->echo_rd_l += (double)pr - 1.0;\n"
       "            s->echo_rd_r += (double)pr - 1.0;")
if s.count(old) != 1:
    print('REFUSE pitch rate, matches = %d' % s.count(old))
    raise SystemExit(1)
open(p, 'w').write(s.replace(old, new))
print('ok  pitch rate')
PYEOF

echo
echo "== diff"
git diff -- src/gematria.c | head -30
echo
echo "== build"
./build.sh 2>&1 | grep -E "error|warning" | head -4 || echo clean
