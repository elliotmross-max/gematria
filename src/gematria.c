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
 *
 * TWO SPEED AXES, NOT ONE:
 *   speed  = the PLATTER. Stop, 33, 45, 78 -- turntable rpm, ratios against
 *            the 33 1/3 base (45 = 1.35, 78 = 2.34).
 *   tape   = the INTERVAL. -12, -7, 0, +7, +12 -- octaves and fifths, carried
 *            as exact ratios in gm_pit_ratio().
 * A platter speed and a musical interval were sharing one control; they are
 * different questions and now have different knobs.
 */

#include "gematria.h"
#include "gematria_reverb.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GM_TWO_PI 6.28318530718f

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
#define GM_MAX_METRE 64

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
    unsigned rd_prev[4];
    float    rd_xf;
    float    rd_gain[4];
    int      rd_pit[4];

    float clk_phase;
    int   step, bar_step;
    unsigned seq_seed;

    float gl_ic1_l, gl_ic2_l, gl_ic1_r, gl_ic2_r;
    float bp_ic1_l, bp_ic2_l, bp_ic1_r, bp_ic2_r;
    float s2_ic1_l, s2_ic2_l, s2_ic1_r, s2_ic2_r;
    float hy_ic1_l, hy_ic2_l, hy_ic1_r, hy_ic2_r;
    float gr_ic1_l, gr_ic2_l, gr_ic1_r, gr_ic2_r;

    float *echo_l, *echo_r;
    unsigned echo_len, echo_w;
    float echo_fb, echo_mix, echo_damp_l, echo_damp_r;
    unsigned echo_step, echo_idx;
    double   echo_off_cur, echo_off_prev;
    unsigned echo_off2_cur;
    double   echo_rd_l, echo_rd_r;
    float    tap2_gain;
    uint32_t hiss_state;
    float    echo_xf;

    gm_rev_t *rev;
    float p_rev_bass, p_rev_cross, p_rev_treble;
    float p_rev_twang;   /* SPRING only: depth into the dispersion */
    float rv_wet_prev;
    float rv_burst;
    float rv_burst_amt;
    float p_rattle;
    unsigned rv_brs_seed;
    float rv_thud_ph;
    float rv_ring_ph;
    float rv_body_ph;
    float rv_hp;
    float rv_clang_lp;
    float rv_clang_hp;

    float k_phL, k_phR, k_lfL, k_lfR;
    float h_y1l, h_y2l, h_y1r, h_y2r;

    int   mode;
    int   metre_num;
    int   metre_den;
    float p_echo_fb, p_echo_tone, p_echo_level;
    float p_reverb, p_reverb_decay, p_predelay;
    int   p_rev_mode;   /* 0 Room, 1 Plate, 2 Hall, 3 Spring */
    int   p_stereo;
    float p_cutoff, p_reso, p_sweep, p_link, p_dyn_sens;
    int   p_pitch_voice;
    float p_hiss;
    float p_swing, p_mix, p_output, p_s1_amt, p_s2_amt, p_s3_amt, p_s4_amt;
    int   p_s1_src, p_s1_dst, p_s2_src, p_s2_dst;
    int   p_s3_src, p_s3_dst, p_s4_src, p_s4_dst;
    int   p_echo_div, p_pattern, p_decoder, p_filt_type, p_order;
    /* THE TWO AXES. p_tape is the interval (-12..+12), p_speed is the platter
     * (Stop 33 45 78). Neither one implies the other now. */
    int   p_tape;        /* 0 -12, 1 -7, 2 unity, 3 +7, 4 +12 */
    int   p_speed;       /* 0 Stop, 1 33, 2 45, 3 78          */
    float p_spread;
    int   p_echo_type;
    float eff_echo_fb, eff_echo_tone, eff_echo_level;
    float eff_reverb, eff_reverb_decay, eff_cutoff, eff_reso, eff_mix, eff_swing;

    float host_bpm;
    int   p_shape;

    float gr_last;

    float clk_a, clk_b, sh_val, sh_slewed, env_val;
    float clk_a_ph, clk_b_ph;
    float clk_a_step, clk_b_step;
    unsigned sh_seed;
    float add_echo_fb, add_echo_tone, add_echo_level, add_swing;
    float add_echo_time, add_clock, add_speed;
    float speed_slew;
    int   transport_run;
    float add_reverb, add_rv_decay, add_cutoff, add_reso, add_mix;
    float add_sweep;
    float add_sweep_eff;   /* sweep routed through Shape */
    float add_output;

    int   decoder;
    float g_eff, t_eff;
    float fb, wet, dry;
    int   metre;

    /* the console strip's gain state, applied in order at the tail */
    float strip_makeup;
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
        case 0:  return 0.5f;        /* -12 */
        case 1:  return 0.667420f;   /* -7  */
        case 2:  return 1.498307f;   /* +7  */
        case 3:  return 2.0f;        /* +12 */
        default: return 1.0f;        /* Off: unity, reaches nothing */
    }
}

/* THE PLATTER. Turntable rpm as a ratio, referenced to the 33 1/3 base.
 * 45/33.333 = 1.35, 78/33.333 = 2.34. Stop is zero and gated on the
 * transport, so the drag only exists while the machine is running. */
static inline float gm_platter_ratio(int idx)
{
    switch (idx) {
        case 0:  return 0.0f;      /* Stop   */
        case 1:  return 1.0f;      /* 33     */
        case 2:  return 1.35f;     /* 45     */
        case 3:  return 2.34f;     /* 78     */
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
    s->eff_cutoff       = gm_clampf(s->p_cutoff + s->add_cutoff
                                    - s->add_sweep_eff * 0.25f, 0.0f, 1.0f);
    s->eff_reso         = gm_clampf(s->p_reso         + s->add_reso,       0.0f, 1.0f);
    s->eff_mix          = gm_clampf(s->p_mix          + s->add_mix,        0.0f, 1.0f);
    s->eff_swing        = gm_clampf(s->p_swing + s->add_swing, 0.0f, 1.0f);

    m = s->eff_mix;
    s->wet = m;
    s->dry = 1.0f - s->wet;

    s->decoder = s->p_decoder;
    s->g_eff = gm_clampf(0.12f * (float)s->decoder, 0.0f, 1.0f);
    s->t_eff = gm_clampf(1.0f - 0.10f * (float)s->decoder, 0.0f, 1.0f);

    /* OUTPUT AS A FINAL TRIM. add_output was summed in the matrix and read
     * nowhere: the destination existed and did nothing. It scales the level
     * here, after the limiter, as a fader does. */
    s->strip_makeup = gm_clampf(1.0f + s->add_output * 0.5f, 0.25f, 4.0f);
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

    s->echo_len = 131072u;
    s->echo_l = (float *)calloc(s->echo_len, sizeof(float));
    s->echo_r = (float *)calloc(s->echo_len, sizeof(float));

    s->rev = gm_rev_create(s->sr);
    if (!s->rev) {
        free(s->ring_l); free(s->ring_r); free(s);
        return NULL;
    }
    s->p_rev_bass = 0.5f; s->p_rev_cross = 0.5f; s->p_rev_treble = 0.5f;
    s->p_rev_twang = 0.5f;

    if (!s->echo_l || !s->echo_r) {
        free(s->echo_l); free(s->echo_r);
        free(s->ring_l); free(s->ring_r); free(s);
        return NULL;
    }

    for (i = 0; i < 4; i++) { s->rd_pit[i] = 1; }
    s->seq_seed = 0x9E3779B9u;

    s->metre_num = 7;
    s->metre_den = 8;
    s->decoder = 1;
    s->p_mix = 0.5f;
    s->p_echo_div = 1; s->p_echo_type = 0; s->p_pattern = 0; s->p_decoder = 0;
    s->p_tape  = 2;                 /* unity interval */
    s->p_speed = 1;                 /* 33 rpm          */
    s->speed_slew = 1.0f;
    s->transport_run = 1;
    s->p_spread = 0.0f;
    s->p_echo_fb = 0.4f;  s->p_echo_tone = 0.5f; s->p_echo_level = 0.8f;
    s->p_reverb = 0.3f;   s->p_reverb_decay = 0.5f;
    s->p_rattle = 0.5f;
    s->p_predelay = 0.0f; s->p_rev_mode = 0; s->p_stereo = 1;
    s->p_cutoff = 0.7f;   s->p_reso = 0.3f;
    s->p_sweep = 0.0f;    s->p_link = 0.0f;   s->p_dyn_sens = 0.0f;
    s->p_filt_type = 0;   s->p_pitch_voice = 0; s->p_hiss = 0.0f;
    s->echo_rd_l = 0.0;   s->echo_rd_r = 0.0;  s->hiss_state = 12345u;
    s->p_s1_src = 0; s->p_s1_dst = 0; s->p_s1_amt = 0.0f;
    s->p_s2_src = 0; s->p_s2_dst = 0; s->p_s2_amt = 0.0f;
    s->p_s3_src = 0; s->p_s3_dst = 0; s->p_s3_amt = 0.0f;
    s->p_s4_src = 0; s->p_s4_dst = 0; s->p_s4_amt = 0.0f;
    s->p_mix   = 0.50f;
    s->host_bpm = 120.0f;
    s->p_output = 0.5f;
    s->strip_makeup = 1.0f;

    gm_recompute(s);
    return s;
}

void gematria_destroy(gematria_state_t *s)
{
    if (!s) return;
    gm_rev_destroy(s->rev);
    free(s->echo_l); free(s->echo_r);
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
    s->bp_ic1_l = s->bp_ic2_l = s->bp_ic1_r = s->bp_ic2_r = 0.0f;
    s->s2_ic1_l = s->s2_ic2_l = s->s2_ic1_r = s->s2_ic2_r = 0.0f;
    s->hy_ic1_l = s->hy_ic2_l = s->hy_ic1_r = s->hy_ic2_r = 0.0f;
    s->gr_ic1_l = s->gr_ic2_l = s->gr_ic1_r = s->gr_ic2_r = 0.0f;
    gm_recompute(s);
}

/* ---- parameters --------------------------------------------------------- */

void gematria_set_float(gematria_state_t *s, const char *key, float v)
{
    if (!s || !key) return;
    if (!(v == v)) return;
    /* The four matrix depths are BIPOLAR. A blanket 0..1 clamp flattened
     * every negative depth, so a lock recorded, read back the clamped value,
     * and changed nothing. */
    int bipolar = !strcmp(key, "s1_amt") || !strcmp(key, "s2_amt") ||
                  !strcmp(key, "s3_amt") || !strcmp(key, "s4_amt");
    v = bipolar ? gm_clampf(v, -1.0f, 1.0f) : gm_clampf(v, 0.0f, 1.0f);

    if      (!strcmp(key, "mix"))            s->p_mix   = v;
    else if (!strcmp(key, "echo_fb"))        s->p_echo_fb      = v;
    else if (!strcmp(key, "echo_tone"))      s->p_echo_tone    = v;
    else if (!strcmp(key, "echo_level"))     s->p_echo_level   = v;
    else if (!strcmp(key, "reverb"))         s->p_reverb       = v;
    else if (!strcmp(key, "reverb_decay") || !strcmp(key, "rev_mid")) s->p_reverb_decay = v;
    else if (!strcmp(key, "rev_bass"))       s->p_rev_bass   = v;
    else if (!strcmp(key, "rev_cross"))      s->p_rev_cross  = v;
    else if (!strcmp(key, "rev_treble"))     s->p_rev_treble = v;
    else if (!strcmp(key, "twang"))          s->p_rev_twang  = v;   /* SPRING */
    else if (!strcmp(key, "rattle"))         s->p_rattle     = v;
    else if (!strcmp(key, "predelay"))       s->p_predelay     = v;
    else if (!strcmp(key, "hiss"))           s->p_hiss         = v;
    else if (!strcmp(key, "cutoff"))         s->p_cutoff       = v;
    else if (!strcmp(key, "reso"))           s->p_reso         = v;
    else if (!strcmp(key, "sweep_depth"))    s->p_sweep        = v;
    else if (!strcmp(key, "link"))           s->p_link         = v;
    else if (!strcmp(key, "dyn_sens"))       s->p_dyn_sens     = v;
    else if (!strcmp(key, "output"))         s->p_output       = v;
    else if (!strcmp(key, "s1_amt"))         s->p_s1_amt       = v;
    else if (!strcmp(key, "s2_amt"))         s->p_s2_amt       = v;
    else if (!strcmp(key, "s3_amt"))         s->p_s3_amt       = v;
    else if (!strcmp(key, "s4_amt"))         s->p_s4_amt       = v;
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
        /* not yet a slot of its own; accepted so the key is not rejected */
    } else if (!strcmp(key, "sidechain")) {
    } else if (!strcmp(key, "speed")) {
        /* THE PLATTER: Stop, 33, 45, 78. Four positions, not nine -- the
         * intervals moved to tape. */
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
        s->p_s2_src = (v >= 0 && v < GM_SRC_COUNT) ? v : GM_SRC_NONE;
    } else if (!strcmp(key, "s2_dst")) {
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

/* The getter lives in the host shim; the engine exposes the effective values
 * it computed. Nothing here decides how a name maps to an index -- that is
 * schwang_gematria.c's table, which must match module.json. */
float gematria_get_effective(const gematria_state_t *s, int which)
{
    if (!s) return 0.0f;
    switch (which) {
    case 0: return s->eff_cutoff;
    case 1: return s->eff_reso;
    case 2: return s->eff_echo_fb;
    case 3: return s->eff_reverb;
    case 4: return s->eff_mix;
    default: return 0.0f;
    }
}

/* The platter, for the echo: interval ratio times platter ratio. */
float gematria_transport_ratio(const gematria_state_t *s)
{
    if (!s) return 1.0f;
    return gm_pit_ratio(s->p_tape) * gm_platter_ratio(s->p_speed);
}
