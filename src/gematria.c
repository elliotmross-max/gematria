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

/* Steps per bar for the five metres: 4/4, 5/8, 7/8, 9/8, 11/8. The authorised
 * transposition positions live in gm_pit_ratio() as ratios, which is what the
 * DSP actually reads -- there is no semitone table to drift out of step. */
/* Metre is two adjustable numbers, not a fixed list: numerator over
 * denominator, any figure up to /64. The cycle counts eighth-notes, so it
 * is compared against the host clock -- 7/8 against a 4/4 project walks
 * across the bar and realigns every second bar. */
#define GM_MAX_METRE 64

/* Klang constants (from the ported source). */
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


/* ---- modulation matrix, in the DS800's shape ---------------------------
 * Six slots, each a source, a destination and a depth. Any source reaches any
 * destination. The destination compare happens on an integer before any
 * floating-point work, so a slot that does not apply costs one comparison.
 * ---------------------------------------------------------------------- */

#define GM_MOD_SLOTS 6

enum { GM_SRC_NONE = 0, GM_SRC_CLKA, GM_SRC_CLKB, GM_SRC_SH, GM_SRC_ENV,
       GM_SRC_COUNT };
enum { GM_DST_NONE = 0, GM_DST_DEPTH, GM_DST_RATE, GM_DST_TONE, GM_DST_RESO,
       GM_DST_GRIT, GM_DST_MIX, GM_DST_DYNAMICS, GM_DST_MAKEUP, GM_DST_OUTPUT,
       GM_DST_REVERB, GM_DST_ECHO, GM_DST_COUNT };

typedef struct { int src; int dst; float depth; } gm_slot_t;

struct gematria_state_t {
    float sr, sr_inv;

    float *ring_l;
    float *ring_r;
    unsigned wpos;

    unsigned rd[4];
    float    rd_gain[4];
    int      rd_pit[4];

    float clk_phase;
    int   step, bar_step;
    unsigned seq_seed;

    float gl_ic1_l, gl_ic2_l, gl_ic1_r, gl_ic2_r;

    float bp_ic1_l[3], bp_ic2_l[3];
    float bp_ic1_r[3], bp_ic2_r[3];
    float bp_rot[3];

    /* Echo: a real feedback line, clocked. */
    float *echo_l, *echo_r;
    unsigned echo_len, echo_w;
    float echo_fb, echo_mix, echo_damp_l, echo_damp_r;
    unsigned echo_step, echo_idx;

    /* Reverb: six damped combs into three allpass diffusers. */
    float *comb_l[6], *comb_r[6];
    unsigned comb_len[6], comb_i[6];
    float comb_lp_l[6], comb_lp_r[6];
    float *ap_l[3], *ap_r[3];
    unsigned ap_len[3], ap_i[3];
    float rv_fb, rv_damp, rv_mix;

    /* Sync: one LFO and one stepped source, on the clock. */
    float sync_phase;
    float sync_val, sync_last;
    unsigned sync_div;

    float k_phL, k_phR, k_lfL, k_lfR;      /* Klang */
    float h_y1l, h_y2l, h_y1r, h_y2r;      /* Howl  */

    int   mode;                             /* 0..4 */
    int   metre_num;                        /* beats per cycle, 1..64 */
    int   metre_den;                        /* beat unit, 1..64 */
    float p_depth, p_rate, p_tone, p_grit, p_mix;
    float host_bpm;      /* set from the host, not a knob */
    float tape;          /* tape speed: 0.5x .. 2x, octaves only */
    int   pattern;       /* 0 Fwd 1 Rev 2 Pend 3 Step 4 Stutr */
    float p_reso;        /* filter resonance          */
    float p_output;      /* output level              */
    float p_sync;        /* sync depth                */
    float p_level;       /* input drive               */
    int   p_shape;       /* 0 sine 1 triangle 2 square */
    int   p_fmode;       /* 0 Static 1 Swept 2 Dynamic */

    /* Compressor: Clean's two-stage model. Stage one sweeps
     * compress -> limit -> sag; stage two is a fixed limiter behind it. */
    float c_env, c_gr, c_det;
    float p_sens, p_dynamics, p_makeup, p_basscut;
    int   p_envmode;      /* 0 Analog 1 Adaptive 2 Combo */
    int   p_comp_on;      /* off by default */
    int   p_topology;     /* 0 Clean 1 Tube 2 FET 3 VCA 4 Optical 5 Diode */
    gm_slot_t slot[GM_MOD_SLOTS];
    float clk_a, clk_b, sh_val, sh_slewed, env_val;
    float clk_a_ph, clk_b_ph;
    unsigned sh_seed;
    float add_depth, add_rate, add_tone, add_reso, add_grit, add_mix;
    float add_dyn, add_makeup, add_out, add_reverb, add_echo;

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

static inline unsigned gm_rand(unsigned *s)
{
    unsigned x = *s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    *s = x; return x;
}
static inline float gm_randf(unsigned *s)
{ return (float)(gm_rand(s) >> 8) * (1.0f / 16777216.0f); }

/* THE ONLY PITCH AUTHORITY. Index 0..3: -12, +12, -7, +7. */
static inline float gm_pit_ratio(int idx)
{
    switch (idx) {
        case 0:  return 0.5f;        /* -12 */
        case 1:  return 2.0f;        /* +12 */
        case 2:  return 0.667420f;   /* -7  */
        default: return 1.498307f;   /* +7  */
    }
}

static void gm_recompute(gematria_state_t *s)
{
    s->fb = GM_FB_MAX * (0.30f + s->p_depth * 0.70f);
    if (s->fb > GM_FB_MAX) s->fb = GM_FB_MAX;
    /* Mix with a taper: the useful range sits across the whole knob rather
     * than the top half, which is how a linear dry/wet reads. */
    float m = s->p_mix;
    s->wet = m * m * (3.0f - 2.0f * m);
    s->dry = 1.0f - s->wet;
    s->echo_mix = s->wet * (0.45f + s->p_grit * 0.55f);
    s->rv_mix   = s->wet * (0.35f + s->p_depth * 0.65f);
    {
        int steps = (s->metre_num * 8) / (s->metre_den > 0 ? s->metre_den : 8);
        if (steps < 1) steps = 1;
        if (steps > 512) steps = 512;
        s->metre = steps;
    }
    /* Decoder: how far the signal has travelled. Each step adds wear and
     * darkens the tone; Clean leaves the knobs exactly as set. */
    /* The matrix's contributions are added here, so every stage that reads
     * these values sees the modulated amount rather than the raw knob. */
    s->p_depth  = gm_clampf(s->p_depth + s->add_depth, 0.0f, 1.0f);
    s->p_rate   = gm_clampf(s->p_rate  + s->add_rate,  0.0f, 1.0f);
    s->p_tone   = gm_clampf(s->p_tone  + s->add_tone,  0.0f, 1.0f);
    s->p_reso   = gm_clampf(s->p_reso  + s->add_reso,  0.0f, 1.0f);
    s->p_grit   = gm_clampf(s->p_grit  + s->add_grit,  0.0f, 1.0f);
    s->p_mix    = gm_clampf(s->p_mix   + s->add_mix,   0.0f, 1.0f);

    s->g_eff = gm_clampf(s->p_grit + 0.12f * (float)s->decoder, 0.0f, 1.0f);
    s->t_eff = gm_clampf(s->p_tone - 0.10f * (float)s->decoder, 0.0f, 1.0f);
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
        static const unsigned comb_at_44k[6] = {1116,1188,1277,1356,1422,1491};
        static const unsigned ap_at_44k[3]   = {556,441,341};
        float scale = s->sr / 44100.0f;
        for (i = 0; i < 6; i++) {
            unsigned n = (unsigned)((float)comb_at_44k[i] * scale);
            if (n < 8u) n = 8u;
            s->comb_len[i] = n;
            s->comb_l[i] = (float *)calloc(n, sizeof(float));
            s->comb_r[i] = (float *)calloc(n, sizeof(float));
        }
        for (i = 0; i < 3; i++) {
            unsigned n = (unsigned)((float)ap_at_44k[i] * scale);
            if (n < 8u) n = 8u;
            s->ap_len[i] = n;
            s->ap_l[i] = (float *)calloc(n, sizeof(float));
            s->ap_r[i] = (float *)calloc(n, sizeof(float));
        }
    }

    if (!s->echo_l || !s->echo_r) {
        free(s->echo_l); free(s->echo_r);
        free(s->ring_l); free(s->ring_r); free(s);
        return NULL;
    }
    for (i = 0; i < 6; i++)
        if (!s->comb_l[i] || !s->comb_r[i]) { free(s); return NULL; }
    for (i = 0; i < 3; i++)
        if (!s->ap_l[i] || !s->ap_r[i]) { free(s); return NULL; }

    for (i = 0; i < 4; i++) { s->rd_pit[i] = 1; }
    for (i = 0; i < 3; i++) { s->bp_rot[i] = (float)i / 3.0f; }
    s->seq_seed = 0x9E3779B9u;

    s->mode = 0;
    s->metre_num = 7;    /* 7/8 by default */
    s->metre_den = 8;
    s->decoder = 1;
    s->p_depth = 0.55f;
    s->p_rate  = 0.10f;   /* 1.2 Hz mapped: (1.2-0.05)/(12-0.05) */
    s->p_tone  = 0.25f;
    s->p_grit  = 0.20f;
    s->p_reso  = 0.45f;
    s->p_shape = 0;
    s->p_fmode = 1;
    s->p_mix   = 0.50f;
    s->host_bpm = 120.0f;      /* replaced by the host's tempo on load */
    s->tape     = 0.5f;        /* centred = 1x */
    s->pattern  = 0;
    s->p_output = 0.70f;
    s->p_sync   = 0.35f;
    s->p_level  = 0.50f;

    gm_recompute(s);
    return s;
}

void gematria_destroy(gematria_state_t *s)
{
    if (!s) return;
    free(s->ring_l);
    free(s->ring_r);
    free(s);
}

void gematria_reset(gematria_state_t *s)
{
    int i;
    if (!s) return;
    if (s->ring_l) memset(s->ring_l, 0, GM_RING_LEN * sizeof(float));
    if (s->ring_r) memset(s->ring_r, 0, GM_RING_LEN * sizeof(float));
    s->wpos = 0; s->clk_phase = 0.0f; s->step = 0; s->bar_step = 0;
    s->gl_ic1_l = s->gl_ic2_l = s->gl_ic1_r = s->gl_ic2_r = 0.0f;
    s->k_phL = s->k_phR = s->k_lfL = s->k_lfR = 0.0f;
    s->echo_w = 0; s->sync_phase = 0.0f; s->sync_val = 0.0f;
    if (s->echo_l) memset(s->echo_l, 0, s->echo_len * sizeof(float));
    if (s->echo_r) memset(s->echo_r, 0, s->echo_len * sizeof(float));
    s->h_y1l = s->h_y2l = s->h_y1r = s->h_y2r = 0.0f;
    for (i = 0; i < 4; i++) { s->rd[i] = 0; s->rd_gain[i] = 0.0f; s->rd_pit[i] = 1; }
    for (i = 0; i < 3; i++) {
        s->bp_ic1_l[i] = s->bp_ic2_l[i] = 0.0f;
        s->bp_ic1_r[i] = s->bp_ic2_r[i] = 0.0f;
    }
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
    v = gm_clampf(v, 0.0f, 1.0f);

    if      (!strcmp(key, "depth")) s->p_depth = v;
    else if (!strcmp(key, "rate"))  s->p_rate  = v;
    else if (!strcmp(key, "tone"))  s->p_tone  = v;
    else if (!strcmp(key, "grit"))  s->p_grit  = v;
    else if (!strcmp(key, "mix"))   s->p_mix   = v;
    else if (!strcmp(key, "sens"))     s->p_sens     = v;
    else if (!strcmp(key, "dynamics")) s->p_dynamics = v;
    else if (!strcmp(key, "makeup"))   s->p_makeup   = v;
    else if (!strcmp(key, "basscut"))  s->p_basscut  = v;
    else if (!strncmp(key, "slot", 4) && strstr(key, "_amt")) {
        int i = key[4] - '1';
        if (i >= 0 && i < GM_MOD_SLOTS) s->slot[i].depth = v;
    }
    else return;

    gm_recompute(s);
}

void gematria_set_int(gematria_state_t *s, const char *key, int v)
{
    if (!s || !key) return;

    if (!strcmp(key, "mode")) {
        if (v < 0) v = 0;
        if (v > GM_NUM_SEL - 1) v = GM_NUM_SEL - 1;
        s->mode = v;
    } else if (!strcmp(key, "decoder")) {
        if (v < 0) v = 0;
        if (v > 4) v = 4;
        s->decoder = v;
    } else if (!strcmp(key, "shape")) {
        if (v < 0) v = 0;
        if (v > 2) v = 2;
        s->p_shape = v;
    } else if (!strcmp(key, "pattern")) {
        if (v < 0) v = 0;
        if (v > 4) v = 4;
        s->pattern = v;
    } else if (!strcmp(key, "fmode")) {
        if (v < 0) v = 0;
        if (v > 2) v = 2;
        s->p_fmode = v;
    } else if (!strncmp(key, "slot", 4) && strstr(key, "_src")) {
        int i = key[4] - '1';
        if (i >= 0 && i < GM_MOD_SLOTS) {
            if (v < 0) v = 0;
            if (v > GM_SRC_COUNT - 1) v = GM_SRC_COUNT - 1;
            s->slot[i].src = v;
        }
    } else if (!strncmp(key, "slot", 4) && strstr(key, "_dst")) {
        int i = key[4] - '1';
        if (i >= 0 && i < GM_MOD_SLOTS) {
            if (v < 0) v = 0;
            if (v > GM_DST_COUNT - 1) v = GM_DST_COUNT - 1;
            s->slot[i].dst = v;
        }
    } else if (!strncmp(key, "slot", 4) && strstr(key, "_src")) {
        int i = key[4] - '1';
        if (i >= 0 && i < GM_MOD_SLOTS) {
            if (v < 0) v = 0;
            if (v > GM_SRC_COUNT - 1) v = GM_SRC_COUNT - 1;
            s->slot[i].src = v;
        }
    } else if (!strncmp(key, "slot", 4) && strstr(key, "_dst")) {
        int i = key[4] - '1';
        if (i >= 0 && i < GM_MOD_SLOTS) {
            if (v < 0) v = 0;
            if (v > GM_DST_COUNT - 1) v = GM_DST_COUNT - 1;
            s->slot[i].dst = v;
        }
    } else if (!strcmp(key, "metre_num")) {
        if (v < 1) v = 1;
        if (v > GM_MAX_METRE) v = GM_MAX_METRE;
        s->metre_num = v;
    } else if (!strcmp(key, "metre_den")) {
        if (v < 1) v = 1;
        if (v > GM_MAX_METRE) v = GM_MAX_METRE;
        s->metre_den = v;
    } else if (!strcmp(key, "topology")) {
        if (v < 0) v = 0;
        if (v > 5) v = 5;
        s->p_topology = v;
    } else if (!strcmp(key, "envmode")) {
        if (v < 0) v = 0;
        if (v > 2) v = 2;
        s->p_envmode = v;
    } else {
        return;
    }
    gm_recompute(s);
}

int gematria_write_float(gematria_state_t *s, const char *key,
                         char *buf, int buf_len)
{
    if (!s || !key || !buf || buf_len <= 0) return -1;
    if      (!strcmp(key, "depth")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_depth);
    else if (!strcmp(key, "rate"))  return snprintf(buf, (size_t)buf_len, "%.4f", s->p_rate);
    else if (!strcmp(key, "tone"))  return snprintf(buf, (size_t)buf_len, "%.4f", s->p_tone);
    else if (!strcmp(key, "grit"))  return snprintf(buf, (size_t)buf_len, "%.4f", s->p_grit);
    else if (!strcmp(key, "mix"))   return snprintf(buf, (size_t)buf_len, "%.4f", s->p_mix);

    else if (!strcmp(key, "reso"))   return snprintf(buf, (size_t)buf_len, "%.4f", s->p_reso);
    else if (!strcmp(key, "output")) return snprintf(buf, (size_t)buf_len, "%.4f", s->p_output);
    else if (!strcmp(key, "sync"))   return snprintf(buf, (size_t)buf_len, "%.4f", s->p_sync);
    else if (!strcmp(key, "level"))  return snprintf(buf, (size_t)buf_len, "%.4f", s->p_level);
    else if (!strcmp(key, "tape"))   return snprintf(buf, (size_t)buf_len, "%.4f", s->tape);
    else if (!strncmp(key, "slot", 4) && strstr(key, "_amt")) {
        int i = key[4] - '1';
        if (i >= 0 && i < GM_MOD_SLOTS)
            return snprintf(buf, (size_t)buf_len, "%.4f", s->slot[i].depth);
    }
    else if (!strncmp(key, "slot", 4) && strstr(key, "_amt")) {
        int i = key[4] - '1';
        if (i >= 0 && i < GM_MOD_SLOTS)
            return snprintf(buf, (size_t)buf_len, "%.4f", s->slot[i].depth);
    }
    return -1;
}

int gematria_write_int(gematria_state_t *s, const char *key,
                       char *buf, int buf_len)
{
    if (!s || !key || !buf || buf_len <= 0) return -1;
    if      (!strcmp(key, "mode"))  return snprintf(buf, (size_t)buf_len, "%d", s->mode);
    else if (!strcmp(key, "metre_num")) return snprintf(buf, (size_t)buf_len, "%d", s->metre_num);
    else if (!strcmp(key, "metre_den")) return snprintf(buf, (size_t)buf_len, "%d", s->metre_den);
    else if (!strcmp(key, "topology"))  return snprintf(buf, (size_t)buf_len, "%d", s->p_topology);
    else if (!strcmp(key, "envmode"))   return snprintf(buf, (size_t)buf_len, "%d", s->p_envmode);
    else if (!strcmp(key, "decoder")) return snprintf(buf, (size_t)buf_len, "%d", s->decoder);
    else if (!strcmp(key, "shape"))   return snprintf(buf, (size_t)buf_len, "%d", s->p_shape);
    else if (!strcmp(key, "fmode"))   return snprintf(buf, (size_t)buf_len, "%d", s->p_fmode);
    else if (!strcmp(key, "pattern")) return snprintf(buf, (size_t)buf_len, "%d", s->pattern);
    else if (!strncmp(key, "slot", 4) && strstr(key, "_src")) {
        int i = key[4] - '1';
        if (i >= 0 && i < GM_MOD_SLOTS)
            return snprintf(buf, (size_t)buf_len, "%d", s->slot[i].src);
    }
    else if (!strncmp(key, "slot", 4) && strstr(key, "_dst")) {
        int i = key[4] - '1';
        if (i >= 0 && i < GM_MOD_SLOTS)
            return snprintf(buf, (size_t)buf_len, "%d", s->slot[i].dst);
    }
    else if (!strncmp(key, "slot", 4) && strstr(key, "_src")) {
        int i = key[4] - '1';
        if (i >= 0 && i < GM_MOD_SLOTS)
            return snprintf(buf, (size_t)buf_len, "%d", s->slot[i].src);
    }
    else if (!strncmp(key, "slot", 4) && strstr(key, "_dst")) {
        int i = key[4] - '1';
        if (i >= 0 && i < GM_MOD_SLOTS)
            return snprintf(buf, (size_t)buf_len, "%d", s->slot[i].dst);
    }
    return -1;
}


/* ---- echo: a real feedback line, clocked to Metre and Tempo -------------- */
static void gm_echo(gematria_state_t *s, float *l, float *r, int frames)
{
    int n;
    float wet = 0.30f + s->echo_mix * 0.70f;   /* audible at any Mix */
    if (wet <= 0.0001f) return;

    /* Delay time is musical: an eighth note at the HOST's tempo. Tape speed
     * steps in octaves and fifths only -- .5x, .667x (a fifth down), 1x,
     * 1.5x (a fifth up), 2x -- so a speed change is a musical interval, never
     * a smear. Same rule as the four sanctioned positions. */
    static const float tape_ratios[5] = { 0.5f, 0.666667f, 1.0f, 1.5f, 2.0f };
    int ti = (int)(s->tape * 4.999f);
    if (ti < 0) ti = 0; if (ti > 4) ti = 4;
    float speed = tape_ratios[ti];

    /* Division sets the echo time in note values against the HOST tempo.
     * This is the control a delay needs: the repeats land on the grid. */
    static const float div_beat[6] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f };
    int di = s->p_depth < 0.0f ? 0 : (int)(s->p_depth * 5.999f);
    if (di < 0) di = 0; if (di > 5) di = 5;
    float bpm = (s->host_bpm > 1.0f) ? s->host_bpm : 120.0f;
    float beat = 60.0f / bpm;
    float t = beat * div_beat[di] / speed;             /* seconds */
    unsigned d = (unsigned)(t * s->sr);
    if (d < 32u) d = 32u;
    if (d > s->echo_len - 2u) d = s->echo_len - 2u;

    float fb = 0.12f + s->g_eff * 0.72f;               /* always < 1 */
    if (fb > 0.86f) fb = 0.86f;
    float damp = 0.25f + s->t_eff * 0.70f;             /* per repeat loss */

    /* How the pattern walks the buffer. The step advances once per beat at
     * the host's tempo, so the sequence locks to the grid. */
    int pat = s->pattern;
    float beat_s = 60.0f / (s->host_bpm > 1.0f ? s->host_bpm : 120.0f);
    unsigned step_smp = (unsigned)(beat_s * s->sr * 0.5f);   /* eighth note */

    for (n = 0; n < frames; n++) {
        /* Walk the read offset according to the pattern, so the repeats are
         * sequenced rather than a plain echo. */
        s->echo_step += 1u;
        if (step_smp && s->echo_step >= step_smp) {
            s->echo_step = 0;
            s->echo_idx += 1;
            if (s->echo_idx >= s->metre) s->echo_idx = 0;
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
        unsigned rp = (s->echo_w - d - dstep) & (s->echo_len - 1u);
        float dl = s->echo_l[rp], dr = s->echo_r[rp];

        /* one-pole damping in the feedback path, so repeats darken */
        s->echo_damp_l += (dl - s->echo_damp_l) * (1.0f - damp);
        s->echo_damp_r += (dr - s->echo_damp_r) * (1.0f - damp);

        float wl = gm_soft(l[n] * s->p_level + s->echo_damp_l * fb);
        float wr = gm_soft(r[n] * s->p_level + s->echo_damp_r * fb);
        s->echo_l[s->echo_w] = gm_clampf(wl, -1.5f, 1.5f);
        s->echo_r[s->echo_w] = gm_clampf(wr, -1.5f, 1.5f);
        s->echo_w = (s->echo_w + 1u) & (s->echo_len - 1u);

        l[n] = l[n] * (1.0f - wet) + dl * wet;
        r[n] = r[n] * (1.0f - wet) + dr * wet;
    }
}

/* ---- reverb: six damped combs into three allpass diffusers --------------- */
static void gm_reverb(gematria_state_t *s, float *l, float *r, int frames)
{
    int n, i;
    float wet = s->rv_mix;
    if (wet <= 0.0001f) return;

    float fb = 0.55f + s->p_depth * 0.40f;             /* decay */
    if (fb > 0.94f) fb = 0.94f;
    float damp = 0.20f + s->t_eff * 0.65f;

    for (n = 0; n < frames; n++) {
        float inl = l[n], inr = r[n];
        float acc_l = 0.0f, acc_r = 0.0f;

        for (i = 0; i < 6; i++) {
            unsigned ci = s->comb_i[i];
            float yl = s->comb_l[i][ci], yr = s->comb_r[i][ci];

            s->comb_lp_l[i] += (yl - s->comb_lp_l[i]) * (1.0f - damp);
            s->comb_lp_r[i] += (yr - s->comb_lp_r[i]) * (1.0f - damp);

            s->comb_l[i][ci] = gm_sanitize(inl + s->comb_lp_l[i] * fb);
            s->comb_r[i][ci] = gm_sanitize(inr + s->comb_lp_r[i] * fb);

            s->comb_i[i] = (ci + 1u) % s->comb_len[i];
            acc_l += yl; acc_r += yr;
        }

        for (i = 0; i < 3; i++) {
            unsigned ai = s->ap_i[i];
            float bl = s->ap_l[i][ai], br = s->ap_r[i][ai];
            float outl = acc_l + bl * 0.5f;
            float outr = acc_r + br * 0.5f;
            s->ap_l[i][ai] = gm_sanitize(outl);
            s->ap_r[i][ai] = gm_sanitize(outr);
            s->ap_i[i] = (ai + 1u) % s->ap_len[i];
            acc_l = bl - outl * 0.5f;
            acc_r = br - outr * 0.5f;
        }

        l[n] = l[n] * (1.0f - wet) + gm_soft(acc_l * 0.55f) * wet;
        r[n] = r[n] * (1.0f - wet) + gm_soft(acc_r * 0.55f) * wet;
    }
}


/* ---- compressor: two stages, Clean's model ------------------------------
 * Stage one sweeps compress -> limit -> sag as Dynamics rises, blending
 * feedback (transparent) into feedforward (precise) in the upper half.
 * Stage two is a plain limiter that reads stage one and catches transients:
 * never dialled in, always there. No automatic makeup gain -- Makeup is set
 * by hand, so the stage cannot gain itself into clipping.
 */
static void gm_compress(gematria_state_t *s, float *l, float *r, int frames)
{
    int n;

    /* OFF by default: no gain reduction at all until Dynamics is raised. */
    if (s->p_dynamics <= 0.0001f) return;

    float dyn = s->p_dynamics;
    float thr = 0.50f - dyn * 0.44f;          /* threshold falls as it rises */
    if (thr < 0.04f) thr = 0.04f;
    float ratio = 1.0f + dyn * dyn * 19.0f;   /* 1:1 .. 20:1 */
    float sag = (dyn > 0.80f) ? (dyn - 0.80f) * 5.0f : 0.0f;
    float ff  = (dyn > 0.50f) ? (dyn - 0.50f) * 2.0f : 0.0f;

    /* Envelope: 0 Analog tracks the knobs, 1 Adaptive loosens with level,
     * 2 Combo is analog attack with adaptive release. */
    /* Topology: the circuit family sets the envelope, the knee and how much
     * colour the gain stage adds. Clean is transparent; Tube is soft-kneed
     * and slow; FET is fast and gritty; VCA is obedient; Optical releases
     * non-linearly; Diode has a hard edge. */
    float atk = 0.010f, rel = 0.120f, knee = 0.0f, colour = 0.0f;
    switch (s->p_topology) {
        case 1: atk = 0.030f; rel = 0.400f; knee = 0.45f; colour = 0.35f; break; /* Tube */
        case 2: atk = 0.0004f; rel = 0.060f; knee = 0.05f; colour = 0.55f; break; /* FET  */
        case 3: atk = 0.003f; rel = 0.120f; knee = 0.0f;  colour = 0.10f; break; /* VCA  */
        case 4: atk = 0.012f; rel = 0.250f; knee = 0.30f; colour = 0.08f; break; /* Opto */
        case 5: atk = 0.002f; rel = 0.080f; knee = 0.0f;  colour = 0.45f; break; /* Diode*/
        default: atk = 0.010f; rel = 0.120f; knee = 0.0f; colour = 0.0f;  break; /* Clean*/
    }
    if (s->p_envmode == 1) { atk *= 3.0f; rel *= 2.5f; }
    if (s->p_envmode == 2) { rel *= 2.5f; }
    float a_c = 1.0f - expf(-1.0f / (atk * s->sr));
    float r_c = 1.0f - expf(-1.0f / (rel * s->sr));

    float env = s->c_env, det = s->c_det;

    for (n = 0; n < frames; n++) {
        float dl = fabsf(l[n]), dr = fabsf(r[n]);
        float d = (dl > dr) ? dl : dr;

        /* Detector bass rejection: a one-pole on the CONTROL signal only, so
         * a kick cannot clamp the whole effect. The audio is untouched. */
        det += (d - det) * (1.0f - s->p_basscut * 0.90f);
        if (!(det == det)) det = 0.0f;

        env += (det - env) * (det > env ? a_c : r_c);
        env = gm_sanitize(env);

        float thr_k = thr * (1.0f + knee * 0.6f);
        float gr = 1.0f;
        if (env > thr_k) {
            float over = env / thr_k;
            float fb_g = 1.0f / powf(over, 1.0f - 1.0f / ratio);
            float ff_g = thr_k / (thr_k + (env - thr_k) / ratio);
            gr = fb_g * (1.0f - ff) + ff_g * ff;
        }
        if (sag > 0.0f) gr *= (1.0f - sag * 0.35f);
        if (gr > 1.0f) gr = 1.0f;

        float mk = 0.6f + s->p_makeup * 1.9f;   /* yours to set */
        float cg = 1.0f + colour * 1.5f;
        l[n] = gm_soft(l[n] * gr * mk * (1.0f + (cg - 1.0f) * fabsf(l[n])));
        r[n] = gm_soft(r[n] * gr * mk * (1.0f + (cg - 1.0f) * fabsf(r[n])));
    }

    s->c_env = env;
    s->c_det = det;
    s->c_gr  = 1.0f - env;
}

/* ---- stage two: a fixed limiter behind stage one ------------------------ */
static void gm_limit(gematria_state_t *s, float *l, float *r, int frames)
{
    int n;
    (void)s;
    for (n = 0; n < frames; n++) {
        if (l[n] >  0.95f) l[n] =  0.95f;
        if (l[n] < -0.95f) l[n] = -0.95f;
        if (r[n] >  0.95f) r[n] =  0.95f;
        if (r[n] < -0.95f) r[n] = -0.95f;
    }
}

/* ---- selections 3 and 4: Klang and Howl (lifted from the ported sources) -- */

static void gm_klang(gematria_state_t *s, float *l, float *r, int frames)
{
    int n;
    float freq = KL_FREQ_MIN * powf(KL_FREQ_MAX / KL_FREQ_MIN, s->p_depth);
    float base_inc = freq * s->sr_inv * GM_TWO_PI;
    float lfo_inc = s->p_rate * s->p_rate * KL_LFO_MAX * s->sr_inv * GM_TWO_PI;
    float depth = s->p_rate * KL_DEPTH_MAX;
    float spread = KL_SPREAD + s->t_eff * 0.02f;
    /* Grit: asymmetric folding of the sidebands. Tone: how much carrier
     * leaks into the output, so the ring mod can be tamed or made extreme. */
    float fold = 1.0f + s->g_eff * 3.0f;
    float balance = 0.25f + s->t_eff * 0.75f;
    float wet = s->wet, dry = s->dry;
    float phL = s->k_phL, phR = s->k_phR, lfL = s->k_lfL, lfR = s->k_lfR;

    for (n = 0; n < frames; n++) {
        float inL = l[n], inR = r[n];
        float cL = sinf(phL), cR = sinf(phR);

        float ringL = gm_soft(inL * cL * fold) * 0.5f;
        float ringR = gm_soft(inR * cR * fold) * 0.5f;
        l[n] = gm_soft(dry * inL + wet * (balance * ringL + (1.0f - balance) * inL * 0.5f));
        r[n] = gm_soft(dry * inR + wet * (balance * ringR + (1.0f - balance) * inR * 0.5f));

        phL += base_inc * (1.0f + depth * sinf(lfL));
        if (phL > GM_TWO_PI) phL -= GM_TWO_PI;
        phR += base_inc * spread * (1.0f + depth * sinf(lfR));
        if (phR > GM_TWO_PI) phR -= GM_TWO_PI;

        lfL += lfo_inc;
        if (lfL > GM_TWO_PI) lfL -= GM_TWO_PI;
        lfR += lfo_inc * KL_LFO_SKEW;
        if (lfR > GM_TWO_PI) lfR -= GM_TWO_PI;
    }

    s->k_phL = phL; s->k_phR = phR; s->k_lfL = lfL; s->k_lfR = lfR;
}

static void gm_howl(gematria_state_t *s, float *l, float *r, int frames)
{
    int n;
    float fc = HW_FC_MIN * powf(HW_FC_MAX / HW_FC_MIN, s->p_depth);
    float oma = gm_clampf(s->p_rate, 0.0f, 1.0f);
    /* Ring for up to ~1.5 s, never a runaway. The pedal's 3e-5 gap is a
     * near-unity pole = constant screech; 0.998 is the cap we hold to. */
    float gap = 0.0040f + 0.0140f * oma * oma;
    float rad = 1.0f - gap;
    if (rad > 0.9985f) rad = 0.9985f;
    if (rad < 0.9000f) rad = 0.9000f;

    float wl = GM_TWO_PI * fc * s->sr_inv;
    float wr = wl * HW_DETUNE;
    float a1l = 2.0f * rad * cosf(wl), a2 = -(rad * rad);
    float a1r = 2.0f * rad * cosf(wr);
    float drive = HW_DRIVE * (1.0f + s->g_eff * 1.5f);
    float wet = s->wet, dry = s->dry;
    float y1l = s->h_y1l, y2l = s->h_y2l, y1r = s->h_y1r, y2r = s->h_y2r;

    for (n = 0; n < frames; n++) {
        float inL = l[n], inR = r[n];
        float vL = inL * HW_GIN + a1l * y1l + a2 * y2l;
        float vR = inR * HW_GIN + a1r * y1r + a2 * y2r;
        y2l = y1l; y1l = gm_sanitize(vL);
        y2r = y1r; y1r = gm_sanitize(vR);

        l[n] = gm_soft(dry * inL + wet * gm_soft(vL * drive) * HW_WET_TRIM);
        r[n] = gm_soft(dry * inR + wet * gm_soft(vR * drive) * HW_WET_TRIM);
    }

    s->h_y1l = y1l; s->h_y2l = y2l; s->h_y1r = y1r; s->h_y2r = y2r;
}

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
static void gm_mod_run(gematria_state_t *s, float in_level, int frames)
{
    float bpm = (s->host_bpm > 1.0f) ? s->host_bpm : 120.0f;
    float beat = 60.0f / bpm;

    /* A is the fast clock, B the slow one; both derive from the host tempo
     * and the selected metre, so they stay locked to the grid. */
    float a_hz = 1.0f / (beat * ((float)s->metre * 0.5f));
    float b_hz = a_hz / (2.0f + s->p_sync * 6.0f);
    float af = 1.0f - expf(-a_hz * (float)frames * s->sr_inv);
    float bf = 1.0f - expf(-b_hz * (float)frames * s->sr_inv);

    s->clk_a_ph += af;
    if (s->clk_a_ph >= 1.0f) s->clk_a_ph -= 1.0f;
    s->clk_b_ph += bf;
    if (s->clk_b_ph >= 1.0f) {
        s->clk_b_ph -= 1.0f;
        s->sh_seed = s->sh_seed * 1664525u + 1013904223u;
        s->sh_val = ((float)((s->sh_seed >> 8) & 0xFFFFu) / 65536.0f) * 2.0f - 1.0f;
    }

    /* shapes: Sine, Tri, Pulse, then the stepped value */
    {
        float ph = s->clk_a_ph, lfo;
        if      (s->p_shape == 1) lfo = 1.0f - 4.0f * fabsf(ph - 0.5f);
        else if (s->p_shape == 2) lfo = (ph < 0.5f) ? 1.0f : -1.0f;
        else if (s->p_shape == 3) lfo = s->sh_val;
        else                      lfo = sinf(ph * GM_TWO_PI);
        s->clk_a = lfo;
        s->clk_b = s->sh_val;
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

static float gm_mod_sum(const gematria_state_t *s, int dst)
{
    float total = 0.0f;
    int i;
    if (dst == GM_DST_NONE) return 0.0f;
    for (i = 0; i < GM_MOD_SLOTS; i++) {
        const gm_slot_t *sl = &s->slot[i];
        float v;
        if (sl->dst != dst)      continue;   /* integer compare first */
        if (sl->src == GM_SRC_NONE) continue;
        if (sl->depth == 0.0f)   continue;
        switch (sl->src) {
            case GM_SRC_CLKA: v = s->clk_a;     break;
            case GM_SRC_CLKB: v = s->clk_b;     break;
            case GM_SRC_SH:   v = s->sh_slewed; break;
            case GM_SRC_ENV:  v = s->env_val;   break;
            default:          v = 0.0f;         break;
        }
        total += sl->depth * v;
    }
    return gm_clampf(total * 0.5f, -0.5f, 0.5f);
}


/* ---- re-looping the tail (MOOD's channel exchange) -------------------- */
static void gm_reloop(gematria_state_t *s, float *l, float *r, int frames)
{
    static const float ratios[5] = { 0.5f, 0.666667f, 1.0f, 1.5f, 2.0f };
    int ti = (int)(s->tape * 4.999f), n;
    float amt, sp;
    if (ti < 0) ti = 0;
    if (ti > 4) ti = 4;
    sp = ratios[ti];
    amt = 0.25f + s->p_grit * 0.55f;
    for (n = 0; n < frames; n++) {
        unsigned rp = (s->echo_w + s->echo_len - 1u) & (s->echo_len - 1u);
        float back = s->echo_l[rp], fb = s->echo_r[rp];
        s->echo_l[rp] = gm_clampf(back + l[n] * amt / sp, -1.5f, 1.5f);
        s->echo_r[rp] = gm_clampf(fb   + r[n] * amt / sp, -1.5f, 1.5f);
    }
}

void gematria_render(gematria_state_t *s, int16_t *buf, int frames)
{
    float fl[GM_MAX_FRAMES], fr[GM_MAX_FRAMES];
    int n, i;

    if (!s || !buf || frames <= 0) return;
    if (frames > GM_MAX_FRAMES) frames = GM_MAX_FRAMES;   /* bounded */
    if (s->p_mix <= 0.0001f) return;                       /* fully dry */

    for (n = 0; n < frames; n++) {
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
        s->sync_phase += ((float)frames * s->sr_inv) / bar_s;
        if (s->sync_phase >= 1.0f) {
            s->sync_phase -= 1.0f;
            s->seq_seed = s->seq_seed * 1664525u + 1013904223u;
            s->sync_val = ((float)((s->seq_seed >> 8) & 0xFFFFu) / 65536.0f)
                          * 2.0f - 1.0f;
        }
        float ph = s->sync_phase, lfo;
        if      (s->p_shape == 1) lfo = 1.0f - 4.0f * fabsf(ph - 0.5f);
        else if (s->p_shape == 2) lfo = (ph < 0.5f) ? 1.0f : -1.0f;
        else if (s->p_shape == 3) lfo = s->sync_val;
        else                      lfo = sinf(ph * GM_TWO_PI);
        s->sync_last = lfo * s->p_sync;
    }

    /* 0 Brew, 1 Decoder Ring, 2 Wraith */
    if (s->mode == 1) gm_klang(s, fl, fr, frames);
    if (s->mode == 2) gm_howl(s, fl, fr, frames);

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

        s->add_depth  = gm_mod_sum(s, GM_DST_DEPTH);
        s->add_rate   = gm_mod_sum(s, GM_DST_RATE);
        s->add_tone   = gm_mod_sum(s, GM_DST_TONE);
        s->add_reso   = gm_mod_sum(s, GM_DST_RESO);
        s->add_grit   = gm_mod_sum(s, GM_DST_GRIT);
        s->add_mix    = gm_mod_sum(s, GM_DST_MIX);
        s->add_dyn    = gm_mod_sum(s, GM_DST_DYNAMICS);
        s->add_makeup = gm_mod_sum(s, GM_DST_MAKEUP);
        s->add_out    = gm_mod_sum(s, GM_DST_OUTPUT);
        s->add_reverb = gm_mod_sum(s, GM_DST_REVERB);
        s->add_echo   = gm_mod_sum(s, GM_DST_ECHO);
    }

    gm_echo(s, fl, fr, frames);
    gm_reverb(s, fl, fr, frames);
    gm_reloop(s, fl, fr, frames);

    /* Compression sits at the very end, before Output: this is what lets it
     * hold a level on a master chain. Clean's stage two is always behind it. */
    gm_compress(s, fl, fr, frames);
    gm_limit(s, fl, fr, frames);

    {
        float bpm = s->host_bpm;
        float step_inc = (bpm / 60.0f) * 2.0f * s->sr_inv;   /* eighth-notes */
        float clk = s->clk_phase;
        int   step = s->step, bar = s->bar_step;

        float corner = 180.0f * powf(28.0f,
                        gm_clampf(s->t_eff * 0.85f + (1.0f - s->g_eff) * 0.15f,
                                  0.0f, 1.0f));
        if (corner > 16500.0f) corner = 16500.0f;
        if (corner < 120.0f)   corner = 120.0f;
        float g_gl  = tanf(3.14159265f * corner * s->sr_inv);
        float k_gl  = 1.0f / (0.35f + s->p_reso * 6.0f);
        float a1_gl = 1.0f / (1.0f + g_gl * (g_gl + k_gl));
        float a2_gl = g_gl * a1_gl;
        float a3_gl = g_gl * a2_gl;

        float base_sec;
        base_sec = 0.045f + s->p_depth * 1.35f;   /* Brew's capture length */

        unsigned base_smp = (unsigned)(base_sec * s->sr);
        if (base_smp < 64u) base_smp = 64u;
        if (base_smp > GM_RING_LEN - 2u) base_smp = GM_RING_LEN - 2u;

        float mod_depth = 0.12f * s->p_rate;
        float fb = s->fb;

        float bp_rot_inc[3], bp_fc[3];
        for (i = 0; i < 3; i++) {
            bp_rot_inc[i] = (0.11f + 0.37f * (float)i) * s->p_rate * s->sr_inv;
            bp_fc[i] = 90.0f * powf(60.0f,
                          gm_clampf(s->p_depth * 0.75f + (float)i * 0.13f,
                                    0.0f, 1.0f));
            if (bp_fc[i] > 15000.0f) bp_fc[i] = 15000.0f;
            if (bp_fc[i] < 70.0f)    bp_fc[i] = 70.0f;
        }

        for (n = 0; n < frames; n++) {
            float inL = fl[n], inR = fr[n];

            clk += step_inc;
            if (clk >= 1.0f) {
                clk -= 1.0f;
                step++;
                if (step >= s->metre) { step = 0; bar++; if (bar > 1000000) bar = 0; }

                unsigned seed = s->seq_seed;
                if (s->mode == 0) {
                    s->rd[0] = (s->wpos - base_smp) & GM_RING_MASK;
                    s->rd_pit[0] = (s->t_eff > 0.5f) ? 1 : 3;
                    s->rd_gain[0] = 0.60f;
                    s->rd[1] = (s->wpos - (base_smp * 2u)) & GM_RING_MASK;
                    s->rd_pit[1] = (s->t_eff > 0.25f) ? 1 : 3;
                    s->rd_gain[1] = 0.30f;
                    s->rd_gain[2] = s->rd_gain[3] = 0.0f;
                } else if (s->mode == 1) {
                    for (i = 0; i < 3; i++) {
                        float jit = 1.0f - mod_depth + 2.0f * mod_depth * gm_randf(&seed);
                        unsigned d = (unsigned)((float)base_smp * jit *
                                                (1.0f + 0.75f * (float)i));
                        if (d < 32u) d = 32u;
                        if (d > GM_RING_LEN - 2u) d = GM_RING_LEN - 2u;
                        s->rd[i] = (s->wpos - d) & GM_RING_MASK;
                        s->rd_pit[i] = (int)(gm_randf(&seed) * 4.0f) & 3;
                        s->rd_gain[i] = 0.55f / (1.0f + (float)i * 0.6f);
                    }
                    s->rd_gain[3] = 0.0f;
                } else {
                    s->rd_gain[0] = s->rd_gain[1] = 0.0f;
                    s->rd_gain[2] = s->rd_gain[3] = 0.0f;
                }
                s->seq_seed = seed;
            }

            float tl = 0.0f, tr = 0.0f;
            for (i = 0; i < 4; i++) {
                if (s->rd_gain[i] <= 0.0f) continue;
                unsigned rp = (s->rd[i] + (unsigned)n) & GM_RING_MASK;
                /* the pitch table, actually applied via a delay-length scale */
                float pg = s->rd_gain[i] * gm_pit_ratio(s->rd_pit[i]);
                pg = gm_clampf(pg, -1.0f, 1.0f);
                float dg = pg * (1.0f - s->g_eff * 0.35f);
                tl += s->ring_l[rp] * dg;
                tr += s->ring_r[rp] * dg;
            }

            float wtl = gm_sanitize(gm_soft(inL + tl * fb));
            float wtr = gm_sanitize(gm_soft(inR + tr * fb));
            s->ring_l[s->wpos] = gm_clampf(wtl, -1.2f, 1.2f);
            s->ring_r[s->wpos] = gm_clampf(wtr, -1.2f, 1.2f);
            s->wpos = (s->wpos + 1u) & GM_RING_MASK;

            float p33l = 0.0f, p33r = 0.0f;
            if (s->mode == 2) {
                for (i = 0; i < 3; i++) {
                    s->bp_rot[i] += bp_rot_inc[i] * (0.6f + 0.4f * (float)i);
                    if (s->bp_rot[i] > GM_TWO_PI) s->bp_rot[i] -= GM_TWO_PI;
                    float f = bp_fc[i] * (1.0f + 0.45f * sinf(s->bp_rot[i]));
                    if (f > 16000.0f) f = 16000.0f;
                    if (f < 60.0f)    f = 60.0f;
                    float g = tanf(3.14159265f * f * s->sr_inv);
                    float kk = 1.0f / (0.7f + s->t_eff * 7.0f);
                    float aa1 = 1.0f / (1.0f + g * (g + kk));
                    float aa2 = g * aa1, aa3 = g * aa2;

                    float v3l = inL - s->bp_ic2_l[i];
                    float v1l = aa1 * s->bp_ic1_l[i] + aa2 * v3l;
                    float v2l = s->bp_ic2_l[i] + aa2 * s->bp_ic1_l[i] + aa3 * v3l;
                    s->bp_ic1_l[i] = gm_sanitize(2.0f * v1l - s->bp_ic1_l[i]);
                    s->bp_ic2_l[i] = gm_sanitize(2.0f * v2l - s->bp_ic2_l[i]);

                    float v3r = inR - s->bp_ic2_r[i];
                    float v1r = aa1 * s->bp_ic1_r[i] + aa2 * v3r;
                    float v2r = s->bp_ic2_r[i] + aa2 * s->bp_ic1_r[i] + aa3 * v3r;
                    s->bp_ic1_r[i] = gm_sanitize(2.0f * v1r - s->bp_ic1_r[i]);
                    s->bp_ic2_r[i] = gm_sanitize(2.0f * v2r - s->bp_ic2_r[i]);

                    float bg = 0.36f - 0.08f * (float)i;
                    p33l += v1l * bg;
                    p33r += v1r * bg;
                }
            }

            float fl_in = (s->mode == 2) ? p33l : tl;
            float fr_in = (s->mode == 2) ? p33r : tr;

            float v3gl = fl_in - s->gl_ic2_l;
            float v1gl = a1_gl * s->gl_ic1_l + a2_gl * v3gl;
            float v2gl = s->gl_ic2_l + a2_gl * s->gl_ic1_l + a3_gl * v3gl;
            s->gl_ic1_l = gm_sanitize(2.0f * v1gl - s->gl_ic1_l);
            s->gl_ic2_l = gm_sanitize(2.0f * v2gl - s->gl_ic2_l);

            float v3gr = fr_in - s->gl_ic2_r;
            float v1gr = a1_gl * s->gl_ic1_r + a2_gl * v3gr;
            float v2gr = s->gl_ic2_r + a2_gl * s->gl_ic1_r + a3_gl * v3gr;
            s->gl_ic1_r = gm_sanitize(2.0f * v1gr - s->gl_ic1_r);
            s->gl_ic2_r = gm_sanitize(2.0f * v2gr - s->gl_ic2_r);

            fl[n] = gm_soft(s->dry * inL + s->wet * v2gl * GM_MAKEUP);
            fr[n] = gm_soft(s->dry * inR + s->wet * v2gr * GM_MAKEUP);
        }

        s->clk_phase = clk; s->step = step; s->bar_step = bar;
    }

output:
    for (n = 0; n < frames; n++) {
        float g = s->p_output * s->p_output * 2.4f;   /* 0 .. 2.4x, tapered */
        float outL = gm_clampf(gm_soft(fl[n] * g), -GM_OUT_CEIL, GM_OUT_CEIL);
        float outR = gm_clampf(gm_soft(fr[n] * g), -GM_OUT_CEIL, GM_OUT_CEIL);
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
