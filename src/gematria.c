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
    float p_rev_twang;   /* SPRING only: depth into the dispersive chain */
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
    int   p_rev_mode;   /* 0 Room, 1 Plate, 2 Hall, 3 Spring */
    int   p_stereo;    /* 0 Mono, 1 Stereo, 2 Stereo Wide: the dual-filter mode */
    float p_cutoff, p_reso, p_sweep, p_link, p_dyn_sens;
    int   p_pitch_voice;
    float p_hiss;
    float p_swing, p_mix, p_output, p_s1_amt, p_s2_amt, p_s3_amt, p_s4_amt;
    int   p_s1_src, p_s1_dst, p_s2_src, p_s2_dst;
    int   p_s3_src, p_s3_dst, p_s4_src, p_s4_dst;   /* slots 3 and 4 */
    int   p_echo_div, p_pattern, p_tape, p_decoder, p_filt_type, p_order;
    /* p_tape is the INTERVAL (-12..+12 octaves and fifths). p_speed is the
     * PLATTER (Stop 33 45 78 rpm). They were one control; they are two axes
     * and neither implies the other. */
    int   p_speed;          /* 0 Stop, 1 33, 2 45, 3 78 -- the platter      */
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
    float add_sweep_eff;    /* sweep routed through Shape, folded into eff_cutoff */
    float add_output;

    int   decoder;                          /* 0..4 Clean..Lost */
    float g_eff, t_eff;                     /* grit/tone after Decoder */
    float fb, wet, dry;
    int   metre;

    /* the console strip's final trim, from the Output destination */
    float strip_output;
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
 * 45/33.333 = 1.35 and 78/33.333 = 2.34, so both sit above unity and a
 * platter change is a musical interval, never a smear. Stop is zero; the
 * caller gates it on the transport so the drag exists only while running. */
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
    /* The clocked sweep is a destination AND a control: Shape routes it and
     * depth sets how far the corner travels. Inert before -- the effect was
     * computed and never reached the corner. */
    s->eff_cutoff       = gm_clampf(s->p_cutoff + s->add_cutoff
                                    - s->add_sweep_eff * 0.25f, 0.0f, 1.0f);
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

    /* THE CONSOLE STRIP'S FINAL TRIM. Output was summed in the matrix and read
     * nowhere: the destination existed and moved nothing. It is a fader, so it
     * scales the level after the limiter. */
    s->strip_output = gm_clampf(1.0f + s->add_output, 0.0f, 2.0f)
                      * gm_clampf(0.5f + s->p_output, 0.0f, 1.0f) * 2.0f;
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
    s->p_rev_twang = 0.5f;      /* the spring's dispersion, half in */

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
    s->p_speed = 1;                         /* 33 rpm: the platter at its base */
    s->speed_slew = 1.0f;
    s->transport_run = 1;
    s->p_spread = 0.0f;                     /* no spread until Stereo and raised */
    s->p_echo_fb = 0.4f;  s->p_echo_tone = 0.5f; s->p_echo_level = 0.8f;
    s->p_reverb = 0.3f;   s->p_reverb_decay = 0.5f;
    s->p_rattle = 0.5f;
    s->p_predelay = 0.0f; s->p_rev_mode = 0; s->p_stereo = 1;      s->p_cutoff = 0.7f;   s->p_reso = 0.3f;
    s->p_sweep = 0.0f;    s->p_link = 0.0f;   s->p_dyn_sens = 0.0f;
    s->p_filt_type = 0;    s->p_pitch_voice = 0; s->p_hiss = 0.0f;
    s->echo_rd_l = 0.0;   s->echo_rd_r = 0.0;  s->hiss_state = 12345u;
    s->p_s1_src = 0; s->p_s1_dst = 0; s->p_s1_amt = 0.0f;
    s->p_s2_src = 0; s->p_s2_dst = 0; s->p_s2_amt = 0.0f;
    s->p_s3_src = 0; s->p_s3_dst = 0; s->p_s3_amt = 0.0f;
    s->p_s4_src = 0; s->p_s4_dst = 0; s->p_s4_amt = 0.0f;
    s->p_mix   = 0.50f;
    s->host_bpm = 120.0f;      /* replaced by the host's tempo on load */
    s->p_output = 0.5f;
    s->strip_output = 1.0f;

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
    else if (!strcmp(key, "rev_cross"))  s->p_rev_cross  = v;
    else if (!strcmp(key, "rattle"))     s->p_rattle     = v;
    else if (!strcmp(key, "rev_treble")) s->p_rev_treble = v;
    else if (!strcmp(key, "twang"))      s->p_rev_twang  = v;   /* SPRING only */
    else if (!strcmp(key, "predelay"))     s->p_predelay     = v;
    else if (!strcmp(key, "rev_mode"))     s->p_rev_mode     = (int)gm_clampf((float)v, 0.0f, 3.0f);
    else if (!strcmp(key, "hiss"))         s->p_hiss         = v;
    else if (!strcmp(key, "cutoff"))       s->p_cutoff       = v;
    else if (!strcmp(key, "reso"))         s->p_reso         = v;
    else if (!strcmp(key, "sweep_depth"))  s->p_sweep        = v;
    else if (!strcmp(key, "link"))         s->p_link         = v;
    else if (!strcmp(key, "dyn_sens"))     s->p_dyn_sens     = v;
    else if (!strcmp(key, "output"))       s->p_output       = v;
    else if (!strcmp(key, "s1_amt"))       s->p_s1_amt       = v;
    else if (!strcmp(key, "s2_amt"))       s->p_s2_amt       = v;
    else if (!strcmp(key, "s3_amt"))       s->p_s3_amt       = v;
    else if (!strcmp(key, "s4_amt"))       s->p_s4_amt       = v;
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
    } else if (!strcmp(key, "circuit")) {
    } else if (!strcmp(key, "sidechain")) {
    } else if (!strcmp(key, "speed")) {
        /* THE PLATTER. Four positions, not nine: the musical intervals moved
         * to tape, where they belong. */
        s->p_speed = (int)gm_clampf((float)v, 0.0f, 3.0f);
    } else if (!strcmp(key, "tape")) {
        /* THE INTERVAL: -12, -7, 0, +7, +12. */
        s->p_tape = (int)gm_clampf((float)v, 0.0f, 4.0f);
    } else if (!strcmp(key, "pitch_voice")) {
        s->p_pitch_voice = (int)gm_clampf((float)v, 0.0f, 5.0f);
    } else if (!strcmp(key, "filt_type")) {
        s->p_filt_type = (int)gm_clampf((float)v, 0.0f, 7.0f);
    } else if (!strcmp(key, "order")) {
        s->p_order = (int)gm_clampf((float)v, 0.0f, 1.0f);
    } else if (!strcmp(key, "pattern")) {
        s->p_pattern = (int)gm_clampf((float)v, 0.0f, 4.0f);
    } else if (!strcmp(key, "echo_type")) {
        s->p_echo_type = (int)gm_clampf((float)v, 0.0f, (float)(GM_ECHO_TYPES - 1));
    } else if (!strcmp(key, "rev_mode")) {
        s->p_rev_mode = (int)gm_clampf((float)v, 0.0f, (float)(GM_REV_TYPES - 1));
    } else if (!strcmp(key, "stereo")) {
        s->p_stereo = (int)gm_clampf((float)v, 0.0f, 2.0f);
    } else if (!strcmp(key, "metre_num")) {
        s->metre_num = (int)gm_clampf((float)v, 1.0f, 64.0f);
    } else if (!strcmp(key, "metre_den")) {
        s->metre_den = (int)gm_clampf((float)v, 1.0f, 64.0f);
    } else if (!strcmp(key, "shape")) {
        if (v < 0) v = 0;
        if (v > 2) v = 2;
        s->p_shape = v;
    } else if (!strcmp(key, "s1_src")) {
        s->p_s1_src = (v >= 0 && v < GM_SRC_COUNT) ? v : GM_SRC_NONE;
    } else if (!strcmp(key, "s1_dst")) {
        s->p_s1_dst = (v >= 0 && v < GM_DST_COUNT) ? v : GM_DST_NONE;
    } else if (!strcmp(key, "s2_src")) {
        if (v < 0) v = 0;
        if (v > GM_SRC_COUNT - 1) v = GM_SRC_COUNT - 1;
        s->p_s2_src = v;
    } else if (!strcmp(key, "s2_dst")) {
        s->p_s2_dst = (v >= 0 && v < GM_DST_COUNT) ? v : GM_DST_NONE;
    } else if (!strcmp(key, "s3_src")) {
        s->p_s3_src = (int)gm_clampf((float)v, 0.0f, (float)(GM_SRC_COUNT - 1));
    } else if (!strcmp(key, "s3_dst")) {
        s->p_s3_dst = (v >= 0 && v < GM_DST_COUNT) ? v : GM_DST_NONE;
    } else if (!strcmp(key, "s3_amt")) {
        s->p_s3_amt = v;
    } else if (!strcmp(key, "s4_src")) {
        s->p_s4_src = (int)gm_clampf((float)v, 0.0f, (float)(GM_SRC_COUNT - 1));
    } else if (!strcmp(key, "s4_dst")) {
        s->p_s4_dst = (v >= 0 && v < GM_DST_COUNT) ? v : GM_DST_NONE;
    } else if (!strcmp(key, "s4_amt")) {
        s->p_s4_amt = v;
    } else {
        return;
    }
    gm_recompute(s);
}
