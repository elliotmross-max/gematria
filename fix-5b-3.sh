#!/bin/sh
# Gematria: 5b, corrected sweep values.
#
# The loop swept every key with "0.9"/"0.0". For an enum that is not an option
# name, and the strtol fallback now rejects it -- so six rows were never swept
# at all, and their zero readings measured nothing.
#
# Each row now carries its own low/high pair, by name for enums.
#
# Run from the repo root:  sh fix-5b-3.sh
set -e
[ -f tests/test_gematria.c ] || { echo "run from the repo root"; exit 1; }

python3 - <<'PYEOF'
p = 'tests/test_gematria.c'
s = open(p).read()

old_table = s[s.index('            static const char *gate[][7] = {'):s.index('            for (int g = 0; gate[g][0]; g++) {')]

new_table = '''            /* { key, setup1_k, setup1_v, setup2_k, setup2_v, setup3_k, setup3_v,
             *   low, high }  -- enums swept by NAME, floats by value. */
            static const char *gate[][9] = {
              /* compressor: circuit Off bypasses it entirely */
              { "circuit",  "dynamics","0.8",  "circuit","FET",  0,0,  "Off","FET" },
              { "dynamics", "circuit", "FET",  "dynamics","0.8", 0,0,  "0.0","0.8" },
              { "makeup",   "circuit", "FET",  "dynamics","0.8", 0,0,  "0.0","0.9" },
              /* swing: reaches the slow clock; needs a slot aimed at it */
              { "swing",    "s1_src",  "ClkA", "s1_dst","Swing","s1_amt","0.9", "0.0","0.9" },
              /* shape: drives the LFO waveform, needs depth to be audible */
              { "shape",    "s1_src",  "ClkA", "s1_dst","Cutoff","s1_amt","0.9", "Sine","Square" },
              /* predelay: needs the reverb actually running */
              { "predelay", "reverb",  "0.9",  "reverb_decay","0.9", 0,0,  "0.0","0.9" },
              /* slot 1, with the slot complete */
              { "s1_src",   "s1_dst",  "Cutoff","s1_amt","0.9",  0,0,  "None","ClkA" },
              { "s1_dst",   "s1_src",  "ClkA",  "s1_amt","0.9",  0,0,  "None","Cutoff" },
              { "s1_amt",   "s1_src",  "ClkA",  "s1_dst","Cutoff",0,0,  "0.0","0.9" },
              /* slot 2, same */
              { "s2_src",   "s2_dst",  "Cutoff","s2_amt","0.9",  0,0,  "None","ClkA" },
              { "s2_dst",   "s2_src",  "ClkA",  "s2_amt","0.9",  0,0,  "None","Cutoff" },
              { "s2_amt",   "s2_src",  "ClkA",  "s2_dst","Cutoff",0,0,  "0.0","0.9" },
              { 0,0,0,0,0,0,0,0,0 }
            };
'''
s = s.replace(old_table, new_table)

old_line = '                    api->set_param(i, gate[g][0], lo ? "0.9" : "0.0");'
new_line = '''                    /* sweep the key by its own pair: enums take names, so
                     * a float string never matched and the row measured
                     * nothing. */
                    api->set_param(i, gate[g][0], lo ? gate[g][8] : gate[g][7]);'''
if s.count(old_line) != 1:
    print('REFUSE sweep line, matches = %d' % s.count(old_line))
    raise SystemExit(1)
s = s.replace(old_line, new_line)

open(p, 'w').write(s)
print('ok  5b sweeps each key by name or value')
PYEOF

echo
echo "== 5b"
tests/run.sh 2>&1 | sed -n '/== 5b/,/== 5/p' | head -18
