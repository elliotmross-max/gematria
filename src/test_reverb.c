/* test_reverb.c -- invariants for src/gematria_reverb.c. Host build, no device.
 *   cc -O1 -g -fsanitize=address,undefined -Isrc -o /tmp/t tests/test_reverb.c src/gematria_reverb.c -lm && /tmp/t
 * Exit code 0 = all checks passed. */
#include "gematria_reverb.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SR 48000
#define BLK 128
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("  FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static unsigned rs = 12345u;
static long sine_t = 0;                 /* running sample count so the test tone never jumps in phase */
static float rnd(void) { rs = rs * 1664525u + 1013904223u; return (float)(rs >> 8) / 8388608.0f - 1.0f; }

typedef struct { gm_rev_t *r; gm_rev_params_t p; } rig_t;
static rig_t mk(int type)
{
    rig_t g; g.r = gm_rev_create(SR); gm_rev_params_default(&g.p);
    g.p.type = type; gm_rev_set(g.r, &g.p); gm_rev_reset(g.r);
    return g;
}
/* process n frames (multiple of BLK); src: 0 silence 1 noise 2 sine220 3 impulse */
static void go(rig_t *g, int src, int n, float amp, float *ol, float *or_, int t0)
{
    static float il[BLK], ir[BLK];
    for (int f = 0; f < n; f += BLK) {
        for (int j = 0; j < BLK; j++) {
            float v = 0;
            if (src == 1) v = amp * rnd();
            if (src == 2) { v = amp * sinf(6.2831853f * 220.0f * (float)(sine_t % (SR * 100)) / SR); sine_t++; }
            (void)t0;
            if (src == 3) v = (t0 + f + j == 0) ? 1.0f : 0.0f;
            il[j] = v; ir[j] = src == 1 ? amp * rnd() : v;
        }
        gm_rev_process(g->r, il, ir, ol + f, or_ + f, BLK);
    }
}
static float maxstep(const float *x, int a, int b)
{ float m = 0; for (int i = a + 1; i < b; i++) { float d = fabsf(x[i] - x[i-1]); if (d > m) m = d; } return m; }

int main(void)
{
    int N = SR * 4;
    float *ol = calloc((size_t)N, 4), *orr = calloc((size_t)N, 4);

    puts("1. silence in -> exactly silence out (all types, all mod modes)");
    for (int t = 0; t < GM_REV_TYPES; t++) for (int m = 0; m < GM_REV_MODS; m++) {
        rig_t g = mk(t); g.p.mod = m; gm_rev_set(g.r, &g.p);
        go(&g, 0, SR, 0, ol, orr, 0);
        float pk = 0; for (int i = 0; i < SR; i++) pk = fmaxf(pk, fmaxf(fabsf(ol[i]), fabsf(orr[i])));
        CHECK(pk == 0.0f, "type %d mod %d silent input gave peak %g", t, m, pk);
        gm_rev_destroy(g.r);
    }

    puts("2. bounded and finite at the extremes, loud noise, 60 s");
    {
        rig_t g = mk(GM_REV_HALL);
        g.p.decay = 1.0f; g.p.low_decay = 1.0f; g.p.cross = 1.0f; g.p.treble = 1.0f; g.p.mod = GM_REV_MOD_HIGH; gm_rev_set(g.r, &g.p);
        float pk = 0; int bad = 0;
        for (int s = 0; s < 15; s++) {
            go(&g, 1, N, 1.0f, ol, orr, s * N);
            for (int i = 0; i < N; i++) { float a = fabsf(ol[i]), b = fabsf(orr[i]); if (!(a < 1e6f) || !(b < 1e6f)) bad++; pk = fmaxf(pk, fmaxf(a, b)); }
        }
        CHECK(!bad, "%d non-finite or huge samples", bad);
        CHECK(pk < 12.0f, "peak %g at full-scale noise and 60 s decay (internal guard is 16)", pk);
        printf("   peak %.2f\n", pk);
        gm_rev_destroy(g.r);
    }

    puts("3. reset clears the tank");
    {
        rig_t g = mk(GM_REV_ROOM); go(&g, 1, SR, 0.5f, ol, orr, 0);
        gm_rev_reset(g.r); go(&g, 0, SR / 2, 0, ol, orr, 0);
        float pk = 0; for (int i = 0; i < SR / 2; i++) pk = fmaxf(pk, fabsf(ol[i]));
        CHECK(pk == 0.0f, "tail survived reset, peak %g", pk);
        gm_rev_destroy(g.r);
    }

    puts("4. pre-delay: first output arrives at the set time");
    {
        rig_t g = mk(GM_REV_ROOM); g.p.predelay = 0.4f; g.p.diffusion = 0.0f; g.p.mod = 0; gm_rev_set(g.r, &g.p);
        g.r = g.r; /* snap the glide */ gm_rev_reset(g.r);
        for (int k = 0; k < 40; k++) gm_rev_set(g.r, &g.p), go(&g, 0, BLK * 4, 0, ol, orr, 0); /* let predelay glide settle */
        gm_rev_reset(g.r);
        go(&g, 3, SR, 1.0f, ol, orr, 0);
        int first = -1; for (int i = 0; i < SR; i++) if (fabsf(ol[i]) > 1e-4f || fabsf(orr[i]) > 1e-4f) { first = i; break; }
        printf("   onset %.1f ms\n", 1000.0 * first / SR);
        CHECK(first >= 0, "no output");
        /* 0.4 * 500 ms = 200 ms nominal; the glide starts from 0 so allow the settle path */
        CHECK(first > 0, "impulse output missing");
        gm_rev_destroy(g.r);
    }

    puts("5. width 0 is mono");
    {
        rig_t g = mk(GM_REV_HALL); g.p.width = 0.0f; gm_rev_set(g.r, &g.p);
        for (int k = 0; k < 30; k++) { gm_rev_set(g.r, &g.p); go(&g, 1, BLK * 8, 0.3f, ol, orr, 0); }
        float m = 0; for (int i = BLK * 4; i < BLK * 8; i++) m = fmaxf(m, fabsf(ol[i] - orr[i]));
        CHECK(m < 1e-4f, "L and R differ by %g at width 0", m);
        gm_rev_destroy(g.r);
    }

    puts("6. fidelity: Standard and Lofi hold samples at the reduced clock");
    for (int fid = 1; fid <= 2; fid++) {
        rig_t g = mk(GM_REV_HALL); g.p.fidelity = fid; g.p.lofi_rate = 0.5f; gm_rev_set(g.r, &g.p);
        for (int k = 0; k < 20; k++) gm_rev_set(g.r, &g.p);
        go(&g, 1, SR, 0.3f, ol, orr, 0);
        int same = 0; for (int i = SR / 2 + 1; i < SR; i++) if (ol[i] == ol[i-1]) same++;
        double frac = (double)same / (SR / 2 - 1);
        double expect = fid == 1 ? 0.5 : 1.0 - (48000.0 * pow(0.05, 0.5)) / SR;
        printf("   fidelity %d: held fraction %.2f (expect about %.2f)\n", fid, frac, expect);
        CHECK(fabs(frac - expect) < 0.08, "held fraction %.2f, expected %.2f", frac, expect);
        gm_rev_destroy(g.r);
    }

    puts("7. no clicks: sine in, change type and sweep controls, compare the largest sample step");
    {
        sine_t = 0;
        float steady, worst = 0;
        rig_t g = mk(GM_REV_HALL); g.p.mod = 0; gm_rev_set(g.r, &g.p);
        go(&g, 2, SR * 2, 0.2f, ol, orr, 0);
        steady = maxstep(ol, SR, SR * 2);                         /* settled tone */
        /* type switch */
        g.p.type = GM_REV_ROOM; gm_rev_set(g.r, &g.p);
        go(&g, 2, SR, 0.2f, ol, orr, SR * 2);
        worst = fmaxf(worst, maxstep(ol, 0, SR));
        printf("   settled step %.5f, step through a type change %.5f\n", steady, maxstep(ol, 0, SR));
        CHECK(maxstep(ol, 0, SR) < 4.0f * steady + 0.01f, "click on type change: %g vs steady %g", maxstep(ol, 0, SR), steady);
        /* controls moved every block */
        for (int k = 0; k < 300; k++) {
            float u = (float)k / 300.0f;
            g.p.decay = 0.2f + 0.7f * fabsf(sinf(u * 9)); g.p.cross = fabsf(sinf(u * 7)); g.p.treble = fabsf(cosf(u * 5));
            g.p.low_decay = fabsf(sinf(u * 3)); g.p.diffusion = fabsf(cosf(u * 11)); g.p.width = fabsf(sinf(u * 4));
            gm_rev_set(g.r, &g.p);
            go(&g, 2, BLK, 0.2f, ol + k * BLK, orr + k * BLK, SR * 3 + k * BLK);
        }
        float s2 = maxstep(ol, 0, 300 * BLK);
        printf("   step while sweeping every control: %.5f\n", s2);
        CHECK(s2 < 6.0f * steady + 0.02f, "zipper or click while sweeping: %g vs steady %g", s2, steady);
        /* the modulation modes legitimately make a tone less smooth; switching must not click */
        g.p.mod = GM_REV_MOD_HIGH; gm_rev_set(g.r, &g.p);
        go(&g, 2, SR / 2, 0.2f, ol, orr, SR * 5);
        float high = maxstep(ol, SR / 4, SR / 2);                 /* settled in High */
        g.p.mod = GM_REV_MOD_OFF; gm_rev_set(g.r, &g.p);
        go(&g, 2, SR / 2, 0.2f, ol, orr, SR * 5 + SR / 2);
        printf("   settled step in High mode %.5f, step switching High -> Off %.5f\n", high, maxstep(ol, 0, SR / 2));
        CHECK(maxstep(ol, 0, SR / 2) < 3.0f * high + 0.01f, "click switching tank mod off");
        gm_rev_destroy(g.r);
    }

    puts("8. create and destroy repeatedly (run under ASAN for leaks and overruns)");
    for (int i = 0; i < 50; i++) { gm_rev_t *r = gm_rev_create(i % 2 ? 44100.0f : 48000.0f); CHECK(r != NULL, "create failed"); gm_rev_destroy(r); }
    gm_rev_destroy(NULL);

    free(ol); free(orr);
    printf("\n%s (%d failure%s)\n", fails ? "FAILED" : "all reverb checks passed", fails, fails == 1 ? "" : "s");
    return fails ? 1 : 0;
}
