#!/bin/sh
# Gematria: sweep all five Patterns and all six Echo Divisions.
#
# Neither has ever been measured as a set: the harness used pattern "Rev" as a
# fixed setup on one row, and changed pattern only from index 0 to 3 in the
# plain pass. This measures every option with the echo loud in the mix, so a
# setting that does nothing shows up as a zero.
#
# Run from the repo root:  sh pattern-div-test.sh
set -e
[ -f tests/test_gematria.c ] || { echo "run from the repo root"; exit 1; }

python3 - <<'PYEOF'
p = 'tests/test_gematria.c'
s = open(p).read()
anchor = '    return 0;\n}\n'
if s.count(anchor) != 1:
    print('REFUSE anchor, matches = %d' % s.count(anchor)); raise SystemExit(1)

section = r'''
    puts("\n== 9. PATTERN and ECHO DIVISION, each option against the first");
    {
        /* Wet-only and a long feedback so the repeats are the whole signal:
         * at the default mix the dry path hides every timing change. */
        static const char *pat[] = { "Fwd","Rev","Pend","Step","Stutr" };
        static const char *div[] = { "1/16","1/8","3/16","1/4","3/8","1/2" };
        int16_t *base = NULL;

        puts("  -- pattern (echo_div fixed at 1/4)");
        for (int i = 0; i < 5; i++) {
            void *in = api->create_instance(".", "{}");
            api->set_param(in, "mix", "1.0");
            api->set_param(in, "echo_level", "0.9");
            api->set_param(in, "echo_fb", "0.6");
            api->set_param(in, "echo_div", "1/4");
            api->set_param(in, "pattern", pat[i]);
            int16_t *o = render(in, 1, T);
            if (i == 0) { base = o; } else {
                int maxd = 0;
                for (int j = 0; j < T * 2; j++) {
                    int d = abs(o[j] - base[j]); if (d > maxd) maxd = d;
                }
                printf("   pattern %-6s vs Fwd   %6d %s\n", pat[i], maxd,
                       maxd ? "ok" : "<-- DEAD");
                free(o);
            }
            api->destroy_instance(in);
        }
        if (base) free(base);

        puts("  -- echo_div (pattern fixed at Fwd)");
        for (int i = 0; i < 6; i++) {
            void *in = api->create_instance(".", "{}");
            api->set_param(in, "mix", "1.0");
            api->set_param(in, "echo_level", "0.9");
            api->set_param(in, "echo_fb", "0.6");
            api->set_param(in, "pattern", "Fwd");
            api->set_param(in, "echo_div", div[i]);
            int16_t *o = render(in, 1, T);
            if (i == 0) { base = o; } else {
                int maxd = 0;
                for (int j = 0; j < T * 2; j++) {
                    int d = abs(o[j] - base[j]); if (d > maxd) maxd = d;
                }
                printf("   echo_div %-6s vs 1/16  %6d %s\n", div[i], maxd,
                       maxd ? "ok" : "<-- DEAD");
                free(o);
            }
            api->destroy_instance(in);
        }
        if (base) free(base);
    }

'''
open(p, 'w').write(s.replace(anchor, section + anchor))
print('ok  section 9 appended')
PYEOF

echo
echo "== section 9"
tests/run.sh 2>&1 | sed -n '/== 9/,/== 1/p' | head -16
