#!/bin/sh
# Gematria: fix section 5b -- `keep` was declared inside the lo==0 branch, so
# it was out of scope where the diff compared against it.
#
# Run from the repo root:  sh fix-5b.sh
set -e
[ -f tests/test_gematria.c ] || { echo "run from the repo root"; exit 1; }

python3 - <<'PYEOF'
p = 'tests/test_gematria.c'
s = open(p).read()

old = '''                int maxd = 0;
                for (int lo = 0; lo < 2; lo++) {
                    void *i = api->create_instance(".", "{}");
                    api->set_param(i, "mix", "1.0");
                    api->set_param(i, gate[g][1], gate[g][2]);
                    api->set_param(i, gate[g][3], gate[g][4]);
                    api->set_param(i, gate[g][0], lo ? "0.9" : "0.0");
                    int16_t *o = render(i, 1, T);
                    /* for a key that is already the gate, compare against its own low */
                    if (lo == 0) { static int16_t *keep; keep = o; continue; }
                    for (int j = 0; j < T * 2; j++) {
                        int d = abs(o[j] - keep[j]); if (d > maxd) maxd = d;
                    }
                    free(keep); free(o); api->destroy_instance(i);
                }'''

new = '''                int maxd = 0;
                int16_t *keep = NULL;
                for (int lo = 0; lo < 2; lo++) {
                    void *i = api->create_instance(".", "{}");
                    api->set_param(i, "mix", "1.0");
                    api->set_param(i, gate[g][1], gate[g][2]);
                    api->set_param(i, gate[g][3], gate[g][4]);
                    api->set_param(i, gate[g][0], lo ? "0.9" : "0.0");
                    int16_t *o = render(i, 1, T);
                    if (lo == 0) { keep = o; continue; }
                    if (keep) {
                        for (int j = 0; j < T * 2; j++) {
                            int d = abs(o[j] - keep[j]); if (d > maxd) maxd = d;
                        }
                    }
                    free(keep); keep = NULL;
                    free(o); api->destroy_instance(i);
                }'''

if s.count(old) != 1:
    print('REFUSE 5b scope fix, matches = %d' % s.count(old))
    raise SystemExit(1)
open(p, 'w').write(s.replace(old, new))
print('ok  keep hoisted out of the lo loop')
PYEOF

echo
echo "== 5b"
tests/run.sh 2>&1 | sed -n '/== 5b/,/== 6/p' | head -16
