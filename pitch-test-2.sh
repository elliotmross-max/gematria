#!/bin/sh
# Gematria: replace the broken section 8 with an inlined version.
# The previous attempt nested f_of() inside a block -- a GCC extension that
# clang rejects ("function definition is not allowed here").
#
# Run from the repo root:  sh pitch-test-2.sh
set -e
[ -f tests/test_gematria.c ] || { echo "run from the repo root"; exit 1; }

python3 - <<'PYEOF'
p = 'tests/test_gematria.c'
s = open(p).read()

# Cut the whole previous section 8: from its puts() to the block's closing brace.
start = s.find('    puts("\\n== 8.')
if start < 0:
    print('REFUSE: no section 8 to replace'); raise SystemExit(1)
end = s.find('    return 0;', start)
if end < 0:
    print('REFUSE: no closing return after section 8'); raise SystemExit(1)

section = r'''    puts("\n== 8. PITCH VOICE ratios (440 Hz in; expect 220 / ~293 / 440 / 660 / 880)");
    {
        static const char *pvnames[] = { "1", "2", "3", "4", "5" };
        for (int pvi = 0; pvi < 5; pvi++) {
            void *i = api->create_instance(".", "{}");
            for (int k = 0; ALLZERO_FLOATS[k]; k++) api->set_param(i, ALLZERO_FLOATS[k], "0");
            api->set_param(i, "pitch_voice", pvnames[pvi]);
            int16_t *o = render(i, 1, T);
            /* Zero crossings over the last two thirds: crude, but it tells
             * flat-from-transposed apart, which is the question here. */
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
print('ok  section 8 replaced (inlined)')
PYEOF

echo
echo "== build + section 8"
tests/run.sh 2>&1 | grep -E "error|pitch_voice|==" | head -14
