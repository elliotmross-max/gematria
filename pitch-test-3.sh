#!/bin/sh
# Gematria: section 8, corrected.
#
# The previous version measured nothing: ALLZERO_FLOATS includes "echo_level",
# and gm_echo opens with `if (wet <= 0.0001f) return;` -- so the echo bypassed
# and all five ratios read the dry 440 Hz.
#
# This version zeroes everything EXCEPT echo_level and echo_fb, so there is a
# repeat to resample, and reads the dominant frequency the way the rest of the
# harness does.
#
# Run from the repo root:  sh pitch-test-3.sh
set -e
[ -f tests/test_gematria.c ] || { echo "run from the repo root"; exit 1; }

python3 - <<'PYEOF'
p = 'tests/test_gematria.c'
s = open(p).read()

start = s.find('    puts("\\n== 8.')
if start < 0:
    print('REFUSE: no section 8 to replace'); raise SystemExit(1)
end = s.find('    return 0;', start)
if end < 0:
    print('REFUSE: no closing return after section 8'); raise SystemExit(1)

section = r'''    puts("\n== 8. PITCH VOICE ratios (440 Hz in; expect 220 / ~293 / 440 / 660 / 880)");
    {
        static const char *pvnames[] = { "1", "2", "3", "4", "5" };
        /* Zero everything except the echo itself: echo_level gates the whole
         * stage, so zeroing it made the previous run measure the dry path. */
        static const char *KEEP[] = { "echo_level", "echo_fb", NULL };
        for (int pvi = 0; pvi < 5; pvi++) {
            void *i = api->create_instance(".", "{}");
            for (int k = 0; ALLZERO_FLOATS[k]; k++) {
                int keep = 0;
                for (int q = 0; KEEP[q]; q++) if (!strcmp(ALLZERO_FLOATS[k], KEEP[q])) keep = 1;
                if (!keep) api->set_param(i, ALLZERO_FLOATS[k], "0");
            }
            api->set_param(i, "echo_level", "0.9");
            api->set_param(i, "echo_fb",    "0.5");
            api->set_param(i, "mix",        "1.0");   /* wet only: hear the repeat */
            api->set_param(i, "pitch_voice", pvnames[pvi]);
            int16_t *o = render(i, 1, T);
            int last = 0, zc = 0;
            for (int j = T / 3; j < T; j++) {
                int v = o[j * 2];
                if ((v >= 0) != (last >= 0)) zc++;
                last = v;
            }
            double f = (double)zc * (double)SR / (2.0 * (double)(T - T / 3));
            printf("   pitch_voice %s  %8.1f Hz  (%d zero crossings)\n", pvnames[pvi], f, zc);
            free(o); api->destroy_instance(i);
        }
    }

'''
open(p, 'w').write(s[:start] + section + s[end:])
print('ok  section 8: keep the echo alive')
PYEOF

echo
echo "== section 8"
tests/run.sh 2>&1 | grep -E "error|pitch_voice [0-9]|== 8" | head -10
