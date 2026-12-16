#!/bin/sh
# Gematria engine fixes, revision 2. Matched to src/gematria.c as reported in
# finish-report.txt. Every edit must match exactly once or it is refused.
#
#   6.1 leak  : create's reverb-failure path freed the struct, not the ring
#   6.2 tempo : ask the host every block instead of once at load  (see notes)
#   6.3 makeup: add eff_makeup, connect p_makeup to the render
#   6.7 legacy: drop the unused ported KL_/HW_ constants
#
# Run from the repo root:  sh engine-fixes.sh
set -e
[ -f src/gematria.c ] || { echo "run from the repo root"; exit 1; }

python3 - <<'PY'
p = 'src/gematria.c'
s = open(p).read()
n = 0

def sub(name, old, new, req=True):
    global s, n
    c = s.count(old)
    if c != 1:
        print(('REFUSE' if req else 'skip  ') + '  ' + name + '  matches=%d' % c)
        return
    s = s.replace(old, new); n += 1; print('ok      ' + name)

# ---- 6.1  the actual leak: reverb failure dropped ring_l/ring_r ------------
sub('6.1 reverb fail frees ring',
'''    s->rev = gm_rev_create(s->sr);
    if (!s->rev) { free(s); return NULL; }''',
'''    s->rev = gm_rev_create(s->sr);
    if (!s->rev) {
        free(s->ring_l); free(s->ring_r); free(s);
        return NULL;
    }''')

# ---- 6.3  eff_makeup: the field the render needs, beside eff_swing ---------
sub('6.3 declare eff_makeup',
'''    float eff_reverb, eff_reverb_decay, eff_cutoff, eff_reso, eff_mix, eff_swing;''',
'''    float eff_reverb, eff_reverb_decay, eff_cutoff, eff_reso, eff_mix, eff_swing;
    float eff_makeup;                       /* p_makeup + matrix, like eff_swing */''')

sub('6.3 assign eff_makeup',
'''    s->eff_swing        = gm_clampf(s->p_swing + s->add_swing, 0.0f, 1.0f);''',
'''    s->eff_swing        = gm_clampf(s->p_swing + s->add_swing, 0.0f, 1.0f);
    s->eff_makeup       = gm_clampf(s->p_makeup + s->add_makeup, -0.5f, 0.5f);''')

sub('6.3 makeup default',
'''    s->p_predelay = 0.0f; s->p_width = 0.5f;    s->p_cutoff = 0.7f;   s->p_reso = 0.3f;''',
'''    s->p_predelay = 0.0f; s->p_width = 0.5f;    s->p_cutoff = 0.7f;   s->p_reso = 0.3f;
    s->p_makeup = 0.0f;                         /* unity at GM_MAKEUP */''')

sub('6.3 render uses the param',
'''            fl[n] = s->dry * dryl[n] + s->wet * gm_soft(inL + tl * GM_MAKEUP);
            fr[n] = s->dry * dryr[n] + s->wet * gm_soft(inR + tr * GM_MAKEUP);''',
'''            /* was a constant; the knob and the mod matrix now scale it */
            float mk = GM_MAKEUP * (1.0f + s->eff_makeup);
            fl[n] = s->dry * dryl[n] + s->wet * gm_soft(inL + tl * mk);
            fr[n] = s->dry * dryr[n] + s->wet * gm_soft(inR + tr * mk);''')

# ---- 6.7  the ported constants, unused since the rewrite -------------------
sub('6.7 drop KL_/HW_',
'''/* Klang constants (from the ported source). */
#define KL_FREQ_MIN 0.5f
#define KL_FREQ_MAX 2000.0f
#define KL_SPREAD   1.006f
#define KL_LFO_MAX  12.0f
#define KL_DEPTH_MAX 0.75f
#define KL_LFO_SKEW 0.83f

/* Howl constants (from the ported source). */
#define HW_FC_MIN  80.0f
#define HW_FC_MAX  1950.0f
#define HW_GAP_MIN 3.0e-5f
#define HW_GAP_MAX 1.2e-3f
#define HW_GIN     0.12f
#define HW_DRIVE   2.4f
#define HW_DETUNE  1.012f
#define HW_WET_TRIM 0.42f

''', '')

open(p, 'w').write(s)
print('\nedits applied:', n, ' braces:', s.count('{'), s.count('}'))
PY

echo; echo "== build"; ./build.sh 2>&1 | grep -E "error|warning" | head -5 || echo clean
echo; echo "== does GM_DST_MAKEUP exist in the dst enum?"
grep -n "GM_DST_MAKEUP\|add_makeup" src/gematria.c | head -4
