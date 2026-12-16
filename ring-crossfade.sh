#!/bin/sh
# Gematria: crossfade the capture-ring taps.
#
# rd[0] and rd[1] are reassigned outright at the clock step, so tl jumps to a
# new read position in one sample -- one click per step. gm_echo already solves
# this with a 6 ms fade; the ring gets the same treatment here.
#
# Run from the repo root:  sh ring-crossfade.sh
set -e
[ -f src/gematria.c ] || { echo "run from the repo root"; exit 1; }

python3 - <<'PYEOF'
p = 'src/gematria.c'
s = open(p).read()
n = 0

def sub(name, old, new):
    global s, n
    if s.count(old) != 1:
        print('REFUSE  %s  matches=%d' % (name, s.count(old)))
        return
    s = s.replace(old, new); n += 1; print('ok      ' + name)

# 1. state: the old tap positions and a fade counter.
sub('state fields', '    unsigned rd[4];',
    '    unsigned rd[4];\n    unsigned rd_prev[4];                    /* old tap positions, faded across */\n    float    rd_xf;                         /* 1 -> 0 across the ring fade */')

# 2. reset them with the rest of the ring state.
sub('reset', '    for (i = 0; i < 4; i++) { s->rd[i] = 0; s->rd_gain[i] = 0.0f; s->rd_pit[i] = 1; }',
    '    for (i = 0; i < 4; i++) { s->rd[i] = s->rd_prev[i] = 0; s->rd_gain[i] = 0.0f; s->rd_pit[i] = 1; }\n    s->rd_xf = 0.0f;')

# 3. latch before reassigning: keep where the taps were reading.
sub('latch on step', '                    s->rd[0] = (s->wpos - base_smp) & GM_RING_MASK;',
    '                    /* Latch the positions in use before moving them, so the\n'
    '                     * fade starts from what is actually being read. */\n'
    '                    for (i = 0; i < 4; i++) s->rd_prev[i] = s->rd[i];\n'
    '                    s->rd_xf = 1.0f;\n'
    '                    s->rd[0] = (s->wpos - base_smp) & GM_RING_MASK;')

# 4. the return loop: read both positions and mix.
sub('return loop read', '                unsigned rp = s->rd[i]; s->rd[i] = (rp + 1u) & GM_RING_MASK;',
    '                unsigned rp = s->rd[i]; s->rd[i] = (rp + 1u) & GM_RING_MASK;\n'
    '                unsigned rq = s->rd_prev[i];')
sub('return loop mix', '                tl += s->ring_l[rp] * dg;\n                tr += s->ring_r[rp] * dg;',
    '                float sl = s->ring_l[rp], sr = s->ring_r[rp];\n'
    '                if (s->rd_xf > 0.0f) {          /* fade off the previous tap */\n'
    '                    sl = sl * (1.0f - s->rd_xf) + s->ring_l[rq] * s->rd_xf;\n'
    '                    sr = sr * (1.0f - s->rd_xf) + s->ring_r[rq] * s->rd_xf;\n'
    '                }\n'
    '                tl += sl * dg;\n                tr += sr * dg;')

# 5. advance the fade once per sample, in the same loop.
sub('fade advance', '                float dg = pg * (1.0f - s->g_eff * 0.35f);',
    '                float dg = pg * (1.0f - s->g_eff * 0.35f);\n'
    '                (void)0;')

sub('fade tick', '''            float wtl = gm_sanitize(gm_soft(inL + tl * fb));''',
    '''            if (s->rd_xf > 0.0f) {
                s->rd_xf -= 1.0f / (0.006f * s->sr);   /* ~6 ms, as gm_echo uses */
                if (s->rd_xf <= 0.0f) {
                    s->rd_xf = 0.0f;
                    for (i = 0; i < 4; i++) s->rd_prev[i] = s->rd[i];
                }
            }

            float wtl = gm_sanitize(gm_soft(inL + tl * fb));''')

open(p, 'w').write(s)
print('\nedits applied:', n, ' braces:', s.count('{'), s.count('}'))
PYEOF

echo
echo "== build"
./build.sh 2>&1 | grep -E "error|warning" | head -6 || echo clean
