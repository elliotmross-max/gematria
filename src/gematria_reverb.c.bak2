/* gematria_reverb.c -- see gematria_reverb.h */
#include "gematria_reverb.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define N      8          /* delay lines            */
#define NAP    4          /* input allpass stages   */
#define NSP    6          /* spring dispersion stages */
#define TWO_PI 6.28318530718f
#define OUT_GAIN 0.55f    /* calibrated in tests/test_reverb.c */

typedef struct { float *b; unsigned mask, w; } line_t;

struct gm_rev {
    float sr, inv_sr;

    /* tank */
    line_t  dl[N];
    float   base[N];                 /* current delay in samples */
    float   g_mid[N], g_low[N];      /* smoothed per-line gains  */
    float   t_mid[N], t_low[N];      /* targets                  */
    float   ap1[N], ap2[N];          /* crossover allpass states (u = A(y), u2 = A(u)) */
    float   hf_lp[N];                /* treble damping state */
    float   a_cross, t_cross;        /* crossover allpass coefficient c = (tan(pi fc/sr) - 1)/(tan + 1) */
    float   a_damp, t_damp;          /* damping one-pole coefficient   */
    gm_rev_params_t prm;             /* last parameters, kept so a type change can re-derive gains */
    float   phase[N];                /* delay-modulation LFOs          */
    float   mod_depth, t_mod_depth;  /* samples                        */
    float   mod_rate;                /* rate multiplier                */
    float   rot_depth, t_rot_depth;  /* output AM, High mode only      */
    float   rot_ph;

    /* input stage */
    line_t  pd_l, pd_r;
    float   pd_cur, t_pd;            /* samples */
    line_t  ap_l[NAP], ap_r[NAP];
    float   ap_len_l[NAP], ap_len_r[NAP];
    float   diff, t_diff;

    /* spring: a dispersive allpass chain. Highs travel slower than lows
     * through a coil, so an impulse leaves the chain as a chirp that climbs.
     * Six stages, each a first-order allpass with its own short delay; the
     * delays are deliberately not in ratio, so the chirp smears rather than
     * warbling on one note. Twang sets how far the signal goes in. */
    line_t  sp_l[NSP], sp_r[NSP];
    float   sp_a[NSP];               /* allpass coefficient per stage  */
    float   sp_twang, t_twang;       /* smoothed depth                 */

    /* output stage */
    float   width, t_width;
    float   hold_l, hold_r, rate_ph, rate_ratio;
    float   pre1_l, pre2_l, pre1_r, pre2_r, pre_a;
    int     fidelity;

    /* type changes fade the wet out, rebuild the tank, fade it back in */
    int     type, pending_type;
    float   fade;
    int     mod_mode;
};

/* delay sets in milliseconds, mutually non-commensurate */
static const float TYPE_MS[GM_REV_TYPES][N] = {
    /* Room   */ {  7.3f,  9.7f, 11.9f, 14.3f, 17.3f, 19.9f, 23.3f, 27.1f },
    /* Hall   */ { 23.3f, 31.7f, 39.1f, 47.9f, 56.3f, 67.1f, 79.7f, 91.3f },
    /* Plate  */ { 13.1f, 15.7f, 18.3f, 21.7f, 25.9f, 29.3f, 33.7f, 38.9f },
    /* Spring */ {  5.1f,  6.7f,  8.3f,  9.9f, 11.7f, 13.9f, 16.1f, 18.7f },
};
static const float TYPE_DAMP_HZ[GM_REV_TYPES] = { 5500.0f, 4200.0f, 11000.0f, 7200.0f };

/* Walsh rows: orthogonal input and output patterns */
static const float W_IN_L[N]  = {  1, 1, 1, 1,-1,-1,-1,-1 };
static const float W_IN_R[N]  = {  1,-1,-1, 1,-1, 1, 1,-1 };
static const float W_OUT_L[N] = {  1,-1, 1,-1, 1,-1, 1,-1 };
static const float W_OUT_R[N] = {  1, 1,-1,-1, 1, 1,-1,-1 };

static const float AP_MS[NAP] = { 4.7f, 3.6f, 12.7f, 9.3f };
/* the spring chain's own short delays, in samples at 1x: deliberately not
 * in ratio, so the dispersion smears across the chirp instead of ringing */
static const float SP_MS[NSP] = { 0.62f, 0.94f, 1.31f, 1.77f, 2.29f, 2.98f };
/* per-line LFO rates (Hz at multiplier 1) so no two lines move together */
static const float LFO_HZ[N] = { 0.31f,0.43f,0.57f,0.71f,0.83f,0.97f,1.09f,1.23f };

static void retarget(gm_rev_t *r);

static unsigned pow2_ge(unsigned v) { unsigned p = 8u; while (p < v) p <<= 1; return p; }

static int line_alloc(line_t *l, unsigned min_len)
{
    unsigned n = pow2_ge(min_len);
    l->b = (float *)calloc(n, sizeof(float));
    l->mask = n - 1u; l->w = 0;
    return l->b != NULL;
}

static inline float flush(float x) { return (x > 1e-20f || x < -1e-20f) ? x : 0.0f; }

static inline float hermite(const line_t *l, float d)
{
    int di = (int)d; float fr = d - (float)di;
    unsigned w = l->w, m = l->mask;
    float xm1 = l->b[(w - (unsigned)di + 1u) & m];
    float x0  = l->b[(w - (unsigned)di)      & m];
    float x1  = l->b[(w - (unsigned)di - 1u) & m];
    float x2  = l->b[(w - (unsigned)di - 2u) & m];
    float c1 = 0.5f * (x1 - xm1);
    float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
    float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
    return ((c3 * fr + c2) * fr + c1) * fr + x0;
}

void gm_rev_params_default(gm_rev_params_t *p)
{
    p->type = GM_REV_HALL;  p->decay = 0.45f;  p->low_decay = 0.5f;  p->cross = 0.4f;
    p->treble = 0.5f;
    p->mod = GM_REV_MOD_LOW; p->diffusion = 0.6f; p->predelay = 0.0f; p->width = 0.5f;
    p->fidelity = GM_REV_HIFI; p->lofi_rate = 0.4f; p->twang = 0.5f;
}

static void load_type(gm_rev_t *r, int type)
{
    int i;
    for (i = 0; i < N; i++) {
        r->base[i] = TYPE_MS[type][i] * 0.001f * r->sr;
        memset(r->dl[i].b, 0, (r->dl[i].mask + 1u) * sizeof(float));
        r->dl[i].w = 0; r->ap1[i] = r->ap2[i] = 0.0f; r->hf_lp[i] = 0.0f;
    }
    r->type = type;
}

gm_rev_t *gm_rev_create(float sr)
{
    gm_rev_t *r; int i; gm_rev_params_t p;
    if (!(sr > 8000.0f)) sr = 44100.0f;
    r = (gm_rev_t *)calloc(1, sizeof *r);
    if (!r) return NULL;
    r->sr = sr; r->inv_sr = 1.0f / sr;

    for (i = 0; i < N; i++)
        if (!line_alloc(&r->dl[i], (unsigned)(0.1f * sr + 0.004f * sr + 16.0f))) { gm_rev_destroy(r); return NULL; }
    if (!line_alloc(&r->pd_l, (unsigned)(0.5f * sr + 16.0f)) ||
        !line_alloc(&r->pd_r, (unsigned)(0.5f * sr + 16.0f))) { gm_rev_destroy(r); return NULL; }
    for (i = 0; i < NAP; i++) {
        r->ap_len_l[i] = AP_MS[i] * 0.001f * sr;
        r->ap_len_r[i] = AP_MS[i] * 1.07f * 0.001f * sr;
        if (!line_alloc(&r->ap_l[i], (unsigned)r->ap_len_l[i] + 8u) ||
            !line_alloc(&r->ap_r[i], (unsigned)r->ap_len_r[i] + 8u)) { gm_rev_destroy(r); return NULL; }
    }
    /* spring dispersion lines: short, and each longer than the last */
    for (i = 0; i < NSP; i++) {
        unsigned len = (unsigned)(SP_MS[i] * 0.001f * sr) + 8u;
        if (!line_alloc(&r->sp_l[i], len) || !line_alloc(&r->sp_r[i], len)) { gm_rev_destroy(r); return NULL; }
        /* the allpass coefficient climbs with the stage, so the low group is
         * delayed more than the high group and the chirp falls into place */
        r->sp_a[i] = 0.42f + 0.09f * (float)i;
    }
    for (i = 0; i < N; i++) r->phase[i] = (float)i / (float)N;
    r->pre_a = 1.0f - expf(-TWO_PI * 9000.0f * r->inv_sr);
    r->fade = 1.0f;
    load_type(r, GM_REV_HALL);
    r->pending_type = GM_REV_HALL;

    gm_rev_params_default(&p);
    gm_rev_set(r, &p);
    /* start at the targets, not gliding up from zero */
    for (i = 0; i < N; i++) { r->g_mid[i] = r->t_mid[i]; r->g_low[i] = r->t_low[i]; }
    r->a_cross = r->t_cross; r->diff = r->t_diff; r->width = r->t_width;
    r->mod_depth = r->t_mod_depth; r->rot_depth = r->t_rot_depth; r->pd_cur = r->t_pd;
    r->a_damp = r->t_damp; r->sp_twang = r->t_twang;
    return r;
}

void gm_rev_destroy(gm_rev_t *r)
{
    int i;
    if (!r) return;
    for (i = 0; i < N; i++) free(r->dl[i].b);
    free(r->pd_l.b); free(r->pd_r.b);
    for (i = 0; i < NAP; i++) { free(r->ap_l[i].b); free(r->ap_r[i].b); }
    for (i = 0; i < NSP; i++) { free(r->sp_l[i].b); free(r->sp_r[i].b); }
    free(r);
}

void gm_rev_reset(gm_rev_t *r)
{
    int i;
    if (!r) return;
    load_type(r, r->pending_type);
    retarget(r);
    memset(r->pd_l.b, 0, (r->pd_l.mask + 1u) * sizeof(float));
    memset(r->pd_r.b, 0, (r->pd_r.mask + 1u) * sizeof(float));
    for (i = 0; i < NAP; i++) {
        memset(r->ap_l[i].b, 0, (r->ap_l[i].mask + 1u) * sizeof(float));
        memset(r->ap_r[i].b, 0, (r->ap_r[i].mask + 1u) * sizeof(float));
    }
    for (i = 0; i < NSP; i++) {
        memset(r->sp_l[i].b, 0, (r->sp_l[i].mask + 1u) * sizeof(float));
        memset(r->sp_r[i].b, 0, (r->sp_r[i].mask + 1u) * sizeof(float));
    }
    r->hold_l = r->hold_r = 0.0f; r->rate_ph = 0.0f;
    r->pre1_l = r->pre2_l = r->pre1_r = r->pre2_r = 0.0f;
    r->fade = 1.0f; r->pending_type = r->type;
}

static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

/* derive every target from the stored parameters and the type now loaded */
static void retarget(gm_rev_t *r)
{
    const gm_rev_params_t *p = &r->prm;
    int i, mod = p->mod;
    float t_mid_s, t_low_s, fc, dh, comp;

    /* TREBLE: the space's own damping corner, moved up to x4 or down to /4 */
    dh = TYPE_DAMP_HZ[r->type] * powf(2.0f, (clamp01(p->treble) - 0.5f) * 4.0f);
    if (dh > 0.45f * r->sr) dh = 0.45f * r->sr;
    r->t_damp = 1.0f - expf(-TWO_PI * dh * r->inv_sr);

    /* the damping filter also costs the mids a little each pass; give that
     * back at 1 kHz so the MID control means what it says */
    {
        float b = 1.0f - r->t_damp, w = TWO_PI * 1000.0f * r->inv_sr;
        float mag = r->t_damp / sqrtf(1.0f - 2.0f * b * cosf(w) + b * b);
        comp = mag > 0.05f ? 1.0f / mag : 1.0f;
    }

    t_mid_s = 0.15f * powf(400.0f, clamp01(p->decay));
    t_low_s = t_mid_s * powf(2.0f, (clamp01(p->low_decay) - 0.5f) * 4.0f);
    if (t_low_s < 0.05f) t_low_s = 0.05f;
    if (t_low_s > 120.0f) t_low_s = 120.0f;

    for (i = 0; i < N; i++) {
        float len_s = r->base[i] * r->inv_sr;
        float gm = powf(10.0f, -3.0f * len_s / t_mid_s) * comp;
        float gl = powf(10.0f, -3.0f * len_s / t_low_s);
        r->t_mid[i] = gm > 0.99995f ? 0.99995f : gm;
        r->t_low[i] = gl > 0.99995f ? 0.99995f : gl;
    }

    /* CROSS: 0..1700 Hz, about 362 Hz at centre (x^2.23), never below 20 Hz */
    fc = 1700.0f * powf(clamp01(p->cross), 2.23f);
    if (fc < 20.0f) fc = 20.0f;
    {
        float t = tanf(3.14159265f * fc * r->inv_sr);
        r->t_cross = (t - 1.0f) / (t + 1.0f);
    }

    r->t_diff  = clamp01(p->diffusion);
    r->t_width = clamp01(p->width);
    r->t_pd    = clamp01(p->predelay) * 0.5f * r->sr;
    r->t_twang = clamp01(p->twang);

    r->mod_mode = mod;
    switch (mod) {
    case GM_REV_MOD_LOW:  r->t_mod_depth = 0.00025f * r->sr; r->mod_rate = 1.0f; r->t_rot_depth = 0.0f;  break;
    case GM_REV_MOD_MED:  r->t_mod_depth = 0.00120f * r->sr; r->mod_rate = 1.6f; r->t_rot_depth = 0.0f;  break;
    case GM_REV_MOD_HIGH: r->t_mod_depth = 0.00090f * r->sr; r->mod_rate = 6.0f; r->t_rot_depth = 0.22f; break;
    default:              r->t_mod_depth = 0.0f;             r->mod_rate = 1.0f; r->t_rot_depth = 0.0f;  break;
    }

    r->fidelity = p->fidelity;
    if (r->fidelity == GM_REV_HIFI)          r->rate_ratio = 1.0f;
    else if (r->fidelity == GM_REV_STANDARD) r->rate_ratio = fminf(1.0f, 24000.0f / r->sr);
    else {
        float hz = 48000.0f * powf(0.05f, clamp01(p->lofi_rate));    /* 48k .. 2.4k */
        r->rate_ratio = fminf(1.0f, hz / r->sr);
    }
}

void gm_rev_set(gm_rev_t *r, const gm_rev_params_t *p)
{
    r->prm = *p;
    if (r->prm.type < 0) r->prm.type = 0;
    if (r->prm.type >= GM_REV_TYPES) r->prm.type = GM_REV_TYPES - 1;
    if (r->prm.mod < 0) r->prm.mod = 0;
    if (r->prm.mod >= GM_REV_MODS) r->prm.mod = GM_REV_MODS - 1;
    if (r->prm.fidelity < 0) r->prm.fidelity = 0;
    if (r->prm.fidelity >= GM_REV_FIDELITIES) r->prm.fidelity = GM_REV_FIDELITIES - 1;
    r->pending_type = r->prm.type;
    retarget(r);
}

void gm_rev_process(gm_rev_t *r, const float *inl, const float *inr,
                    float *outl, float *outr, int frames)
{
    const float SM = 0.25f;                       /* per-block parameter smoothing */
    const float gin = 0.35f;                      /* input injection per line      */
    const float h = 2.0f / (float)N;              /* Householder                   */
    /* the spring is only in circuit for GM_REV_SPRING; otherwise it is a
     * straight wire and costs six comparisons, not six allpasses a sample */
    const int spring = (r->type == GM_REV_SPRING || r->pending_type == GM_REV_SPRING);
    int n, i;

    /* Each parameter moves a quarter of the way to its target per block, as a
     * straight ramp across the block, so a fast knob turn never lands as a
     * stair-step at a block boundary. */
    float inv_f = frames > 0 ? 1.0f / (float)frames : 0.0f;
    float gm_inc[N], gl_inc[N];
    float cross_inc, damp_inc, diff_inc, width_inc, depth_inc, rot_inc, twang_inc;
    for (i = 0; i < N; i++) {
        gm_inc[i] = (r->t_mid[i] - r->g_mid[i]) * SM * inv_f;
        gl_inc[i] = (r->t_low[i] - r->g_low[i]) * SM * inv_f;
    }
    cross_inc = (r->t_cross - r->a_cross) * SM * inv_f;
    damp_inc  = (r->t_damp - r->a_damp) * SM * inv_f;
    diff_inc  = (r->t_diff - r->diff) * SM * inv_f;
    width_inc = (r->t_width - r->width) * SM * inv_f;
    depth_inc = (r->t_mod_depth - r->mod_depth) * SM * inv_f;
    rot_inc   = (r->t_rot_depth - r->rot_depth) * SM * inv_f;
    twang_inc = (r->t_twang - r->sp_twang) * SM * inv_f;

    for (n = 0; n < frames; n++) {
        float xl = inl[n], xr = inr[n];
        float y[N], z[N], s = 0.0f, wl, wr, mid, side, sg;

        for (i = 0; i < N; i++) { r->g_mid[i] += gm_inc[i]; r->g_low[i] += gl_inc[i]; }
        r->a_cross += cross_inc; r->a_damp += damp_inc; r->diff += diff_inc;
        r->width += width_inc; r->mod_depth += depth_inc; r->rot_depth += rot_inc;
        r->sp_twang += twang_inc;

        /* ---- type change: fade out, rebuild, fade in ---- */
        if (r->pending_type != r->type) {
            r->fade -= 1.0f / (0.015f * r->sr);
            if (r->fade <= 0.0f) {
                load_type(r, r->pending_type);
                retarget(r);                                   /* gains for the new lengths */
                for (i = 0; i < N; i++) { r->g_mid[i] = r->t_mid[i]; r->g_low[i] = r->t_low[i]; }
                r->a_damp = r->t_damp;
                r->fade = 0.0f;
            }
        } else if (r->fade < 1.0f) {
            r->fade += 1.0f / (0.015f * r->sr);
            if (r->fade > 1.0f) r->fade = 1.0f;
        }

        /* ---- spring dispersion, ahead of the diffusion ----
         * The coil is a cascade of allpass stages. Each stage delays the low
         * group more than the high group, so an impulse leaves as a chirp that
         * climbs -- the Twangstrom behaviour. twang crossfades the chain in, so
         * at 0 the signal is dry and at 1 it is fully dispersive. */
        if (spring && r->sp_twang > 0.0005f) {
            float sl = xl, sr_ = xr;
            for (i = 0; i < NSP; i++) {
                float a = r->sp_a[i];
                float dl = hermite(&r->sp_l[i], SP_MS[i] * 0.001f * r->sr);
                float dr = hermite(&r->sp_r[i], SP_MS[i] * 0.001f * r->sr);
                float ul = sl - a * dl, ur = sr_ - a * dr;
                r->sp_l[i].b[r->sp_l[i].w] = flush(ul);
                r->sp_r[i].b[r->sp_r[i].w] = flush(ur);
                r->sp_l[i].w = (r->sp_l[i].w + 1u) & r->sp_l[i].mask;
                r->sp_r[i].w = (r->sp_r[i].w + 1u) & r->sp_r[i].mask;
                sl = dl + a * ul;
                sr_ = dr + a * ur;
            }
            xl += (sl - xl) * r->sp_twang;
            xr += (sr_ - xr) * r->sp_twang;
        }

        /* ---- pre-delay (fractional, glides when changed) ---- */
        r->pd_cur += (r->t_pd - r->pd_cur) * 0.0005f;
        r->pd_l.b[r->pd_l.w] = xl; r->pd_r.b[r->pd_r.w] = xr;
        {
            float d = r->pd_cur < 2.0f ? 2.0f : r->pd_cur;
            int di = (int)d; float fr = d - (float)di;
            unsigned m = r->pd_l.mask;
            float a = r->pd_l.b[(r->pd_l.w - (unsigned)di) & m], b = r->pd_l.b[(r->pd_l.w - (unsigned)di - 1u) & m];
            float c = r->pd_r.b[(r->pd_r.w - (unsigned)di) & m], e = r->pd_r.b[(r->pd_r.w - (unsigned)di - 1u) & m];
            xl = a + (b - a) * fr; xr = c + (e - c) * fr;
            r->pd_l.w = (r->pd_l.w + 1u) & m; r->pd_r.w = (r->pd_r.w + 1u) & m;
        }

        /* ---- diffusion: allpass chain, crossfaded so 0 means no smear ---- */
        {
            float dl = xl, dr = xr; const float g = 0.72f;
            for (i = 0; i < NAP; i++) {
                float bl = hermite(&r->ap_l[i], r->ap_len_l[i]);
                float br = hermite(&r->ap_r[i], r->ap_len_r[i]);
                float ul = dl + g * bl, ur = dr + g * br;
                r->ap_l[i].b[r->ap_l[i].w] = ul; r->ap_r[i].b[r->ap_r[i].w] = ur;
                r->ap_l[i].w = (r->ap_l[i].w + 1u) & r->ap_l[i].mask;
                r->ap_r[i].w = (r->ap_r[i].w + 1u) & r->ap_r[i].mask;
                dl = bl - g * ul; dr = br - g * ur;
            }
            xl += (dl - xl) * r->diff; xr += (dr - xr) * r->diff;
        }

        /* ---- tank ---- */
        r->rot_ph += 5.5f * r->inv_sr; if (r->rot_ph >= 1.0f) r->rot_ph -= 1.0f;
        for (i = 0; i < N; i++) {
            float lfo, d, low, hi;
            r->phase[i] += LFO_HZ[i] * r->mod_rate * r->inv_sr;
            if (r->phase[i] >= 1.0f) r->phase[i] -= 1.0f;
            lfo = sinf(TWO_PI * r->phase[i]);
            d = r->base[i] + r->mod_depth * lfo;
            y[i] = hermite(&r->dl[i], d);

            /* two-band absorption: bass and mids decay independently */
            /* Exact digital allpass crossover. With A the first-order allpass at the
             * crossover: LP2 = (1 + A)^2 / 4 and HP2 = (1 - A)^2 / 4, so with equal
             * gains LP2 - HP2 = A, which is flat at every frequency. Two states
             * give both bands: u = A(y), u2 = A(u). */
            {
                float u  = r->a_cross * y[i] + r->ap1[i];
                float u2;
                r->ap1[i] = flush(y[i] - r->a_cross * u);
                u2 = r->a_cross * u + r->ap2[i];
                r->ap2[i] = flush(u - r->a_cross * u2);
                low = 0.25f * (y[i] + 2.0f * u + u2);
                hi  = 0.25f * (y[i] - 2.0f * u + u2);
            }
            z[i] = r->g_low[i] * low - r->g_mid[i] * hi;
            r->hf_lp[i] = flush(r->hf_lp[i] + r->a_damp * (z[i] - r->hf_lp[i]));
            z[i] = r->hf_lp[i];
            s += z[i];
        }
        s *= h;
        for (i = 0; i < N; i++) {
            float v = (z[i] - s) + gin * (W_IN_L[i] * xl + W_IN_R[i] * xr);
            if (!(v < 16.0f && v > -16.0f)) v = 0.0f;          /* guard, never active in normal use */
            r->dl[i].b[r->dl[i].w] = v;
            r->dl[i].w = (r->dl[i].w + 1u) & r->dl[i].mask;
        }

        wl = wr = 0.0f;
        for (i = 0; i < N; i++) { wl += W_OUT_L[i] * y[i]; wr += W_OUT_R[i] * y[i]; }
        wl *= OUT_GAIN; wr *= OUT_GAIN;

        /* X-Y spread across the tank's two decorrelated halves. Abyss pans two
         * engines apart; this pans the two halves of one tank, which is what
         * Cross sets. Width is applied once, below -- not here as well. */
        mid  = 0.5f * (wl + wr);
        side = 0.5f * (wl - wr);

        /* rotation, High mode only */
        if (r->rot_depth > 0.0001f) {
            float c = cosf(TWO_PI * r->rot_ph) * r->rot_depth;
            float sn = sinf(TWO_PI * r->rot_ph) * r->rot_depth;
            float nl = mid + side * (1.0f - c);
            float nr = mid - side * (1.0f - c);
            float ml = nl * cosf(0.5f * c) - nr * sn;
            float mr = nl * sn + nr * cosf(0.5f * c);
            mid = ml; side = mr - mid;
        }

        /* WIDTH, applied once: 0 mono, 0.5 natural, 1 wide */
        sg = (r->width <= 0.5f) ? 2.0f * r->width : 1.0f + (r->width - 0.5f);
        wl = mid + side * sg;
        wr = mid - side * sg;

        outl[n] = wl * r->fade;
        outr[n] = wr * r->fade;
    }
}
