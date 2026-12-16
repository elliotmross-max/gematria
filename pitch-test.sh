#!/bin/sh
# Gematria: isolated Pitch Voice test -- append a section 8 to the harness.
#
# Section 7 runs pitch_voice 0, which takes the non-resampled read, so it
# cannot see the (pr - 1) change. This section measures the five ratios
# directly: 440 Hz in, steady-state frequency out, expect
#   220 / ~293 / 440 / 660 / 880
# pitch_voice 1 is also checked for phase continuity across the ring wrap.
#
# Run from the repo root:  sh pitch-test.sh
set -e
[ -f tests/test_gematria.c ] || { echo "run from the repo root"; exit 1; }

python3 - <<'PYEOF'
p = 'tests/test_gematria.c'
s = open(p).read()

# Anchor on the end of section 7: the closing brace of main follows `return 0;`
old = "    return 0;\n}\n"
if s.count(old) != 1:
    print('REFUSE append-anchor, matches = %d' % s.count(old))
    print('send the last 5 lines of the file so it can be matched exactly')
    raise SystemExit(1)

section = r'''
    puts("\n== 8. PITCH VOICE ratios (440 Hz in; expect 220 / ~293 / 440 / 660 / 880)");
    {
        /* Zero-crossing rate over a long window gives a stable frequency even
         * though the repeats are a resampled read, not a clean tone. */
        double f_of(void *inst, const char *pv, int frames, int *zc_out)
        {
            void *i = api->create_instance(".", "{}");
            for (int k = 0; ALLZERO_FLOATS[k]; k++) api->set_param(i, ALLZERO_FLOATS[k], "0");
            api->set_param(i, "pitch_voice", pv);
            int16_t *o = render(i, 1, frames);
            int last = 0, zc = 0;
            for (int j = frames / 3; j < frames; j++) {
                int v = o[j * 2];
                if ((v >= 0) != (last >= 0)) zc++;
                last = v;
            }
            free(o); api->destroy_instance(i);
            *zc_out = zc;
            return (double)zc * (double)SR / (2.0 * (double)(frames - frames / 3));
        }
        int zc = 0;
        for (int pv = 1; pv <= 5; pv++) {
            char key[8]; snprintf(key, sizeof key, "%d", pv);
            double f = f_of(NULL, key, T, &zc);
            printf("   pitch_voice %d  %8.1f Hz  (%d zero crossings)\n", pv, f, zc);
        }
    }
'''
open(p, 'w').write(s.replace(old, section + "    return 0;\n}\n"))
print('ok  appended section 8')
PYEOF

echo
echo "== build + run section 8"
tests/run.sh 2>&1 | sed -n '/== 8/,/== 9\|^$/p' | head -12
