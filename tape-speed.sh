#!/bin/sh
# Gematria: tape speed as one control.
#
# A tape machine has ONE speed, and it sets both the gap between repeats and
# the pitch of what is already on the tape. Halve the speed: the repeats drop
# an octave and the gap doubles. The module had two separate things instead --
# echo_div scaling time, and pitch_voice resampling the read -- so neither
# behaved like a capstan, and the transposed read compounded through the
# feedback line rather than holding an interval.
#
# Run from the repo root:  sh tape-speed.sh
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

# 1. The speed control itself: an int setter beside echo_div's.
sub('speed field', '    int   p_echo_div, p_pattern, p_tape, p_decoder, p_filt_type, p_order;',
    '    int   p_echo_div, p_pattern, p_tape, p_decoder, p_filt_type, p_order;\n'
    '    int   p_speed;          /* 0 -12, 1 -7, 2 unity, 3 +7, 4 +12: ONE tape speed */')

sub('speed default', '    s->p_echo_div = 1;    s->p_echo_type = 0;    s->p_pattern = 0;  s->p_tape = 2;  s->p_decoder = 0;',
    '    s->p_echo_div = 1;    s->p_echo_type = 0;    s->p_pattern = 0;  s->p_tape = 2;  s->p_decoder = 0;\n'
    '    s->p_speed = 2;                         /* unity */')

# 2. Delay time AND read rate both come from it. d is the base distance, so
#    dividing by speed shortens the gap as speed rises -- exactly a capstan.
sub('speed drives time', '    unsigned d = (unsigned)(t * s->sr);',
    '    /* One speed sets both: a faster capstan shortens the gap between\n'
    '     * repeats and raises the pitch of what is already on the tape. */\n'
    '    static const float speed_ratio[5] = { 0.5f, 0.666667f, 1.0f, 1.5f, 2.0f };\n'
    '    int si = s->p_speed;\n'
    '    if (si < 0) si = 0; if (si > 4) si = 4;\n'
    '    float tps = speed_ratio[si];\n'
    '    t = t / tps;\n'
    '    unsigned d = (unsigned)(t * s->sr);')

# 3. The read runs at the same speed: pr is the tape speed, not a separate
#    transposition, so an interval is an interval and the gap moves with it.
sub('speed drives read', '''        if (s->p_pitch_voice > 0) {''',
    '''        if (s->p_speed != 2) {              /* tape running off speed */''')

sub('read rate from speed', '''            float pr = gm_pit_ratio(s->p_pitch_voice - 1);''',
    '''            float pr = tps;                 /* the same tps that set the time */''')

open(p, 'w').write(s)
print('\nedits applied:', n, ' braces:', s.count('{'), s.count('}'))
PYEOF

echo
echo "== what the file looks like now"
grep -n "p_speed\|tps\|speed_ratio" src/gematria.c | head -12
echo
echo "== build"
./build.sh 2>&1 | grep -E "error|warning" | head -6 || echo clean
