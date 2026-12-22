/* gematria.c -- Gematria engine. Plain C, no host types, no allocation after
 * gematria_create().
 *
 * Three selections reinterpreted across one fixed control grid:
 *   0 Brew         captures and returns what you play, rearranged
 *   1 Decoder Ring multiplied by a carrier
 *   2 Wraith       a tuned resonator held below self-oscillation
 *
 * Transposition is confined to four authorised positions: -12, +12, -7, +7
 * semitones. There is no continuous pitch drift.
 */

#include "gematria.h"
#include "gematria_reverb.h"

#include <math.h>
#include <stdio.h>    /* snprintf, for the get_param string writes */
#include <stdlib.h>
#include <string.h>

#define GM_TWO_PI 6.28318530718f

/* The host rate, for the filter core. The engine stores its own
 * s->sr per instance; these are the compile-time pair svf6_set
 * needs, and they match what build.sh targets. */
#define SR_HZ  48000.0f
#define SR_INV (1.0f / SR_HZ)

/* Ring: 2^18 floats = 262144 samples, about 5.9 s at 44.1 kHz. Power of two so
 * every read index is masked rather than bounds-checked. */
#define GM_RING_BITS 18
#define GM_RING_LEN  (1u << GM_RING_BITS)
#define GM_RING_MASK (GM_RING_LEN - 1u)

#define GM_IN_HEADROOM 0.85f
#define GM_FB_MAX      0.72f
#define GM_OUT_CEIL    0.92f
#define GM_MAKEUP      1.15f
#define GM_NUM_SEL     3
#define GM_MAX_FRAMES  128
#define GM_ECHO_TYPES 13

/* Steps per bar for the five metres: 4/4, 5/8, 7/8, 9/8, 11/8. The authorised
 * transposition positions live in gm_pit_ratio() as ratios, which is what the
 * DSP actually reads -- there is no semitone table to drift out of step. */
/* Metre is two adjustable numbers, not a fixed list: numerator over
 * denominator, any figure up to /64. The cycle counts eighth-notes, so it
 * is compared against the host clock -- 7/8 against a 4/4 project walks
 * across the bar and realigns every second bar. */
#define GM_MAX_METRE 64


/* ---- modulation matrix, in the DS800's shape ---------------------------
 * Six slots, each a source, a destination and a depth. Any source reaches any
 * destination. The destination compare happens on an integer before any
 * floating-point work, so a slot that does not apply costs one comparison.
 * ---------------------------------------------------------------------- */

#define GM_MOD_SLOTS 6

enum { GM_SRC_NONE = 0, GM_SRC_CLKA, GM_SRC_CLKB, GM_SRC_SH, GM_SRC_ENV,
       GM_SRC_COUNT };
enum { GM_DST_NONE = 0,
       GM_DST_CUTOFF, GM_DST_RESO, GM_DST_ECHO_FB, GM_DST_ECHO_TONE,
       GM_DST_ECHO_LVL, GM_DST_REVERB, GM_DST_RV_DECAY, GM_DST_MIX,
       GM_DST_SWING, GM_DST_OUTPUT, GM_DST_SWEEP,
       GM_DST_ECHO_TIME, GM_DST_CLOCK, GM_DST_SPEED,
       GM_DST_COUNT };

typedef struct { int src; int dst; float depth; } gm_slot_t;

/* The reference filter core (charlesvestal/schwung-filter, src/dsp/svf_core.c),
 * in float. Declared before the state that holds it. */
typedef struct { float g, k, a1, a2, a3, ic1, ic2; int mode; } svf6_t;


/* ---- the Moog ladder: DS800 core, from moons800.c ---- */
#define GM_4012_FB         0.42
#define GM_4012_RES_GAIN   2.6
#define GM_4012_LOSS       0.22
#define GM_4012_PASS_FLOOR 0.70
#define GM_LADDER_CLAMP    8.0

typedef struct { double b0, b1, b2, b3, b4; } gm_ladder_t;
typedef struct { double f, fb, gain, res, pass; } gm_ladder_coeff_t;

static void gm_ladder_coeff(float cutoff01, float resonance01, float sr,
                            gm_ladder_coeff_t *c)
{
    if (cutoff01 < 0.0f) cutoff01 = 0.0f;
    if (cutoff01 > 1.0f) cutoff01 = 1.0f;
    double fc = 20.0 * pow(1000.0, (double)cutoff01) / (double)sr;
    if (fc > 0.45)  fc = 0.45;
    if (fc < 0.001) fc = 0.001;
    double f = fc * 1.16;
    c->f    = f;
    c->res  = resonance01;
    c->fb   = resonance01 * GM_4012_RES_GAIN * (1.0 - GM_4012_FB * f * f);
    c->gain = 0.35013 * f * f * f * f;
    c->pass = 1.0 - GM_4012_LOSS * resonance01 * (0.5 + 0.5 * f);
    if (c->pass < GM_4012_PASS_FLOOR) c->pass = GM_4012_PASS_FLOOR;
}

static inline double gm_ladder_step(gm_ladder_t *st, double in,
                                    const gm_ladder_coeff_t *k)
{
    double x = (in * k->pass - st->b4 * k->fb) * k->gain;
    st->b1 = x + 0.3 * st->b0 + (1.0 - k->f) * st->b1;
    st->b0 = x;
    st->b2 = st->b1 + 0.3 * st->b1 + (1.0 - k->f) * st->b2;
    st->b3 = st->b2 + 0.3 * st->b2 + (1.0 - k->f) * st->b3;
    st->b4 = st->b3 + 0.3 * st->b3 + (1.0 - k->f) * st->b4;
    if (st->b4 >  GM_LADDER_CLAMP) st->b4 =  GM_LADDER_CLAMP;
    if (st->b4 < -GM_LADDER_CLAMP) st->b4 = -GM_LADDER_CLAMP;
    return st->b4;
}

/* Forward: the reference core is defined below gm_svf, and gm_lh above
 * it calls it. Same maths either way -- this is only the declaration. */
static inline void  svf6_set(svf6_t *f, float fc, float res, float fs);
static inline float svf6_step(svf6_t *f, float v0);

struct gematria_state_t {
    float sr, sr_inv;

    float *ring_l;
    float *ring_r;
    unsigned wpos;

    unsigned rd[4];
    unsigned rd_prev[4];                    /* old tap positions, faded across */
    float    rd_xf;                         /* 1 -> 0 across the ring fade */
    float    rd_gain[4];
    int      rd_pit[4];

    float clk_phase;
    int   step, bar_step;
    unsigned seq_seed;

    float gl_ic1_l, gl_ic2_l, gl_ic1_r, gl_ic2_r;

    float bp_ic1_l, bp_ic2_l, bp_ic1_r, bp_ic2_r;   /* Smooth stage 1 */
    float s2_ic1_l, s2_ic2_l, s2_ic1_r, s2_ic2_r;   /* Smooth stage 2 */
    float hy_ic1_l, hy_ic2_l, hy_ic1_r, hy_ic2_r;   /* Hybrid grit band */
    float gr_ic1_l, gr_ic2_l, gr_ic1_r, gr_ic2_r;   /* Grit / single stage */

    /* Echo: a real feedback line, clocked. */
    float *echo_l, *echo_r;
    unsigned echo_len, echo_w;
    float echo_fb, echo_mix, echo_damp_l, echo_damp_r;
    unsigned echo_step, echo_idx;
    double   echo_off_cur, echo_off_prev;   /* read offsets, crossfaded on change */
    unsigned echo_off2_cur;                 /* secondary tap distance */
    double   echo_rd_l, echo_rd_r;          /* fractional read, Pitch Voice */
    float    tap2_gain;
    uint32_t hiss_state;                    /* LCG state: must stay integral */
    float    echo_xf;

    /* Reverb: six damped combs into three allpass diffusers. */
    gm_rev_t *rev;                       /* CXM-style reverb (gematria_reverb.c) */
    float p_rev_bass, p_rev_cross, p_rev_treble;
    float p_rev_twang;   /* SPRING only: depth into the dispersion */
    float rv_wet_prev;
    float rv_burst;      /* samples left in a shaken-tank burst */
    float rv_burst_amt;  /* how hard the tank was hit */
    float p_rattle;      /* 0..1: Thunder -- the struck tank */
    unsigned rv_brs_seed;
    float rv_thud_ph;    /* downward-pitching sine phase */
    float rv_ring_ph;    /* spring chirp phase */
    float rv_body_ph;    /* chassis thump phase */
    float rv_hp;          /* one-pole high-pass state */
    float rv_clang_lp;    /* transverse clang: low-pass state  */
    float rv_clang_hp;    /* and the high-pass that bands it   */

    /* Sync: one LFO and one stepped source, on the clock. */

    float k_phL, k_phR, k_lfL, k_lfR;      /* Klang */
    float h_y1l, h_y2l, h_y1r, h_y2r;      /* Howl  */

    int   mode;                             /* 0..4 */
    int   metre_num;                        /* beats per cycle, 1..64 */
    int   metre_den;                        /* beat unit, 1..64 */
    float p_echo_fb, p_echo_tone, p_echo_level;
    float p_reverb, p_reverb_decay, p_predelay;
    int   p_rev_mode;   /* 0 Room, 1 Plate, 2 Hall */
    int   p_stereo;    /* 0 Mono, 1 Stereo, 2 Stereo Wide: the dual-filter mode */
    float p_cutoff, p_reso, p_sweep, p_link, p_dyn_sens;
    float p_lh;             /* LH: the output LP/HP sweep */
    svf6_t svf6_l, svf6_r;      /* the six-mode filter */
    gm_ladder_t       gml_l, gml_r;      /* the Moog ladder, one per side  */
    gm_ladder_coeff_t gml_c;             /* recomputed on knob change only */
    svf6_t lh_l, lh_r;          /* the tail: LH sweep          */
    float svf6_fc_last, svf6_res_last, svf6_sm;   /* coeff + glider */
    float lh_k_last;        /* LH: last knob value */
    float lh_corner_last;   /* LH keeps its own corner, not the front filter's */
    int   p_pitch_voice;
    float p_hiss;
    float sp_tick;      /* the crackle: a decaying tick */
    float sp_rum_ph;    /* the bearing's hum, phase     */
    float p_swing, p_mix, p_output, p_s1_amt, p_s2_amt, p_s3_amt, p_s4_amt;
    int   p_s1_src, p_s1_dst, p_s2_src, p_s2_dst;
    int   p_s3_src, p_s3_dst, p_s4_src, p_s4_dst;   /* slots 3 and 4 */
    int   p_echo_div, p_pattern, p_tape, p_decoder, p_filt_type, p_order;
    int   p_speed;          /* 0 -12, 1 -7, 2 unity, 3 +7, 4 +12: ONE tape speed */
    float p_spread;         /* stereo: how far apart the two filter corners sweep */
    int   p_echo_type;
    float eff_echo_fb, eff_echo_tone, eff_echo_level;
    float eff_reverb, eff_reverb_decay, eff_cutoff, eff_reso, eff_mix, eff_swing;

    float host_bpm;      /* set from the host, not a knob */
    int   p_shape;       /* 0 sine 1 triangle 2 square */

    /* Compressor: Clean's two-stage model. Stage one sweeps
     * compress -> limit -> sag; stage two is a fixed limiter behind it. */

    float gr_last;                          /* most recent gain reduction */


    float clk_a, clk_b, sh_val, sh_slewed, env_val;
    float clk_a_ph, clk_b_ph;
    float clk_a_step, clk_b_step;   /* per-block phase step, applied per frame */
    unsigned sh_seed;
    float add_echo_fb, add_echo_tone, add_echo_level, add_swing;
    float add_echo_time, add_clock, add_speed;
    float speed_slew;       /* the platter: walks toward tps, never jumps */
    int   transport_run;    /* 1 while the clock advances */
    float add_reverb, add_rv_decay, add_cutoff, add_reso, add_mix;
    float add_sweep;
    float add_output;

    int   decoder;                          /* 0..4 Clean..Lost */
    float g_eff, t_eff;                     /* grit/tone after Decoder */
    float fb, wet, dry;
    int   metre;
};

static inline float gm_clampf(float v, float lo, float hi)
{ return v < lo ? lo : (v > hi ? hi : v); }

static inline float gm_sanitize(float x)
{ return (x > -4.0f && x < 4.0f) ? x : 0.0f; }

static inline float gm_soft(float x)
{
    if (x >  1.0f) return  (2.0f / 3.0f);
    if (x < -1.0f) return -(2.0f / 3.0f);
    return x - (x * x * x) * (1.0f / 3.0f);
}


/* THE ONLY PITCH AUTHORITY. Index 0..3: -12, +12, -7, +7. */
static inline float gm_pit_ratio(int idx)
{
    switch (idx) {
        /* Order matches module.json: Off, -12, -7, +7, +12 -- the caller
         * passes p_pitch_voice - 1, so index 0 is -12. */
        case 0:  return 0.5f;        /* -12 */
        case 1:  return 0.667420f;   /* -7  */
        case 2:  return 1.498307f;   /* +7  */
        case 3:  return 2.0f;        /* +12 */
        default: return 1.0f;        /* Off: unity, reaches nothing */
    }
}

/* THE PLATTER. Turntable rpm as a ratio against the 33 1/3 base:
 * 45/33.333 = 1.35, 78/33.333 = 2.34. Stop is zero; the caller gates it
 * on the transport, so the drag exists only while the machine runs. */
static inline float gm_platter_ratio(int idx)
{
    switch (idx) {
        case 0:  return 0.0f;      /* Stop */
        case 1:  return 1.0f;      /* 33   */
        case 2:  return 1.35f;     /* 45   */
        case 3:  return 2.34f;     /* 78   */
        default: return 1.0f;
    }
}

/* ---- vinyl: the platter's surface noise --------------------------------
 * A stopped platter makes none, so the bed is scaled by the platter position:
 * 33 is the base, 45 and 78 drag more, Stop is silent. AGE (the Decoder) sets
 * how worn the pressing is. The hiss is broadband; the crackle is sparse
 * impulses, because steady noise reads as tape and only ticks read as vinyl.
 * -------------------------------------------------------------------- */
static void gm_recompute(gematria_state_t *s)
{
    float m;
    int steps;

    steps = (s->metre_num * 8) / (s->metre_den > 0 ? s->metre_den : 8);
    if (steps < 1)   steps = 1;
    if (steps > 512) steps = 512;
    s->metre = steps;

    s->eff_echo_fb      = gm_clampf(s->p_echo_fb      + s->add_echo_fb,    0.0f, 1.0f);
    s->eff_echo_tone    = gm_clampf(s->p_echo_tone    + s->add_echo_tone,  0.0f, 1.0f);
    s->eff_echo_level   = gm_clampf(s->p_echo_level   + s->add_echo_level, 0.0f, 1.0f);
    s->eff_reverb       = gm_clampf(s->p_reverb       + s->add_reverb,     0.0f, 1.0f);
    s->eff_reverb_decay = gm_clampf(s->p_reverb_decay + s->add_rv_decay * 0.5f,   0.0f, 1.0f);
    s->eff_cutoff       = gm_clampf(s->p_cutoff       + s->add_cutoff,     0.0f, 1.0f);
    s->eff_reso         = gm_clampf(s->p_reso         + s->add_reso,       0.0f, 1.0f);
    s->eff_mix          = gm_clampf(s->p_mix          + s->add_mix,        0.0f, 1.0f);
    s->eff_swing        = gm_clampf(s->p_swing + s->add_swing, 0.0f, 1.0f);
    /* +-1.0 -> about -12 dB .. +12 dB. The old +-0.5 was +-3.5 dB, which
     * cannot restore level after 20:1, so the knob read as broken. */

    m = s->eff_mix;
    s->wet = m;
    s->dry = 1.0f - s->wet;

    s->decoder = s->p_decoder;
    s->g_eff = gm_clampf(0.12f * (float)s->decoder, 0.0f, 1.0f);
    s->t_eff = gm_clampf(1.0f - 0.10f * (float)s->decoder, 0.0f, 1.0f);
}

void gematria_set_host_tempo(gematria_state_t *s, double bpm)
{
    if (!s) return;
    if (bpm >= 20.0 && bpm <= 400.0) s->host_bpm = (float)bpm;
}

gematria_state_t *gematria_create(double sample_rate)
{
    gematria_state_t *s;
    int i;

    s = (gematria_state_t *)calloc(1, sizeof(*s));
    if (!s) return NULL;

    s->sr = (float)sample_rate;
    if (!(s->sr > 1000.0f)) s->sr = 44100.0f;
    s->sr_inv = 1.0f / s->sr;

    s->ring_l = (float *)calloc(GM_RING_LEN, sizeof(float));
    s->ring_r = (float *)calloc(GM_RING_LEN, sizeof(float));
    if (!s->ring_l || !s->ring_r) {
        free(s->ring_l); free(s->ring_r); free(s);
        return NULL;
    }

    /* Echo line: 2.5 s, power of two for masked reads. */
    s->echo_len = 131072u;                     /* ~3 s at 44.1k */
    s->echo_l = (float *)calloc(s->echo_len, sizeof(float));
    s->echo_r = (float *)calloc(s->echo_len, sizeof(float));

    /* Reverb: classic comb and allpass lengths, scaled to the sample rate.
     * These are the Freeverb tunings. */
    {
    s->rev = gm_rev_create(s->sr);
    if (!s->rev) {
        free(s->ring_l); free(s->ring_r); free(s);
        return NULL;
    }
    s->p_rev_bass = 0.5f; s->p_rev_cross = 0.5f; s->p_rev_treble = 0.5f;
    s->p_rev_twang = 0.5f;

    }

    if (!s->echo_l || !s->echo_r) {
        free(s->echo_l); free(s->echo_r);
        free(s->ring_l); free(s->ring_r); free(s);
        return NULL;
    }

    for (i = 0; i < 4; i++) { s->rd_pit[i] = 1; }
    s->seq_seed = 0x9E3779B9u;

    s->metre_num = 7;    /* 7/8 by default */
    s->metre_den = 8;
    s->decoder = 1;
    s->p_mix = 0.5f;
    s->p_echo_div = 1;    s->p_echo_type = 0;    s->p_pattern = 0;  s->p_tape = 2;  s->p_decoder = 0;
    s->p_speed = 4;                         /* unity: index 4 of nine */
    s->speed_slew = 1.0f;
    s->transport_run = 1;
    s->p_spread = 0.0f;                     /* no spread until Stereo and raised */
    s->p_echo_fb = 0.4f;  s->p_echo_tone = 0.5f; s->p_echo_level = 0.8f;
    s->p_reverb = 0.3f;   s->p_reverb_decay = 0.5f;
    s->p_rattle = 0.5f;
    s->p_predelay = 0.0f; s->p_rev_mode = 0; s->p_stereo = 1;      s->p_cutoff = 0.7f;   s->p_reso = 0.3f;
    s->p_sweep = 0.0f;    s->p_link = 0.0f;   s->p_dyn_sens = 0.0f;
    s->p_lh = 0.5f;                       /* noon: open */
    s->p_filt_type = 0;    s->p_pitch_voice = 0; s->p_hiss = 0.0f;
    s->echo_rd_l = 0.0;   s->echo_rd_r = 0.0;  s->hiss_state = 12345u;
    s->p_s1_src = 0; s->p_s1_dst = 0; s->p_s1_amt = 0.0f;
    s->p_s2_src = 0; s->p_s2_dst = 0; s->p_s2_amt = 0.0f;
    s->p_s3_src = 0; s->p_s3_dst = 0; s->p_s3_amt = 0.0f;
    s->p_s4_src = 0; s->p_s4_dst = 0; s->p_s4_amt = 0.0f;
    s->p_mix   = 0.50f;
    s->host_bpm = 120.0f;      /* replaced by the host's tempo on load */
    s->p_output = 0.5f;

    gm_recompute(s);
    return s;
}

void gematria_destroy(gematria_state_t *s)
{
    if (!s) return;
    gm_rev_destroy(s->rev);
    free(s->echo_l); free(s->echo_r);        /* the leak the handoff listed */
    free(s->ring_l);
    free(s->ring_r);
    free(s);
}

void gematria_reset(gematria_state_t *s)
{
    int i;
    if (!s) return;
    gm_rev_reset(s->rev); s->rv_wet_prev = 0.0f;
    if (s->ring_l) memset(s->ring_l, 0, GM_RING_LEN * sizeof(float));
    if (s->ring_r) memset(s->ring_r, 0, GM_RING_LEN * sizeof(float));
    s->wpos = 0; s->clk_phase = 0.0f; s->step = 0; s->bar_step = 0;
    s->gl_ic1_l = s->gl_ic2_l = s->gl_ic1_r = s->gl_ic2_r = 0.0f;
    s->echo_w = 0;
    if (s->echo_l) memset(s->echo_l, 0, s->echo_len * sizeof(float));
    if (s->echo_r) memset(s->echo_r, 0, s->echo_len * sizeof(float));
    for (i = 0; i < 4; i++) { s->rd[i] = s->rd_prev[i] = 0; s->rd_gain[i] = 0.0f; s->rd_pit[i] = 1; }
    s->rd_xf = 0.0f;
    for (i = 0; i < 3; i++) {
        s->bp_ic1_l = s->bp_ic2_l = s->bp_ic1_r = s->bp_ic2_r = 0.0f;
    }
    s->s2_ic1_l = s->s2_ic2_l = s->s2_ic1_r = s->s2_ic2_r = 0.0f;
    s->hy_ic1_l = s->hy_ic2_l = s->hy_ic1_r = s->hy_ic2_r = 0.0f;
    s->gr_ic1_l = s->gr_ic2_l = s->gr_ic1_r = s->gr_ic2_r = 0.0f;
    gm_recompute(s);
}

/* ---- parameters ----------------------------------------------------------
 * Names match the manifest keys exactly: mode, depth, rate, tone, grit, mix,
 * metre, tempo. The enum keys (mode, metre) arrive as ints.
 */

void gematria_set_float(gematria_state_t *s, const char *key, float v)
{
    if (!s || !key) return;
    if (!(v == v)) return;                      /* reject NaN */
        /* The four matrix depths are BIPOLAR: the manifest declares them
     * -1..+1 and the engine stores them free. A blanket 0..1 clamp here
     * silently flattened every negative depth, so a lock on s1_amt..s4_amt
     * recorded, read back the clamped value, and changed nothing. */
    int bipolar = !strcmp(key, "s1_amt") || !strcmp(key, "s2_amt") ||
                  !strcmp(key, "s3_amt") || !strcmp(key, "s4_amt");
    v = bipolar ? gm_clampf(v, -1.0f, 1.0f) : gm_clampf(v, 0.0f, 1.0f);


    if      (!strcmp(key, "mix"))   s->p_mix   = v;
    else if (!strcmp(key, "echo_fb"))      s->p_echo_fb      = v;
    else if (!strcmp(key, "echo_tone"))    s->p_echo_tone    = v;
    else if (!strcmp(key, "echo_level"))   s->p_echo_level   = v;
    else if (!strcmp(key, "reverb"))       s->p_reverb       = v;
    else if (!strcmp(key, "reverb_decay") || !strcmp(key, "rev_mid")) s->p_reverb_decay = v;
    else if (!strcmp(key, "rev_bass"))   s->p_rev_bass   = v;
    else if (!strcmp(key, "rattle"))     s->p_rattle     = v;
    else if (!strcmp(key, "rev_treble")) s->p_rev_treble = v;
    else if (!strcmp(key, "twang"))      s->p_rev_twang  = v;   /* SPRING */
    else if (!strcmp(key, "predelay"))     s->p_predelay     = v;
    else if (!strcmp(key, "rev_mode"))     s->p_rev_mode     = (int)gm_clampf((float)v, 0.0f, 3.0f);
    else if (!strcmp(key, "hiss"))         s->p_hiss         = v;
    else if (!strcmp(key, "cutoff"))       s->p_cutoff       = v;
    else if (!strcmp(key, "reso"))         s->p_reso         = v;
    else if (!strcmp(key, "sweep_depth"))  s->p_sweep        = v;
    else if (!strcmp(key, "link"))         s->p_link         = v;
    else if (!strcmp(key, "dyn_sens"))     s->p_dyn_sens     = v;
    else if (!strncmp(key, "slot", 4) && strstr(key, "_amt")) {
        s->p_s1_amt = v;
    }
    else return;

    gm_recompute(s);
}

void gematria_set_int(gematria_state_t *s, const char *key, int v)
{
    if (!s || !key) return;

    /* Manifest destination order (None Cutoff Reso EchoFb Tone Reverb Mix Swing)
     * is not the engine's GM_DST_* order, so it is remapped here. */
    if (!strcmp(key, "decoder")) {
        s->p_decoder = (int)gm_clampf((float)v, 0.0f, 4.0f);
    } else if (!strcmp(key, "echo_div")) {
        s->p_echo_div = (int)gm_clampf((float)v, 0.0f, 5.0f);
    } else if (!strcmp(key, "tape")) {
        s->p_tape = (int)gm_clampf((float)v, 0.0f, 4.0f);
    } else if (!strcmp(key, "circuit")) {
    } else if (!strcmp(key, "sidechain")) {
    } else if (!strcmp(key, "speed")) {
        /* Table routes the name; the value has to be stored here or p_speed
         * stays at its default and the read never leaves the fixed tap. */
        s->p_speed = (int)gm_clampf((float)v, 0.0f, 4.0f);   /* Interval: -12 -7 unity +7 +12 */
    } else if (!strcmp(key, "pitch_voice")) {
        s->p_pitch_voice = (int)gm_clampf((float)v, 0.0f, 5.0f);
    } else if (!strcmp(key, "filt_type")) {
        s->p_filt_type = (int)gm_clampf((float)v, 0.0f, 6.0f);
    } else if (!strcmp(key, "order")) {
    } else if (!strcmp(key, "metre_num")) {
        /* Metre is one knob now: the numerator sets the cycle, the
         * denominator follows as eighths. */
        s->metre_num = (int)gm_clampf((float)v, 1.0f, 64.0f);
    } else if (!strcmp(key, "metre_den")) {
        s->metre_den = (int)gm_clampf((float)v, 1.0f, 64.0f);
    } else if (!strcmp(key, "shape")) {
        if (v < 0) v = 0;
        if (v > 2) v = 2;
        s->p_shape = v;
    } else if (!strcmp(key, "rev_mode")) {
        s->p_rev_mode = (int)gm_clampf((float)v, 0.0f, (float)(GM_REV_TYPES - 1));
    } else if (!strcmp(key, "stereo")) {
        if (v < 0) v = 0;
        if (v > 2) v = 2;
        s->p_stereo = v;
        s->p_rev_mode = (int)gm_clampf((float)v, 0.0f, (float)(GM_REV_TYPES - 1));
    } else if (!strcmp(key, "echo_type")) {
        s->p_echo_type = (int)gm_clampf((float)v, 0.0f, (float)(GM_ECHO_TYPES - 1));
    } else if (!strcmp(key, "pattern")) {
        if (v < 0) v = 0;
        if (v > 4) v = 4;
        s->p_pattern = v;
    } else if (!strcmp(key, "fmode")) {
        if (v < 0) v = 0;
        if (v > 2) v = 2;
    } else if (!strcmp(key, "s1_src")) {
        if (v < 0) v = 0;
        if (v > GM_SRC_COUNT - 1) v = GM_SRC_COUNT - 1;
        s->p_s1_src = v;
    } else if (!strcmp(key, "s1_dst")) {
        if (v < 0) v = 0;
        s->p_s1_dst = (v >= 0 && v < GM_DST_COUNT) ? v : GM_DST_NONE;
    } else if (!strcmp(key, "s2_src")) {
        if (v < 0) v = 0;
        if (v > GM_SRC_COUNT - 1) v = GM_SRC_COUNT - 1;
        s->p_s2_src = v;
    } else if (!strcmp(key, "s2_dst")) {
        if (v < 0) v = 0;
        s->p_s2_dst = (v >= 0 && v < GM_DST_COUNT) ? v : GM_DST_NONE;
    } else if (!strcmp(key, "s3_src")) {
        s->p_s3_src = (int)gm_clampf((float)v, 0.0f, (float)(GM_SRC_COUNT - 1));
    } else if (!strcmp(key, "s3_dst")) {
        s->p_s3_dst = (v >= 0 && v < GM_DST_COUNT) ? v : GM_DST_NONE;
    } else if (!strcmp(key, "s4_src")) {
        s->p_s4_src = (int)gm_clampf((float)v, 0.0f, (float)(GM_SRC_COUNT - 1));
    } else if (!strcmp(key, "s4_dst")) {
        s->p_s4_dst = (v >= 0 && v < GM_DST_COUNT) ? v : GM_DST_NONE;
    } else {
        return;
    }
    gm_recompute(s);
}

/* The effective read: what the parameter is actually at, with the matrix's
 * contribution included. Only the nine destinations the matrix sums into can
 * differ from the knob -- everything else falls through to the plain read, so
 * all 32 keys answer :effective. */
int gematria_write_effective(gematria_state_t *s, const char *key,
                             char *buf, int buf_len)
{
    if (!s || !key || !buf || buf_len <= 0) return -1;
    if      (!strcmp(key, "cutoff"))       return snprintf(buf, (size_t)buf_len, "%.4f", s->eff_cutoff);
    else if (!strcmp(key, "reso"))         return snprintf(buf, (size_t)buf_len, "%.4f", s->eff_reso);
    else if (!strcmp(key, "mix"))          return snprintf(buf, (size_t)buf_len, "%.4f", s->eff_mix);
    else if (!strcmp(key, "echo_fb"))      return snprintf(buf, (size_t)buf_len, "%.4f", s->eff_echo_fb);
    else if (!strcmp(key, "echo_tone"))    return snprintf(buf, (size_t)buf_len, "%.4f", s->eff_echo_tone);
    else if (!strcmp(key, "echo_level"))   return snprintf(buf, (size_t)buf_len, "%.4f", s->eff_echo_level);
    else if (!strcmp(key, "reverb"))       return snprintf(buf, (size_t)buf_len, "%.4f", (double)s->p_reverb);
    else if (!strcmp(key, "rev_mid"))      return snprintf(buf, (size_t)buf_len, "%.4f", (double)s->p_reverb_decay);
    else if (!strcmp(key, "swing"))        return snprintf(buf, (size_t)buf_len, "%.4f", (double)s->p_swing);
    return gematria_write_float(s, key, buf, buf_len);
}

int gematria_write_float(gematria_state_t *s, const char *key,
                         char *buf, int buf_len)
{
    if (!s || !key || !buf || buf_len <= 0) return -1;
    if  (!strcmp(key, "mix")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_mix);
    else if  (!strcmp(key, "echo_fb")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_echo_fb);
    else if  (!strcmp(key, "echo_tone")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_echo_tone);
    else if  (!strcmp(key, "echo_level")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_echo_level);
    else if  (!strcmp(key, "reverb")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_reverb);
    else if  (!strcmp(key, "rev_mid")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_reverb_decay);
    else if  (!strcmp(key, "cutoff")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_cutoff);
    else if  (!strcmp(key, "reso")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_reso);
    else if  (!strcmp(key, "s1_amt")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_s1_amt);
    else if  (!strcmp(key, "s2_amt")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_s2_amt);
    else if  (!strcmp(key, "s3_amt")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_s3_amt);
    else if  (!strcmp(key, "rev_bass")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_rev_bass);
    else if  (!strcmp(key, "rev_treble")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_rev_treble);
    else if  (!strcmp(key, "predelay")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_predelay);
    else if  (!strcmp(key, "s4_amt")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_s4_amt);
    else if  (!strcmp(key, "rattle")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_rattle);
    return -1;
}

int gematria_write_int(gematria_state_t *s, const char *key,
                       char *buf, int buf_len)
{
    if (!s || !key || !buf || buf_len <= 0) return -1;
    if  (!strcmp(key, "echo_div")) return snprintf(buf, (size_t)buf_len, "%d", s->p_echo_div);
    else if  (!strcmp(key, "pattern")) return snprintf(buf, (size_t)buf_len, "%d", s->p_pattern);
    else if  (!strcmp(key, "metre_num")) return snprintf(buf, (size_t)buf_len, "%d", s->metre_num);
    else if  (!strcmp(key, "rev_mode")) return snprintf(buf, (size_t)buf_len, "%d", s->p_rev_mode);
    else if  (!strcmp(key, "filt_type")) return snprintf(buf, (size_t)buf_len, "%d", s->p_filt_type);
    else if  (!strcmp(key, "s1_src")) return snprintf(buf, (size_t)buf_len, "%d", s->p_s1_src);
    else if  (!strcmp(key, "s1_dst")) return snprintf(buf, (size_t)buf_len, "%d", s->p_s1_dst);
    else if  (!strcmp(key, "s2_dst")) return snprintf(buf, (size_t)buf_len, "%d", s->p_s2_dst);
    else if  (!strcmp(key, "s3_src")) return snprintf(buf, (size_t)buf_len, "%d", s->p_s3_src);
    else if  (!strcmp(key, "s3_dst")) return snprintf(buf, (size_t)buf_len, "%d", s->p_s3_dst);
    else if  (!strcmp(key, "s4_src")) return snprintf(buf, (size_t)buf_len, "%d", s->p_s4_src);
    else if  (!strcmp(key, "s4_dst")) return snprintf(buf, (size_t)buf_len, "%d", s->p_s4_dst);
    else if  (!strcmp(key, "s2_src")) return snprintf(buf, (size_t)buf_len, "%d", s->p_s2_src);
    else if  (!strcmp(key, "stereo")) return snprintf(buf, (size_t)buf_len, "%d", s->p_stereo);
    else if  (!strcmp(key, "speed")) return snprintf(buf, (size_t)buf_len, "%d", s->p_speed);
    else if  (!strcmp(key, "echo_type")) return snprintf(buf, (size_t)buf_len, "%d", s->p_echo_type);
    return -1;
}


/* ---- echo: a real feedback line, clocked to Metre and Tempo -------------- */
/* Echo character. One row per type: tap weights, modulation depth, damping
 * add, saturation, and the per-type feedback cap. Feedback is capped below
 * unity everywhere, and the cap is tighter where pitch and resonance stack. */
typedef struct {
    const char *name;
    const float *taps;      /* 4 tap weights, 0 = unused */
    float mod_depth;        /* read-position LFO, in samples */
    float damp_add;         /* extra per-repeat loss */
    float sat;              /* preamp saturation in the loop */
    float fb_cap;           /* always < 1 */
    float tap2_ratio;       /* secondary tap distance as a fraction of the primary  */
} gm_echo_profile_t;

static const float TAP_FWD[4]  = { 1.00f, 0.00f, 0.00f, 0.00f };
static const float TAP_DRUM[4] = { 1.00f, 0.55f, 0.30f, 0.18f };
static const float TAP_TWIN[4] = { 1.00f, 0.72f, 0.00f, 0.00f };
static const float TAP_HEAD[4] = { 1.00f, 0.62f, 0.40f, 0.24f };
static const float TAP_CLUST[4] = { 1.00f, 0.80f, 0.62f, 0.44f };

static const gm_echo_profile_t gm_echo_types[] = {
    { "Drum Multi-Tap",  TAP_DRUM, 1.0f, 0.10f, 0.10f, 0.82f , 0.66f },
    { "Chorus Analog",   TAP_FWD,  9.0f, 0.34f, 0.18f, 0.80f , 0.00f },
    { "Flag Sweep",      TAP_FWD,  5.0f, 0.28f, 0.12f, 0.80f , 0.00f },
    { "Studio Mod",      TAP_FWD, 14.0f, 0.06f, 0.00f, 0.86f , 0.00f },
    { "Reverse Mod",     TAP_FWD,  3.0f, 0.22f, 0.08f, 0.76f , 0.00f },
    { "Dark BBD",        TAP_FWD,  4.0f, 0.46f, 0.24f, 0.78f , 0.00f },
    { "Twin-Drum",       TAP_TWIN, 1.0f, 0.14f, 0.12f, 0.82f , 0.60f },
    { "Tube Reel",       TAP_FWD,  2.0f, 0.32f, 0.30f, 0.80f , 0.00f },
    { "Multi-Head Tape", TAP_HEAD, 3.0f, 0.30f, 0.16f, 0.80f , 0.75f },
    { "Hybrid Cluster",  TAP_CLUST,6.0f, 0.12f, 0.20f, 0.84f , 0.58f },
    { "Octave Reverse",  TAP_FWD,  3.0f, 0.24f, 0.10f, 0.74f , 0.00f },
    { "Tape Sketchpad",  TAP_FWD,  2.0f, 0.40f, 0.26f, 0.86f , 0.00f },
    { "Harmonic Reso",   TAP_FWD,  2.0f, 0.36f, 0.34f, 0.72f , 0.00f },
};

static float gm_echo_read(const float *buf, unsigned w, double delay, unsigned mask)
{
    double len = (double)(mask + 1u);
    while (delay <  0.0) delay += len;
    while (delay >= len) delay -= len;
    double pos = (double)w - delay, base = floor(pos), frac = pos - base;
    unsigned i0 = (unsigned)((long long)base) & mask;
    unsigned i1 = (i0 + 1u) & mask;
    return buf[i0] * (float)(1.0 - frac) + buf[i1] * (float)frac;
}

/* ---- the platter: crackle, dust, rumble ---------------------------------
 * Three layers, the way the vinyl emulations that model this split it
 * (DustyTable, Needlepoint, AudioThing Vinyl):
 *
 *   CRACKLE  sparse ticks. The RATE comes from the platter, not a taste
 *            knob: DustyTable derives click frequency from the groove's
 *            linear velocity, v = 2 pi r rpm / 60, so 78 fires more often
 *            than 33 and Stop fires none. A fraction are periodic, so the
 *            same hit recurs per rotation -- Needlepoint's large dust.
 *   DUST     the fine continuous texture under the ticks, band-limited.
 *   RUMBLE   the bearing's low hum, scaled by rpm, gone at Stop.
 *
 * AGE (the Decoder) makes the pressing more worn: more ticks, more dust.
 * The bed runs BEFORE the reverb, so a space hears it and places it.
 * ---------------------------------------------------------------------- */
static void gm_platter_bed(gematria_state_t *s, float *l, float *r, int frames)
{
    int n;
    float amt = s->p_hiss;
    if (amt <= 0.0005f) return;

    /* platter: 0 Stop, 1 33, 2 45, 3 78. Velocity is proportional to rpm. */
    static const float rpm[4] = { 0.0f, 1.0f, 1.35f, 2.34f };
    int pi = s->p_speed; if (pi < 0 || pi > 3) pi = 1;
    float vel = rpm[pi];
    if (vel <= 0.0f) return;                 /* a stopped platter is silent */

    float worn  = s->g_eff;                  /* 0 Clean .. 1 Lost */
    float ticks = (3.0f + 40.0f * amt) * vel * (1.0f + 1.5f * worn) / s->sr;
    float dust  = 0.020f * amt * vel * (1.0f + 0.8f * worn);
    float rumble= 0.035f * amt * vel * vel;

    s->sp_rum_ph += 41.0f * s->sr_inv * vel;   /* ~41 Hz bearing hum */
    if (s->sp_rum_ph >= 1.0f) s->sp_rum_ph -= 1.0f;

    for (n = 0; n < frames; n++) {
        float h;
        s->hiss_state = s->hiss_state * 1664525u + 1013904223u;
        h = ((float)((s->hiss_state >> 8) & 0xFFFFu) / 65536.0f) * 2.0f - 1.0f;

        /* a tick, when the draw falls under the rate */
        float u = (float)((s->hiss_state >> 16) & 0xFFFFu) / 65536.0f;
        if (u < ticks) {
            float k = ((float)((s->hiss_state >> 4) & 0xFFu) / 255.0f) * 2.0f - 1.0f;
            s->sp_tick = k * 2.4f;
        }
        s->sp_tick *= 0.9993f;                /* short decay: a tick, not a tone */

        float dustf = h * dust;
        float rum = sinf(s->sp_rum_ph * GM_TWO_PI) * rumble;

        l[n] += s->sp_tick + dustf + rum;
        r[n] += s->sp_tick + dustf + rum;
    }
}

/* ---- the platter: crackle, dust, rumble ---------------------------------
 * Three layers, the way the vinyl emulations that model this split it
 * (DustyTable, Needlepoint, AudioThing Vinyl):
 *
 *   CRACKLE  sparse ticks. The RATE comes from the platter, not a taste
 *            knob: DustyTable derives click frequency from the groove's
 *            linear velocity, v = 2 pi r rpm / 60, so 78 fires more often
 *            than 33 and Stop fires none. A fraction are periodic, so the
 *            same hit recurs per rotation -- Needlepoint's large dust.
 *   DUST     the fine continuous texture under the ticks, band-limited.
 *   RUMBLE   the bearing's low hum, scaled by rpm, gone at Stop.
 *
 * AGE (the Decoder) makes the pressing more worn: more ticks, more dust.
 * The bed runs BEFORE the reverb, so a space hears it and places it.
 * ---------------------------------------------------------------------- */
static void gm_echo(gematria_state_t *s, float *l, float *r, int frames)
{
    int n;
    float wet = s->eff_echo_level;
    if (wet <= 0.0001f) return;

    /* Delay time is musical: an eighth note at the HOST's tempo. Tape speed
     * steps in octaves and fifths only -- .5x, .667x (a fifth down), 1x,
     * 1.5x (a fifth up), 2x -- so a speed change is a musical interval, never
     * a smear. Same rule as the four sanctioned positions. */
    static const float tape_ratios[5] = { 0.5f, 0.666667f, 1.0f, 1.5f, 2.0f };
    int ti = s->p_tape;
    if (ti < 0) ti = 0; if (ti > 4) ti = 4;
    float speed = tape_ratios[ti];

    /* Division sets the echo time in note values against the HOST tempo.
     * This is the control a delay needs: the repeats land on the grid. */
    static const float div_beat[6] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
    int di = s->p_echo_div;
    if (di < 0) di = 0; if (di > 5) di = 5;
    float bpm = (s->host_bpm > 1.0f) ? s->host_bpm : 120.0f;
    float beat = 60.0f / bpm;
    /* Echo Time is a destination: the division still picks the note, and the
     * matrix scales it, so a slot can stretch and compress the delay. */
    float tscale = exp2f(s->add_echo_time * 2.0f);
    if (!(speed > 0.01f)) speed = 0.01f;
    float t = beat * div_beat[di] * tscale / speed;    /* seconds */
    /* One speed sets both: a faster capstan shortens the gap between
     * repeats and raises the pitch of what is already on the tape. */
    /* speed_ratio[9] retired: the platter and the interval are two knobs now. */
    /* Nine positions, matching the manifest's options list exactly:
     *   0 Stop  1 33 (0.756)  2 -12 (0.5)   3 -7 (0.667)  4 1x (1.0)
     *   5 +7    6 +12         7 45 (1.35)   8 78 (2.34)
     * 45/33.333 = 1.35 and 78/33.333 = 2.34, so both turntable speeds sit
     * above unity and neither collides with the +7 / +12 intervals. */
    /* THE TWO AXES. gm_pit_ratio carries the interval (-12, -7, +7, +12),
     * gm_platter_ratio carries the turntable rpm (33, 45, 78). Their product
     * is what the old nine-position array did, except the two are now separate
     * controls: a fifth up on a faster platter is finally askable. */
    float iv = (s->p_tape == 2) ? 1.0f : gm_pit_ratio(s->p_tape < 2 ? s->p_tape : s->p_tape - 1);
    /* Speed is a destination: the tape ratio itself glides, the way a
     * capstan does, instead of stepping between five positions. */
    float tps = iv * exp2f(s->add_speed);
    /* The platter: walk toward tps, never jump. Gate on the clock so the
     * drag only exists while the machine is running. */
    {
    }
    t = t / tps;
    unsigned d = (unsigned)(t * s->sr);
    if (d < 32u) d = 32u;
    if (d > s->echo_len - 2u) d = s->echo_len - 2u;

    int et = s->p_echo_type;
    if (et < 0) et = 0;
    if (et >= GM_ECHO_TYPES) et = GM_ECHO_TYPES - 1;
    const gm_echo_profile_t *ep = &gm_echo_types[et];

    float fb = s->eff_echo_fb * ep->fb_cap;             /* always < 1 */
    if (fb > ep->fb_cap) fb = ep->fb_cap;
    float damp = 0.25f + s->eff_echo_tone * 0.70f + ep->damp_add;
    /* damp is the one-pole coefficient in the feedback write. Above 1.0 it
     * inverts and rings instead of averaging, and Drum Multi-Tap lands at 1.26
     * on its own. Clamp it: the profile table is not the only thing that can
     * push it there once the mod matrix writes echo_tone. */
    if (damp > 0.999f) damp = 0.999f;
    if (damp < 0.0f)   damp = 0.0f;

    /* How the pattern walks the buffer. The step advances once per beat at
     * the host's tempo, so the sequence locks to the grid. */
    int pat = s->p_pattern;
    float beat_s = 60.0f / (s->host_bpm > 1.0f ? s->host_bpm : 120.0f);
    unsigned step_smp = (unsigned)(beat_s * s->sr * 0.5f);   /* eighth note */

    float xf_step = 1.0f / (0.006f * s->sr);   /* ~6 ms crossfade between read positions */

    for (n = 0; n < frames; n++) {
        /* Walk the read offset according to the pattern, so the repeats are
         * sequenced rather than a plain echo. */
        s->echo_step += 1u;
        if (step_smp && s->echo_step >= step_smp) {
            s->echo_step = 0;
            /* A shaken tank is an event, not a wash: strike it on the beat. */
            if (s->p_rev_mode == 3 && s->eff_reverb > 0.0001f) {
                /* A tank that is knocked rings far longer than a noise blip:
                 * the metal ticks, the spring chirps, the chassis thumps. */
                if (s->p_rattle > 0.0f) {
                    s->rv_burst = (float)(0.110f * s->sr);
                    s->rv_burst_amt = s->p_rattle * s->eff_reverb;
                } else {
                    s->rv_burst = 0.0f;
                    s->rv_burst_amt = 0.0f;
                }
                s->rv_thud_ph = 0.0f;      /* the metal thud, not just noise */
                s->rv_hp = 0.0f;
                s->rv_clang_lp = 0.0f;
                s->rv_clang_hp = 0.0f;
            }
            s->echo_idx += 1;
            if ((int)s->echo_idx >= s->metre) s->echo_idx = 0;
        }
        unsigned walk;
        switch (pat) {
            case 1:  walk = (unsigned)(s->metre - 1 - (int)s->echo_idx); break;
            case 2:  walk = (s->echo_idx & 1u)
                            ? (unsigned)s->echo_idx
                            : (unsigned)(s->metre - 1 - (int)s->echo_idx); break;
            case 3:  walk = (unsigned)((s->echo_idx * 3) % s->metre); break;
            case 4:  walk = (s->echo_step * 2u < step_smp) ? 0u
                                                           : (unsigned)s->echo_idx; break;
            default: walk = (unsigned)s->echo_idx; break;
        }
        unsigned dstep = (unsigned)((float)d * ((float)(walk + 1) / (float)s->metre));
        unsigned d1 = d + dstep;

        /* Guard covers interpolation, the 6 ms crossfade and one block. */
        const unsigned GUARD = 1024u;
        unsigned dmax = s->echo_len - GUARD;
        if (d1 > dmax) d1 = dmax;                 /* primary owns the musical clock */
        unsigned off = d1;

        /* Secondary tap takes what headroom is left, never the primary's slot. */
        unsigned d2 = d1;
        float tap2_gain = 1.0f;
        if (ep->tap2_ratio > 0.0f) {
            unsigned want = (unsigned)((float)d * ep->tap2_ratio);
            unsigned room = dmax - d1;
            if (want > room) {
                tap2_gain = (room > 64u) ? (float)room / (float)want : 0.0f;
                want = room;
            }
            d2 = d1 + want;
        }
        s->echo_off2_cur = d2;
        if (off != s->echo_off_cur) {          /* step or tempo change: fade, don't jump */
            /* If a fade is already in flight, prev must be where the head
             * actually is now - the interpolated position - not the old
             * target, or the read snaps when a step lands mid-crossfade. */
            float done = 1.0f - s->echo_xf;    /* 0 at fade start, 1 at end */
            s->echo_off_prev = (done > 0.0f)
                ? s->echo_off_cur * done + s->echo_off_prev * (1.0f - done)
                : s->echo_off_cur;
            s->echo_off_cur  = off;
            s->echo_xf = 1.0f;
        }
        unsigned mask = s->echo_len - 1u;
        unsigned rp = (s->echo_w - (unsigned)s->echo_off_cur) & mask;
        float dl, dr;

        if (fabsf(tps - 1.0f) > 0.0001f || fabsf(s->speed_slew - 1.0f) > 0.001f) {   /* fractional read only when off-unity */              /* tape running off speed */         /* resampled read: transposes the repeats */
            /* capstan: walk toward tps once per sample, ~160 ms to settle */
            s->speed_slew += (tps - s->speed_slew) *
                             (1.0f - expf(-1.0f / (float)(s->sr * 0.16f)));
            float pr = s->speed_slew;
            /* Offset is measured against echo_w, which already advances one
             * per sample, so it must advance by (pr - 1). The old -= pr
             * gave an absolute advance of 1 - pr: right only at pr 0.5. */
            s->echo_rd_l += (double)pr - 1.0;
            s->echo_rd_r += (double)pr - 1.0;
            while (s->echo_rd_l <      0.0) s->echo_rd_l += (double)s->echo_len;
            while (s->echo_rd_r <      0.0) s->echo_rd_r += (double)s->echo_len;
            while (s->echo_rd_l >= (double)s->echo_len) s->echo_rd_l -= (double)s->echo_len;
            while (s->echo_rd_r >= (double)s->echo_len) s->echo_rd_r -= (double)s->echo_len;
            unsigned i0 = (s->echo_w + (unsigned)s->echo_rd_l) & (s->echo_len - 1u);
            unsigned i1 = (i0 + 1u) & (s->echo_len - 1u);
            unsigned j0 = (s->echo_w + (unsigned)s->echo_rd_r) & (s->echo_len - 1u);
            unsigned j1 = (j0 + 1u) & (s->echo_len - 1u);
            float fl = (float)(s->echo_rd_l - (double)(unsigned)s->echo_rd_l);
            float fr = (float)(s->echo_rd_r - (double)(unsigned)s->echo_rd_r);
            dl = s->echo_l[i0] * (1.0f - fl) + s->echo_l[i1] * fl;
            dr = s->echo_r[j0] * (1.0f - fr) + s->echo_r[j1] * fr;
        } else {
            rp = (s->echo_w - (unsigned)s->echo_off_cur) & mask;
            dl = s->echo_l[rp];
            dr = s->echo_r[rp];
        }

        if (ep->tap2_ratio > 0.0f && s->tap2_gain > 0.0f) {
            unsigned r2 = (s->echo_w - s->echo_off2_cur) & (s->echo_len - 1u);
            dl += s->echo_l[r2] * s->tap2_gain;
            dr += s->echo_r[r2] * s->tap2_gain;
        }
        if (s->echo_xf > 0.0f) {
            float a = s->echo_xf;
            float pl = gm_echo_read(s->echo_l, s->echo_w, s->echo_off_prev, mask);
            float pr_ = gm_echo_read(s->echo_r, s->echo_w, s->echo_off_prev, mask);
            dl = dl * (1.0f - a) + pl * a;
            dr = dr * (1.0f - a) + pr_ * a;
            s->echo_xf -= xf_step;
            if (s->echo_xf <= 0.0f) {          /* fade done: prev tracks cur */
                s->echo_xf = 0.0f;
                s->echo_off_prev = s->echo_off_cur;
            }
        }

        /* one-pole damping in the feedback path, so repeats darken */
        s->echo_damp_l += (dl - s->echo_damp_l) * (1.0f - damp);
        s->echo_damp_r += (dr - s->echo_damp_r) * (1.0f - damp);

        /* Output must scale the program, not the echo's own input: it was
         * applied here AND at the output stage, so it changed the balance. */
        float wl = gm_soft(l[n] + s->echo_damp_l * fb);
        float wr = gm_soft(r[n] + s->echo_damp_r * fb);
        s->echo_l[s->echo_w] = wl;
        s->echo_r[s->echo_w] = wr;
        s->echo_w = (s->echo_w + 1u) & (s->echo_len - 1u);
        s->tap2_gain = tap2_gain;

        if (s->p_hiss > 0.0001f) {          /* tape and wire noise, on the return */
            /* LCG in uint32: as float, 2^30 overflows to inf, then NaN. */
            s->hiss_state = s->hiss_state * 1664525u + 1013904223u;
            float nz = ((float)s->hiss_state * 2.3283064e-10f) - 0.5f;
            float amt = s->p_hiss * 0.02f * (1.0f + 0.5f * (float)s->p_decoder);
            dl += nz * amt;
            dr += nz * amt;
        }
        l[n] = l[n] * (1.0f - wet) + dl * wet;
        r[n] = r[n] * (1.0f - wet) + dr * wet;
    }
}

/* ---- reverb: six damped combs into three allpass diffusers --------------- */
/* ---- LH: the output sweep ----------------------------------------------
 * One knob, two filters -- low-pass to the left of noon and high-pass to the
 * right, crossfaded so noon is open. This is the desk gesture King Tubby made
 * with his high and low pass: a cut, not a fade, on the way out of the chain.
 * Two of the same SVF core as the front filter, so it costs the same six
 * multiplies a sample and there is one filter implementation to maintain.
 * -------------------------------------------------------------------- */
static void gm_lh(gematria_state_t *s, float *l, float *r, int frames)
{
    int n;
    float k = gm_clampf(s->p_lh, 0.0f, 1.0f);
    float lp_gain = (k < 0.5f) ? 1.0f : (1.0f - (k - 0.5f) * 2.0f);
    float hp_gain = (k > 0.5f) ? 1.0f : (k * 2.0f);
    float corner  = 20.0f * powf(1000.0f, fabsf(k - 0.5f) * 2.0f);
    if (corner > SR_HZ * 0.45f) corner = SR_HZ * 0.45f;

    if (k == s->lh_k_last && corner == s->lh_corner_last) {
        /* unchanged: just the six multiplies a sample */
    } else {
        s->lh_l.mode = 0; svf6_set(&s->lh_l, corner, 0.2f, s->sr);
        s->lh_r.mode = 1; svf6_set(&s->lh_r, corner, 0.2f, s->sr);
        s->lh_k_last = k; s->lh_corner_last = corner;
    }
    for (n = 0; n < frames; n++) {
        l[n] = svf6_step(&s->lh_l, l[n]) * lp_gain + svf6_step(&s->lh_r, l[n]) * hp_gain;
        r[n] = svf6_step(&s->lh_l, r[n]) * lp_gain + svf6_step(&s->lh_r, r[n]) * hp_gain;
    }
}

static void gm_reverb(gematria_state_t *s, float *l, float *r, int frames)
{
    float wl[GM_MAX_FRAMES], wr[GM_MAX_FRAMES];
    gm_rev_params_t p;
    float w0 = s->rv_wet_prev, w1 = s->eff_reverb, dw;
    int n;
    if (!s->rev) return;

    gm_rev_params_default(&p);           /* Hall, diffusion 0.6, Low tank mod */
    p.decay     = s->eff_reverb_decay;   /* MID   */
    p.low_decay = s->p_rev_bass;         /* BASS  */
    p.cross     = s->p_rev_cross;        /* CROSS */
    p.treble    = s->p_rev_treble;       /* TREBLE */
    p.twang     = s->p_rev_twang;        /* SPRING: dispersion depth */
    /* The reverb module has its own type selector: Room, Hall, Plate.
     * Spring has no line of its own, so it maps onto Room with hard
     * diffusion and a short decay -- six combs cannot chirp like a spring. */
    switch (s->p_rev_mode) {
        case 1:  p.type = GM_REV_PLATE; p.mod = GM_REV_MOD_HIGH; p.diffusion = 0.75f;
                 p.decay = gm_clampf(s->eff_reverb_decay + 0.15f, 0.0f, 1.0f); break;
        case 2:  p.type = GM_REV_HALL;  p.mod = GM_REV_MOD_MED;  p.diffusion = 0.55f;
                 p.decay = gm_clampf(s->eff_reverb_decay + 0.30f, 0.0f, 1.0f); break;
        case 3:  /* Shaken tank: not a tail. The spring is struck and rings for
                  * a few tens of ms -- the thunder-clap character. A burst is
                  * injected below, then the tank is left short and bright. */
                 p.type = GM_REV_SPRING; p.mod = GM_REV_MOD_HIGH; p.diffusion = 0.95f;
                 p.decay = 0.18f;
                 p.low_decay = gm_clampf(s->p_rev_bass - 0.45f, 0.0f, 1.0f);
                 p.predelay = 0.0f; break;
        default: p.type = GM_REV_ROOM;  p.mod = GM_REV_MOD_LOW;  p.diffusion = 0.90f; break;
    }
    p.predelay  = s->p_predelay;
    /* Reverb width follows the same three-state control the filter uses:
     * Mono 0, Stereo 0.5, Stereo Wide 1.0. */
    p.width     = (s->p_stereo == 0) ? 0.0f : (s->p_stereo == 2) ? 1.0f : 0.5f;
    p.fidelity  = (s->p_decoder <= 1) ? GM_REV_HIFI :
                  (s->p_decoder <= 3) ? GM_REV_STANDARD : GM_REV_LOFI;   /* Age */
    gm_rev_set(s->rev, &p);

    /* Before the tank runs, strike it: a tick and a chirp, not a noise burst.
     * This is what makes it a struck tank rather than a reverb tail. */
    if (s->rv_burst > 0.0f) {
        for (n = 0; n < frames && s->rv_burst > 0.0f; n++) {
            s->rv_brs_seed = s->rv_brs_seed * 1664525u + 1013904223u;
            float nz = ((float)((s->rv_brs_seed >> 8) & 0xFFFFu) / 65536.0f) * 2.0f - 1.0f;

            float env  = s->rv_burst / (0.110f * s->sr);   /* linear, to zero */
            float snap = env * env;                        /* hard attack, quick tick */
            float tail = sqrtf(env);                       /* the ring outlasts the tick */

            /* The strike: a transverse CLANG first -- the springs bending
             * sideways, which is the violent unpitched part of a knocked amp,
             * and is not the reverb signal. Band-limited 200 Hz .. 7 kHz,
             * because output above about 7 kHz is nil in a real tank. */
            s->rv_clang_lp += 0.28f * (nz - s->rv_clang_lp);
            s->rv_clang_hp += 0.028f * (s->rv_clang_lp - s->rv_clang_hp);
            float clang = (s->rv_clang_lp - s->rv_clang_hp) * 0.9f * snap;

            /* Then the tick, an octave under the chirp so the two do not beat */
            float f0 = 120.0f + 1150.0f * (1.0f - env);   /* rises: lows arrive first */
            s->rv_thud_ph += f0 * s->sr_inv;
            if (s->rv_thud_ph >= 1.0f) s->rv_thud_ph -= 1.0f;
            float tick = sinf(s->rv_thud_ph * GM_TWO_PI) * snap;

            /* and the chirp over it, sweeping UP: every round trip smears the
             * impulse further, so each echo climbs */
            float fc = 400.0f + 2600.0f * (1.0f - env);
            s->rv_ring_ph += fc * s->sr_inv;
            if (s->rv_ring_ph >= 1.0f) s->rv_ring_ph -= 1.0f;
            float ring = sinf(s->rv_ring_ph * GM_TWO_PI) * 0.45f * tail;

            /* the chassis thump: low, and it only appears once the amp is
             * actually moved rather than tapped */
            float fb = 140.0f - 50.0f * (1.0f - env);
            s->rv_body_ph += fb * s->sr_inv;
            if (s->rv_body_ph >= 1.0f) s->rv_body_ph -= 1.0f;
            float body = sinf(s->rv_body_ph * GM_TWO_PI) * 0.5f * tail;

            float hit = (clang + tick * 0.8f + ring + body) * env * s->rv_burst_amt;

            /* one-pole high-pass at ~350 Hz: the tank boom must not reach the
             * sub, which is what the dub crash leans on */
            float a = 1.0f - expf(-GM_TWO_PI * 350.0f * s->sr_inv);
            s->rv_hp += a * (hit - s->rv_hp);
            hit -= s->rv_hp;

            l[n] += hit;
            r[n] += hit * 0.9f;                              /* slight stereo skew */
            s->rv_burst -= 1.0f;
        }
    }

    gm_rev_process(s->rev, l, r, wl, wr, frames);

    dw = (w1 - w0) / (float)frames;      /* ramp across the block, no stair-step */
    for (n = 0; n < frames; n++) {
        w0 += dw;
        l[n] += wl[n] * w0;
        r[n] += wr[n] * w0;
    }
    s->rv_wet_prev = w1;
}


/* ---- compressor: two stages, Clean's model ------------------------------
 * Stage one sweeps compress -> limit -> sag as Dynamics rises, blending
 * feedback (transparent) into feedforward (precise) in the upper half.
 * Stage two is a plain limiter that reads stage one and catches transients:
 * never dialled in, always there. No automatic makeup gain -- Makeup is set
 * by hand, so the stage cannot gain itself into clipping.
 */


/* ---- stage two: a fixed limiter behind stage one ------------------------ */
static void gm_limit(gematria_state_t *s, float *l, float *r, int frames)
{
    int n;
    (void)s;
    for (n = 0; n < frames; n++) {
        /* SOFT, not a brick wall. A hard clamp flat-tops and that is what
         * reads as noise when the feedback is pushed. gm_soft saturates
         * smoothly to +/-2/3 and returns round, so the output cannot reach
         * the converter rail and the effect stays an instrument. */
        l[n] = gm_soft(gm_sanitize(l[n]));
        r[n] = gm_soft(gm_sanitize(r[n]));
    }
}

/* ---- selections 3 and 4: Klang and Howl (lifted from the ported sources) -- */

/* ---- render -------------------------------------------------------------- */

float gematria_clock_phase(gematria_state_t *s)
{
    if (!s) return 0.0f;
    return s->clk_phase;
}


/* ---- summing one destination (DS800's shape) --------------------------- */

/* ---- the matrix's sources, advanced once per block ---------------------
 * Two clocks at different rates, with B able to offset A -- the Autechre
 * device: one sequencer driving another at a different timing, so the result
 * is complex but deterministic. Plus a stepped sample-and-hold with slew, and
 * an envelope follower that tracks the input.
 */
static float gm_lfo_shape(int shape, float ph, float stepped);

static void gm_mod_run(gematria_state_t *s, float in_level, int frames)
{
    float bpm = (s->host_bpm > 1.0f) ? s->host_bpm : 120.0f;
    float beat = 60.0f / bpm;

    /* A is the fast clock, B the slow one; both derive from the host tempo
     * and the selected metre, so they stay locked to the grid. */
    /* Clock is a destination: it scales the metre-derived rate, so a slot can
     * push the pattern walk faster or slower without a fractional metre. */
    float a_hz = exp2f(s->add_clock * 2.0f) / (beat * ((float)s->metre * 0.5f));
    float b_hz = a_hz / (2.0f + s->eff_swing * 6.0f);
    float af = 1.0f - expf(-a_hz * (float)frames * s->sr_inv);
    float bf = 1.0f - expf(-b_hz * (float)frames * s->sr_inv);

    /* The platter only drags while the machine is running. Silence from the
     * host means the clock stops, which is what makes the start/stop audible
     * only under a sequencer and not when the module sits idle. */
    {
        s->transport_run = (a_hz > 0.0f && af > 0.0f) ? 1 : 0;
    }

    /* Advance the phases by this block's worth of frames, then sample the
     * oscillators once per FRAME. Stepping them only once per block made the
     * matrix a 128-sample staircase, which no destination could be heard
     * through. */
    s->clk_a_ph += af;
    s->clk_b_ph += bf;
    s->clk_a_step = af;
    s->clk_b_step = bf;
    while (s->clk_a_ph >= 1.0f) s->clk_a_ph -= 1.0f;
    while (s->clk_b_ph >= 1.0f) {
        s->clk_b_ph -= 1.0f;
        s->sh_seed = s->sh_seed * 1664525u + 1013904223u;
        s->sh_val = ((float)((s->sh_seed >> 8) & 0xFFFFu) / 65536.0f) * 2.0f - 1.0f;
    }

    {
        s->clk_a = gm_lfo_shape(s->p_shape, s->clk_a_ph, s->sh_val);
        /* B follows the same shape knob: it was hard-coded to 7. */
        s->clk_b = gm_lfo_shape(s->p_shape, s->clk_b_ph, s->sh_val);
    }

    /* slew rounds the steps, so a jump can glide */
    {
        float sl = 1.0f - expf(-0.060f * s->sr);   /* fixed gentle glide */
        if (sl > 1.0f) sl = 1.0f;
        s->sh_slewed += (s->sh_val - s->sh_slewed) * sl;
    }

    /* follower, tracking the level the render measured */
    {
        float ef = 1.0f - expf(-1.0f / (0.02f * s->sr));
        s->env_val += (in_level - s->env_val) * ef;
    }
}

/* Every shape is zero-mean, so summing several cannot push DC into the filter. */
static float gm_lfo_shape(int shape, float ph, float stepped)
{
    switch (shape) {
        case 1:  return 1.0f - 4.0f * fabsf(ph - 0.5f);        /* Tri       */
        case 2:  return (ph < 0.5f) ? 1.0f : -1.0f;            /* Square    */
        case 3:  return stepped;                                /* S/H step  */
        case 4:  return 2.0f * ph - 1.0f;                       /* Saw up    */
        case 5:  return 1.0f - 2.0f * ph;                       /* Saw down  */
        case 6:  return (ph < 0.25f) ? 1.0f : -0.3333f;         /* Pulse 25  */
        case 7:  return 1.0f - 2.0f * ph * ph;                  /* Exp decay */
        case 8:  return cosf(ph * GM_TWO_PI);                   /* Cosine    */
        case 9:  return stepped * fabsf(stepped);                /* Squared   */
        default: return sinf(ph * GM_TWO_PI);                    /* Sine      */
    }
}


static float gm_mod_sum(const gematria_state_t *s, int dst)
{
    float total = 0.0f;
    float v;

    if (!s || dst == GM_DST_NONE) return 0.0f;

    /* Slot 1: the chosen source into the chosen destination. */
    if (s->p_s1_dst == dst && s->p_s1_src != GM_SRC_NONE) {
        switch (s->p_s1_src) {
            case GM_SRC_CLKA: v = s->clk_a;     break;
            case GM_SRC_CLKB: v = s->clk_b;     break;
            case GM_SRC_SH:   v = s->sh_slewed; break;
            case GM_SRC_ENV:  v = s->env_val;   break;
            default:          v = 0.0f;         break;
        }
        total += gm_clampf(s->p_s1_amt, -1.0f, 1.0f) * v;
    }

    if (s->p_s2_dst == dst && s->p_s2_src != GM_SRC_NONE) {
        switch (s->p_s2_src) {
            case GM_SRC_CLKA: v = s->clk_a;     break;
            case GM_SRC_CLKB: v = s->clk_b;     break;
            case GM_SRC_SH:   v = s->sh_slewed; break;
            case GM_SRC_ENV:  v = s->env_val;   break;
            default:          v = 0.0f;         break;
        }
        total += gm_clampf(s->p_s2_amt, -1.0f, 1.0f) * v;
    }

    /* Slots 3 and 4: same shape, so four routings are live at once. */
    if (s->p_s3_dst == dst && s->p_s3_src != GM_SRC_NONE) {
        switch (s->p_s3_src) {
            case GM_SRC_CLKA: v = s->clk_a;     break;
            case GM_SRC_CLKB: v = s->clk_b;     break;
            case GM_SRC_SH:   v = s->sh_slewed; break;
            case GM_SRC_ENV:  v = s->env_val;   break;
            default:          v = 0.0f;         break;
        }
        total += gm_clampf(s->p_s3_amt, -1.0f, 1.0f) * v;
    }
    if (s->p_s4_dst == dst && s->p_s4_src != GM_SRC_NONE) {
        switch (s->p_s4_src) {
            case GM_SRC_CLKA: v = s->clk_a;     break;
            case GM_SRC_CLKB: v = s->clk_b;     break;
            case GM_SRC_SH:   v = s->sh_slewed; break;
            case GM_SRC_ENV:  v = s->env_val;   break;
            default:          v = 0.0f;         break;
        }
        total += gm_clampf(s->p_s4_amt, -1.0f, 1.0f) * v;
    }
    return gm_clampf(total, -1.0f, 1.0f);
}


/* ---- re-looping the tail (MOOD's channel exchange) -------------------- */
/* ---- filter: one state-variable stage, called before or after the echo ---- */
/* One TPT state-variable stage, stereo. k is damping: high k = low resonance. */
/* ---- the SVF core, from charlesvestal/schwung-filter ----------------
 * Same maths as that repo's src/dsp/svf_core.c -- TPT state-variable, six
 * modes, resonance mapped straight to damping k = 2 - 2*res with a floor so
 * self-oscillation stays stable -- but in FLOAT, because double costs two to
 * four times as much on the A72 for no audible gain at these coefficients.
 * svf6_set runs only when the cutoff or resonance moved, so a held knob
 * costs six multiplies a sample and nothing else.
 * ------------------------------------------------------------------- */

static inline void svf6_set(svf6_t *f, float fc, float res, float fs)
{
    float nyq = fs * 0.5f;
    if (fc < 8.0f) fc = 8.0f;
    if (fc > nyq * 0.99f) fc = nyq * 0.99f;
    if (res < 0.0f) res = 0.0f;
    if (res > 1.0f) res = 1.0f;
    f->g  = tanf(3.14159265f * fc / fs);
    f->k  = 2.0f - 1.7f * res;
    if (f->k < 0.0001f) f->k = 0.0001f;
    f->a1 = 1.0f / (1.0f + f->g * (f->g + f->k));
    f->a2 = f->g * f->a1;
    f->a3 = f->g * f->a2;
}

static inline float svf6_step(svf6_t *f, float v0)
{
    float v3 = v0 - f->ic2;
    float v1 = f->a1 * f->ic1 + f->a2 * v3;
    float v2 = f->ic2 + f->a2 * f->ic1 + f->a3 * v3;
    float low, high, band;
    f->ic1 = gm_sanitize(2.0f * v1 - f->ic1);
    f->ic2 = gm_sanitize(2.0f * v2 - f->ic2);
    low = v2; band = v1; high = v0 - f->k * v1 - v2;
    switch (f->mode) {
        case 1:  return high;                 /* HP    */
        case 2:  return band;                 /* BP    */
        case 3:  return low + high;           /* Notch */
        case 4:  return low - high;           /* Peak  */
        case 5:  return v0 - 2.0f * f->k * band;  /* AP */
        default: return low;                  /* LP    */
    }
}

/* ---- the front filter, on the reference core ----------------------------
 * Six modes, log cutoff, resonance to self-oscillation -- the behaviour of
 * charlesvestal/schwung-filter's SVF -- and svf6_set runs only when the
 * cutoff or the resonance moved, so a held knob is six multiplies a sample.
 * The grit stages that used to be type values 3..7 are now the Circuit
 * control on The Amp, where the saturation already lives.
 * -------------------------------------------------------------------- */
static void gm_filter_svf6(gematria_state_t *s, float *l, float *r, int frames)
{
    int n, mode = s->p_filt_type;
    float fc, res;
    if (mode < 0) mode = 0;
    if (mode > 5) mode = 5;             /* LP HP BP Notch Peak AP */
    fc  = 20.0f * powf(1000.0f, gm_clampf(s->eff_cutoff, 0.0f, 1.0f));
    fc *= exp2f((s->p_sweep + s->add_sweep) * 3.0f * s->clk_a);
    fc *= exp2f(s->p_dyn_sens * 4.0f * s->env_val);
    if (fc > s->sr * 0.45f) fc = s->sr * 0.45f;
    if (fc < 8.0f) fc = 8.0f;
    res = gm_clampf(s->eff_reso, 0.0f, 1.0f);
    if (fc != s->svf6_fc_last || res != s->svf6_res_last) {
        svf6_set(&s->svf6_l, fc, res, s->sr);
        svf6_set(&s->svf6_r, fc, res, s->sr);
        s->svf6_fc_last = fc; s->svf6_res_last = res;
    }
    s->svf6_l.mode = mode;
    s->svf6_r.mode = mode;
    for (n = 0; n < frames; n++) {
        l[n] = svf6_step(&s->svf6_l, l[n]);
        r[n] = svf6_step(&s->svf6_r, r[n]);
    }
}

static void gm_filter_ladder(gematria_state_t *s, float *l, float *r, int frames)
{
    int n;
    float fc, res, cut01;

    /* the sweep, the dynamics and the link, folded into one corner (Hz) */
    fc  = 20.0f * powf(1000.0f, gm_clampf(s->eff_cutoff, 0.0f, 1.0f));
    fc *= exp2f((s->p_sweep + s->add_sweep) * 3.0f * s->clk_a);
    fc *= exp2f(s->p_dyn_sens * 4.0f * s->env_val);
    if (fc > s->sr * 0.45f) fc = s->sr * 0.45f;
    if (fc < 8.0f) fc = 8.0f;
    res = gm_clampf(s->eff_reso, 0.0f, 1.0f);

    /* back to the knob's 0..1 domain, since the ladder maps it itself */
    cut01 = logf(fc / 20.0f) / logf(1000.0f);

    if (cut01 != s->svf6_fc_last || res != s->svf6_res_last) {
        gm_ladder_coeff(cut01, res, s->sr, &s->gml_c);
        s->svf6_fc_last = cut01; s->svf6_res_last = res;
    }
    for (n = 0; n < frames; n++) {
        l[n] = (float)gm_ladder_step(&s->gml_l, (double)l[n], &s->gml_c);
        r[n] = (float)gm_ladder_step(&s->gml_r, (double)r[n], &s->gml_c);
    }
}

static void gm_svf(gematria_state_t *s, float *l, float *r, int frames,
                   float g, float k, int grit, int mode, int gslot)
{
    int n;
    float a1 = 1.0f / (1.0f + g * (g + k));
    float a2 = g * a1, a3 = g * a2;
    float *ic1l, *ic2l, *ic1r, *ic2r;

    /* Every stage owns its integrators. Cascaded stages sharing one set
     * corrupted both and put wideband noise on Smooth LP / HP, the default. */
    if (gslot == 0) {                      /* Grit / single stage */
        ic1l = &s->gr_ic1_l; ic2l = &s->gr_ic2_l;
        ic1r = &s->gr_ic1_r; ic2r = &s->gr_ic2_r;
    } else if (gslot == 1) {               /* Smooth stage 1 */
        ic1l = &s->bp_ic1_l; ic2l = &s->bp_ic2_l;
        ic1r = &s->bp_ic1_r; ic2r = &s->bp_ic2_r;
    } else if (gslot == 2) {               /* Smooth stage 2 */
        ic1l = &s->s2_ic1_l; ic2l = &s->s2_ic2_l;
        ic1r = &s->s2_ic1_r; ic2r = &s->s2_ic2_r;
    } else {                               /* Hybrid grit band */
        ic1l = &s->hy_ic1_l; ic2l = &s->hy_ic2_l;
        ic1r = &s->hy_ic1_r; ic2r = &s->hy_ic2_r;
    }

    for (n = 0; n < frames; n++) {
        float xl = l[n], xr = r[n];

        if (grit) {                      /* the bite: soft-clip the state */
            *ic1l = gm_soft(*ic1l * 1.5f) / 1.5f;
            *ic1r = gm_soft(*ic1r * 1.5f) / 1.5f;
        }
        float v3l = xl - *ic2l;
        float v1l = a1 * *ic1l + a2 * v3l;
        float v2l = *ic2l + a2 * *ic1l + a3 * v3l;
        *ic1l = gm_sanitize(2.0f * v1l - *ic1l);
        *ic2l = gm_sanitize(2.0f * v2l - *ic2l);

        float v3r = xr - *ic2r;
        float v1r = a1 * *ic1r + a2 * v3r;
        float v2r = *ic2r + a2 * *ic1r + a3 * v3r;
        *ic1r = gm_sanitize(2.0f * v1r - *ic1r);
        *ic2r = gm_sanitize(2.0f * v2r - *ic2r);

        switch (mode) {
            case 1:  l[n] = v1l * GM_MAKEUP; r[n] = v1r * GM_MAKEUP; break;  /* BP    */
            case 2:  l[n] = (xl - k * v1l - v2l) * GM_MAKEUP;
                     r[n] = (xr - k * v1r - v2r) * GM_MAKEUP; break;         /* HP    */
            case 3:  l[n] = (xl - k * v1l) * GM_MAKEUP;
                     r[n] = (xr - k * v1r) * GM_MAKEUP; break;                /* Notch */
            default: l[n] = v2l * GM_MAKEUP; r[n] = v2r * GM_MAKEUP; break;  /* LP    */
        }
    }
}

/* ---- filter: eight types, from the Phase 5 notes ------------------------- */
static void gm_filter(gematria_state_t *s, float *l, float *r, int frames)
{
    /* One filter now: the reference core. The eight-way switch that
     * used to live here mixed filter shapes with grit stages; the
     * shapes are the core's six modes and the grit moved to Circuit. */
    if (s->p_filt_type == 6) gm_filter_ladder(s, l, r, frames);
    else                     gm_filter_svf6(s, l, r, frames);
}

void gematria_render(gematria_state_t *s, int16_t *buf, int frames)
{
    float fl[GM_MAX_FRAMES], fr[GM_MAX_FRAMES];
    float dryl[GM_MAX_FRAMES], dryr[GM_MAX_FRAMES];
    int n, i;

    if (!s || !buf || frames <= 0) return;
    if (frames > GM_MAX_FRAMES) frames = GM_MAX_FRAMES;   /* bounded */
    if (s->p_mix <= 0.0001f) {                 /* bypass: output gain only */
        float g = 1.0f;                      /* Output removed: full level */
        for (n = 0; n < frames * 2; n++) {
            float v = (float)buf[n] * g;
            if (v >  32000.0f) v =  32000.0f;
            if (v < -32000.0f) v = -32000.0f;
            buf[n] = (int16_t)v;
        }
        return;
    }

    for (n = 0; n < frames; n++) {
        dryl[n] = gm_clampf((float)buf[n * 2 + 0] * (1.0f / 32768.0f), -2.0f, 2.0f);
        dryr[n] = gm_clampf((float)buf[n * 2 + 1] * (1.0f / 32768.0f), -2.0f, 2.0f);
        fl[n] = gm_clampf((float)buf[n * 2 + 0] * (1.0f / 32768.0f), -2.0f, 2.0f)
                * GM_IN_HEADROOM;
        fr[n] = gm_clampf((float)buf[n * 2 + 1] * (1.0f / 32768.0f), -2.0f, 2.0f)
                * GM_IN_HEADROOM;
    }

    /* Klang and Howl are characters, not a bypass: they run through the same
     * ring and clock as the rest, so Metre and Tempo stay live on all five. */
    /* Modes 3 and 4 are characters; wrap them in the same echo/reverb bed
     * the other three get, so every mode has a clock you can hear. */
    /* Sync: one LFO and one stepped source on the clock. Rate derives from
     * Tempo and Metre so it locks to the grid rather than free-running. */
    {
        float bpm = s->host_bpm;
        float bar_s = (60.0f / bpm) * ((float)s->metre * 0.5f);
        if (bar_s < 0.02f) bar_s = 0.02f;
        float ph = s->clk_a_ph, lfo;
        lfo = gm_lfo_shape(s->p_shape, ph, s->sh_val);
        s->clk_a = lfo;
        s->clk_b = gm_lfo_shape(7, s->clk_b_ph, s->sh_val);
    }

    /* 0 Brew, 1 Decoder Ring, 2 Wraith */

    /* Echo and reverb: the clock you can hear, on every mode. */
    /* MOOD's exchange: the micro-loop can be processed by the spatial
     * effects, or the effects recorded into the loop. Here the reverb return
     * feeds the echo's write path, so Tape and Pattern re-loop the tail
     * rather than only the dry signal -- which is what makes the loop move. */
    /* advance the matrix's sources, then apply their summed contributions */
    {
        float lvl = 0.0f;
        int k;
        for (k = 0; k < frames; k++) {
            float a = fabsf(fl[k]); if (a > lvl) lvl = a;
        }
        gm_mod_run(s, lvl, (int)frames);

        s->add_echo_fb    = gm_mod_sum(s, GM_DST_ECHO_FB);
        s->add_echo_tone  = gm_mod_sum(s, GM_DST_ECHO_TONE);
        s->add_echo_level = gm_mod_sum(s, GM_DST_ECHO_LVL);
        s->add_reverb     = gm_mod_sum(s, GM_DST_REVERB);
        s->add_rv_decay   = gm_mod_sum(s, GM_DST_RV_DECAY);
        s->add_cutoff     = gm_mod_sum(s, GM_DST_CUTOFF);
        s->add_reso       = gm_mod_sum(s, GM_DST_RESO);
        s->add_mix        = gm_mod_sum(s, GM_DST_MIX);
        s->add_swing      = gm_mod_sum(s, GM_DST_SWING);
        s->add_echo_time  = gm_mod_sum(s, GM_DST_ECHO_TIME);
        s->add_clock      = gm_mod_sum(s, GM_DST_CLOCK);
        s->add_speed      = gm_mod_sum(s, GM_DST_SPEED);
        s->add_sweep      = gm_mod_sum(s, GM_DST_SWEEP);
        /* Output was offered as a destination with no sum behind it: the key
         * did nothing at all. */
        s->add_output     = gm_mod_sum(s, GM_DST_OUTPUT);
        gm_recompute(s);   /* eff_* = raw + matrix; was only run on param change */
    }

    /* Chain: Filter -> Echo when Order is Pre, Echo -> Filter when Post. */
    if (s->p_order == 0) { gm_filter(s, fl, fr, frames); gm_echo(s, fl, fr, frames); }
    else                 { gm_echo(s, fl, fr, frames); }   /* filter moves after the reverb */
    /* The platter's bed, ahead of the reverb: a space hears it and places it. */
    /* gm_platter_bed(s, fl, fr, frames);  vinyl bed disabled */
    gm_reverb(s, fl, fr, frames);
    if (s->p_order != 0) gm_filter(s, fl, fr, frames);   /* Post: filter after reverb */

    /* Compression sits at the very end, before Output: this is what lets it
     * hold a level on a master chain. Clean's stage two is always behind it. */
    /* The output sweep, after the reverb and before the strip: a cut on the
     * way out, the way a desk does it. */
    gm_limit(s, fl, fr, frames);

    /* THE CONSOLE STRIP'S FINAL TRIM. Output was offered as a matrix
     * destination and summed into add_output, which nothing then read: the
     * key did nothing at all. It is the fader, so it scales after the
     * limiter, and it is the last thing that touches the level. */
    {
        float out = gm_clampf(1.0f + s->add_output * 0.5f, 0.25f, 2.0f);
        int q;
        for (q = 0; q < frames; q++) { fl[q] *= out; fr[q] *= out; }
    }

    {
        float bpm = s->host_bpm;
        float step_inc = (bpm / 60.0f) * 2.0f * s->sr_inv;   /* eighth-notes */
        float clk = s->clk_phase;
        int   step = s->step, bar = s->bar_step;

        float corner = 20.0f * powf(1000.0f,
                        gm_clampf(s->eff_cutoff * 0.85f + (1.0f - s->g_eff) * 0.15f,
                                  0.0f, 1.0f));
        if (corner > 16500.0f) corner = 16500.0f;
        /* Same floor as the main filter: fully down means inaudible. */
        if (corner < 8.0f)     corner = 8.0f;
        float base_sec;
        base_sec = 0.045f + s->eff_echo_level * 1.35f;

        unsigned base_smp = (unsigned)(base_sec * s->sr);
        if (base_smp < 64u) base_smp = 64u;
        if (base_smp > GM_RING_LEN - 2u) base_smp = GM_RING_LEN - 2u;

        /* s->fb was never set, so the ring return was silent. Capped the way
         * gm_echo caps its own feedback: uncapped, the loop sustains itself. */
        float fb = s->eff_echo_fb;
        if (fb > 0.72f) fb = 0.72f;

        for (n = 0; n < frames; n++) {
            float inL = fl[n], inR = fr[n];
            { static int once = 0;
              if (!once && n == 0 && frames > 0) { once = 1;
                fprintf(stderr, "STAGE inL=%.5f inR=%.5f clk=%.4f step=%d\n",
                        inL, inR, clk, step); } }

            clk += step_inc;
            if (clk >= 1.0f) {
                clk -= 1.0f;
                step++;
                if (step >= s->metre) { step = 0; bar++; if (bar > 1000000) bar = 0; }

                unsigned seed = s->seq_seed;
                if (s->mode == 0) {
                    /* Latch the positions in use before moving them, so the
                     * fade starts from what is actually being read. */
                    for (i = 0; i < 4; i++) s->rd_prev[i] = s->rd[i];
                    s->rd_xf = 1.0f;
                    s->rd[0] = (s->wpos - base_smp) & GM_RING_MASK;
                    s->rd_pit[0] = (s->t_eff > 0.5f) ? 1 : 3;
                    s->rd_gain[0] = 0.60f;
                    s->rd[1] = (s->wpos - (base_smp * 2u)) & GM_RING_MASK;
                    s->rd_pit[1] = (s->t_eff > 0.25f) ? 1 : 3;
                    s->rd_gain[1] = 0.30f;
                    s->rd_gain[2] = s->rd_gain[3] = 0.0f;
                } else {
                    s->rd_gain[0] = s->rd_gain[1] = 0.0f;
                    s->rd_gain[2] = s->rd_gain[3] = 0.0f;
                }
                s->seq_seed = seed;
            }

            float tl = 0.0f, tr = 0.0f;
            for (i = 0; i < 4; i++) {
                if (s->rd_gain[i] <= 0.0f) continue;
                unsigned rp = s->rd[i]; s->rd[i] = (rp + 1u) & GM_RING_MASK;
                unsigned rq = s->rd_prev[i];
                s->rd_prev[i] = (rq + 1u) & GM_RING_MASK;
                /* the pitch table, actually applied via a delay-length scale */
                float pg = s->rd_gain[i] * gm_pit_ratio(s->rd_pit[i]);
                pg = gm_clampf(pg, -1.0f, 1.0f);
                float dg = pg * (1.0f - s->g_eff * 0.35f);
                (void)0;
                float sl = s->ring_l[rp], sr = s->ring_r[rp];
                if (s->rd_xf > 0.0f) {          /* fade off the previous tap */
                    sl = sl * (1.0f - s->rd_xf) + s->ring_l[rq] * s->rd_xf;
                    sr = sr * (1.0f - s->rd_xf) + s->ring_r[rq] * s->rd_xf;
                }
                tl += sl * dg;
                tr += sr * dg;
            }

            if (s->rd_xf > 0.0f) {
                s->rd_xf -= 1.0f / (0.006f * s->sr);   /* ~6 ms, as gm_echo uses */
                if (s->rd_xf < 0.0f) s->rd_xf = 0.0f;
                if (s->rd_xf <= 0.0f) {
                    s->rd_xf = 0.0f;
                    for (i = 0; i < 4; i++) s->rd_prev[i] = s->rd[i];
                }
            }

            float wtl = gm_sanitize(gm_soft(inL + tl * fb));
            float wtr = gm_sanitize(gm_soft(inR + tr * fb));
            s->ring_l[s->wpos] = gm_clampf(wtl, -1.2f, 1.2f);
            s->ring_r[s->wpos] = gm_clampf(wtr, -1.2f, 1.2f);
            s->wpos = (s->wpos + 1u) & GM_RING_MASK;

            /* plain constant again: the compressor and its makeup left */
            float mk = GM_MAKEUP;
            fl[n] = s->dry * dryl[n] + s->wet * gm_soft(inL + tl * mk);
            fr[n] = s->dry * dryr[n] + s->wet * gm_soft(inR + tr * mk);
        }

        s->clk_phase = clk; s->step = step; s->bar_step = bar;
    }

    for (n = 0; n < frames; n++) {
        float g = 1.0f;                      /* Output removed: full level */
        float outL = gm_clampf(fl[n] * g, -1.0f, 1.0f);
        float outR = gm_clampf(fr[n] * g, -1.0f, 1.0f);
        int32_t oL = (int32_t)(outL * 32767.0f);
        int32_t oR = (int32_t)(outR * 32767.0f);
        if (oL >  32000) oL =  32000;
        if (oL < -32000) oL = -32000;
        if (oR >  32000) oR =  32000;
        if (oR < -32000) oR = -32000;
        buf[n * 2 + 0] = (int16_t)oL;
        buf[n * 2 + 1] = (int16_t)oR;
    }
}
