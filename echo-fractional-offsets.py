#!/usr/bin/env python3
"""Gematria echo: fractional read offsets.  Revision 2 -- matched to the
blocks as they actually stand in src/gematria.c, after revision 1 landed the
struct change and the `mask` declaration.

Run from the repo root:  python3 echo-fractional-offsets.py
"""
import sys

p = 'src/gematria.c'
try:
    s = open(p).read()
except FileNotFoundError:
    sys.exit('run this from the repo root (src/gematria.c not found)')

edits = 0


def sub(name, old, new, required=True):
    global s, edits
    c = s.count(old)
    if c != 1:
        print(('REFUSE' if required else 'skip  '), name, 'matches=%d' % c)
        return
    s = s.replace(old, new)
    print('ok    ', name)
    edits += 1


# 1. helper -- inserted ahead of the first function that needs it. Anchored on
#    the `mask` line revision 1 just wrote, so no guess about gm_recompute.
sub('helper: fractional ring read',
    '''static void echoline_run(''',
    '''/* Fractional read from the echo ring: `delay` samples behind the write
 * head, may be fractional, normalised before masking so no negative index
 * reaches the buffer. Same convention as the Pitch Voice resampler. */
static float gm_echo_read(const float *buf, unsigned w, double delay, unsigned mask)
{
    double len = (double)(mask + 1u);

    while (delay <  0.0) delay += len;
    while (delay >= len) delay -= len;

    double pos  = (double)w - delay;
    double base = floor(pos);
    double frac = pos - base;

    unsigned i0 = (unsigned)((long long)base) & mask;
    unsigned i1 = (i0 + 1u) & mask;

    return buf[i0] * (float)(1.0 - frac) + buf[i1] * (float)frac;
}

static void echoline_run(''', required=False)

# 2. latch -- keep the position fractional instead of truncating to unsigned.
sub('latch: keep it fractional',
    '''        if (off != s->echo_off_cur) {          /* step or tempo change: fade, don't jump */
            s->echo_off_prev = s->echo_off_cur;
            s->echo_off_cur  = off;
            s->echo_xf = 1.0f;
        }''',
    '''        if ((double)off != s->echo_off_cur) {  /* step or tempo change: fade, don't jump */
            /* Latch where the head actually is, fractionally. Mid-fade that
             * is the interpolated position, not the previous integer target;
             * an integer latch snaps the read on the boundary. */
            double done = 1.0 - (double)s->echo_xf;
            s->echo_off_prev = (done > 0.0)
                ? s->echo_off_cur * done + s->echo_off_prev * (1.0 - done)
                : s->echo_off_cur;
            s->echo_off_cur  = (double)off;
            s->echo_xf = 1.0f;
        }''')

# 3. fade path -- read the old tap fractionally, and let prev converge on cur.
sub('fade path: fractional old tap',
    '''            unsigned rq = (s->echo_w - s->echo_off_prev) & (s->echo_len - 1u);
            float a = s->echo_xf;
            dl = dl * (1.0f - a) + s->echo_l[rq] * a;
            dr = dr * (1.0f - a) + s->echo_r[rq] * a;
            s->echo_xf -= xf_step;
            if (s->echo_xf <= 0.0f) { s->echo_xf = 0.0f; s->echo_off_prev = s->echo_off_cur; }''',
    '''            float a = s->echo_xf;
            float pl = gm_echo_read(s->echo_l, s->echo_w, s->echo_off_prev, mask);
            float pr_ = gm_echo_read(s->echo_r, s->echo_w, s->echo_off_prev, mask);
            dl = dl * (1.0f - a) + pl * a;
            dr = dr * (1.0f - a) + pr_ * a;
            s->echo_xf -= xf_step;
            if (s->echo_xf <= 0.0f) {          /* fade done: prev tracks cur */
                s->echo_xf = 0.0f;
                s->echo_off_prev = s->echo_off_cur;
            }''')

open(p, 'w').write(s)
print('\nedits applied:', edits)
print('braces:', s.count('{'), s.count('}'))
print('\nStill to check by hand: the instance reset that zeroes both offsets,')
print('and whether <math.h> is already included for floor().')
