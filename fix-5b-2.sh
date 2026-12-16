#!/bin/sh
# Gematria: 5b with complete modulation slots.
#
# gm_mod_sum needs a source, a destination AND a depth on the same slot, and it
# only adds to destinations the engine actually reads (the nine gm_mod_sum
# calls at 1096-1104; GM_DST_OUTPUT has none). Each row here configures the
# whole slot, so the key under test is measured with something to modulate.
#
# Run from the repo root:  sh fix-5b-2.sh
set -e
[ -f tests/test_gematria.c ] || { echo "run from the repo root"; exit 1; }

python3 - <<'PYEOF'
p = 'tests/test_gematria.c'
s = open(p).read()

old_table = '''            static const char *gate[][5] = {
              { "circuit",  "circuit",  "FET",     "dynamics",  "0.8" },
              { "dynamics", "circuit",  "FET",     "dynamics",  "0.8" },
              { "makeup",   "circuit",  "FET",     "makeup",    "0.9" },
              { "swing",    "s1_src",   "ClkA",    "s1_amt",    "0.9" },
              { "shape",    "s1_src",   "ClkA",    "s1_amt",    "0.9" },
              { "predelay", "reverb",   "0.9",     "reverb_decay", "0.9" },
              { "s1_src",   "s1_dst",   "Cutoff",  "s1_amt",    "0.9" },
              { "s1_dst",   "s1_src",   "ClkA",    "s1_amt",    "0.9" },
              { "s2_dst",   "s2_src",   "ClkA",    "s2_amt",    "0.9" },
              { "s2_amt",   "s2_src",   "ClkA",    "s2_dst",    "Cutoff" },
              { 0, 0, 0, 0, 0 }
            };'''

# Rows are now { key, setup1_k, setup1_v, setup2_k, setup2_v, setup3_k, setup3_v }.
# Modulation destinations that the engine reads: EchoFb, EchoTone, EchoLevel,
# Reverb, RevMid, Cutoff, Reso, Mix, Swing.
new_table = '''            /* Each row configures a COMPLETE slot before sweeping the key:
             * gm_mod_sum needs source + destination + depth together, and only
             * the nine destinations with a gm_mod_sum call do anything. */
            static const char *gate[][7] = {
              /* compressor: circuit Off bypasses it entirely */
              { "circuit",  "dynamics","0.8",     "circuit",  "FET",  0, 0 },
              { "dynamics", "circuit", "FET",     "dynamics", "0.8",  0, 0 },
              { "makeup",   "circuit", "FET",     "dynamics", "0.8",  0, 0 },
              /* swing: reaches the slow clock, needs a slot aimed at it */
              { "swing",    "s1_src",  "ClkA",    "s1_dst",   "Swing", "s1_amt","0.9" },
              /* shape: drives the LFO waveform, needs depth to be audible */
              { "shape",    "s1_src",  "ClkA",    "s1_dst",   "Cutoff","s1_amt","0.9" },
              /* predelay: needs the reverb actually running */
              { "predelay", "reverb",  "0.9",     "reverb_decay","0.9", 0, 0 },
              /* slot 1, measured with the slot complete */
              { "s1_src",   "s1_dst",  "Cutoff",  "s1_amt",   "0.9",  0, 0 },
              { "s1_dst",   "s1_src",  "ClkA",    "s1_amt",   "0.9",  0, 0 },
              { "s1_amt",   "s1_src",  "ClkA",    "s1_dst",   "Cutoff", 0, 0 },
              /* slot 2, same */
              { "s2_src",   "s2_dst",  "Cutoff",  "s2_amt",   "0.9",  0, 0 },
              { "s2_dst",   "s2_src",  "ClkA",    "s2_amt",   "0.9",  0, 0 },
              { "s2_amt",   "s2_src",  "ClkA",    "s2_dst",   "Cutoff", 0, 0 },
              { 0, 0, 0, 0, 0, 0, 0 }
            };'''

if s.count(old_table) != 1:
    print('REFUSE gate table, matches = %d' % s.count(old_table))
    raise SystemExit(1)
s = s.replace(old_table, new_table)

old_loop = '''                for (int lo = 0; lo < 2; lo++) {
                    void *i = api->create_instance(".", "{}");
                    api->set_param(i, "mix", "1.0");
                    api->set_param(i, gate[g][1], gate[g][2]);
                    api->set_param(i, gate[g][3], gate[g][4]);
                    api->set_param(i, gate[g][0], lo ? "0.9" : "0.0");'''

new_loop = '''                for (int lo = 0; lo < 2; lo++) {
                    void *i = api->create_instance(".", "{}");
                    api->set_param(i, "mix", "1.0");
                    api->set_param(i, gate[g][1], gate[g][2]);
                    api->set_param(i, gate[g][3], gate[g][4]);
                    if (gate[g][5]) api->set_param(i, gate[g][5], gate[g][6]);
                    /* enums take an index when the name is not in the table */
                    api->set_param(i, gate[g][0], lo ? "0.9" : "0.0");'''

if s.count(old_loop) != 1:
    print('REFUSE loop body, matches = %d' % s.count(old_loop))
    raise SystemExit(1)
s = s.replace(old_loop, new_loop)

open(p, 'w').write(s)
print('ok  5b rows now configure complete slots')
PYEOF

echo
echo "== 5b"
tests/run.sh 2>&1 | sed -n '/== 5b/,/== 5/p' | head -18
