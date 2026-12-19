/* test_gematria.c -- host-side harness. dlopen()s the real gematria.so, calls
 * move_audio_fx_init_v2, then drives create_instance / set_param / process_block
 * the way the chain host does, and measures the int16 output buffer.
 *
 *   usage: test_gematria ./gematria.so
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plugin_api_v1.h"

typedef struct audio_fx_api_v2 {
    uint32_t api_version;
    void* (*create_instance)(const char *module_dir, const char *config_json);
    void (*destroy_instance)(void *instance);
    void (*process_block)(void *instance, int16_t *audio_inout, int frames);
    void (*set_param)(void *instance, const char *key, const char *val);
    int  (*get_param)(void *instance, const char *key, char *buf, int buf_len);
    void (*on_midi)(void *instance, const uint8_t *msg, int len, int source);
} audio_fx_api_v2_t;

static int fails;
#define CHECK(cond, ...) do { if (!(cond)) { fails++; \
    printf("     FAIL: "); printf(__VA_ARGS__); printf("\n"); } } while (0)

#define SR 44100
#define BLK 128
#define NA 16384                 /* analysis window */
static audio_fx_api_v2_t *api;

typedef struct { const char *k, *v; } kv_t;

static void *mk(const kv_t *set, int n)
{
    void *i = api->create_instance(".", "{}");
    for (int j = 0; j < n; j++) api->set_param(i, set[j].k, set[j].v);
    return i;
}

/* input kinds: 0 silence, 1 sine 440 @ 0.25 FS, 2 sine 220 + 3.3k @ 0.2 each */
static int16_t *render(void *inst, int kind, int frames)
{
    int16_t *out = calloc((size_t)frames * 2, sizeof(int16_t));
    for (int f = 0; f < frames; f += BLK) {
        int n = (f + BLK <= frames) ? BLK : frames - f;
        for (int j = 0; j < n; j++) {
            double t = (double)(f + j) / SR, v = 0;
            if (kind == 1) v = 0.25 * sin(2 * M_PI * 440 * t);
            if (kind == 2) v = 0.2 * sin(2 * M_PI * 220 * t) + 0.2 * sin(2 * M_PI * 3300 * t);
            out[(f + j) * 2] = out[(f + j) * 2 + 1] = (int16_t)(v * 32767);
        }
        api->process_block(inst, out + (size_t)f * 2, n);
    }
    return out;
}

static void fft(double *re, double *im, int n)
{
    for (int i = 1, j = 0; i < n; i++) {
        int b = n >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j ^= b;
        if (i < j) { double t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        double a = -2 * M_PI / len, wr = cos(a), wi = sin(a);
        for (int i = 0; i < n; i += len) {
            double cr = 1, ci = 0;
            for (int j = 0; j < len / 2; j++) {
                int u = i + j, v = i + j + len / 2;
                double xr = re[v] * cr - im[v] * ci, xi = re[v] * ci + im[v] * cr;
                re[v] = re[u] - xr; im[v] = im[u] - xi; re[u] += xr; im[u] += xi;
                double t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
            }
        }
    }
}

/* Measure the last NA frames of the left channel. If fund > 0, a least-squares
 * sinusoid at that frequency is removed first, so the residual is "everything
 * that is not the input tone". */
static void analyse(const char *label, const int16_t *buf, int frames, double fund)
{
    static double x[NA], re[NA], im[NA];
    int o = frames - NA;
    double pk = 0, ss = 0;
    for (int i = 0; i < NA; i++) {
        x[i] = buf[(o + i) * 2] / 32768.0;
        if (fabs(x[i]) > pk) pk = fabs(x[i]);
        ss += x[i] * x[i];
    }
    double rms = sqrt(ss / NA);
    if (fund > 0) {
        double sc = 0, cc = 0, ssn = 0, sx = 0, cx = 0;
        for (int i = 0; i < NA; i++) {
            double s = sin(2 * M_PI * fund * (o + i) / SR), c = cos(2 * M_PI * fund * (o + i) / SR);
            ssn += s * s; cc += c * c; sc += s * c; sx += s * x[i]; cx += c * x[i];
        }
        double det = ssn * cc - sc * sc, a = (sx * cc - cx * sc) / det, b = (cx * ssn - sx * sc) / det;
        for (int i = 0; i < NA; i++) {
            double t = (o + i);
            x[i] -= a * sin(2 * M_PI * fund * t / SR) + b * cos(2 * M_PI * fund * t / SR);
        }
    }
    double rs = 0;
    for (int i = 0; i < NA; i++) rs += x[i] * x[i];
    double rrms = sqrt(rs / NA);

    /* autocorrelation of the residual: best lag 32..2048, and lag 128 */
    double best = -2; int bl = 0; double a128 = 0;
    if (rs > 1e-12) {
        for (int lag = 32; lag <= 2048; lag++) {
            double c = 0;
            for (int i = 0; i + lag < NA; i++) c += x[i] * x[i + lag];
            c /= rs;
            if (lag == 128) a128 = c;
            if (c > best) { best = c; bl = lag; }
        }
    }
    /* spectrum of the residual */
    for (int i = 0; i < NA; i++) { re[i] = x[i] * (0.5 - 0.5 * cos(2 * M_PI * i / NA)); im[i] = 0; }
    fft(re, im, NA);
    double pmax = 0, lsum = 0, psum = 0; int pb = 0, cnt = 0;
    for (int k = 2; k < NA / 2; k++) {
        double p = re[k] * re[k] + im[k] * im[k] + 1e-30;
        if (p > pmax) { pmax = p; pb = k; }
        lsum += log(p); psum += p; cnt++;
    }
    double flat = exp(lsum / cnt) / (psum / cnt);
    printf("%-34s pk %.3f rms %.4f | resid rms %.4f (%+.0f dB) top %6.0f Hz  flat %.3f  ac@128 %+.2f  bestlag %d (%.2f)\n",
           label, pk, rms, rrms, 20 * log10(rrms + 1e-9), pb * (double)SR / NA, flat, a128, bl, best);
}

static const char *ALLZERO_FLOATS[] = { "swing","echo_fb","echo_tone","echo_level","reverb","reverb_decay",
    "predelay","width","cutoff","reso","sweep_depth","link","dyn_sens","dynamics","makeup","s1_amt","s2_amt", NULL };

static double level_of(const int16_t *buf, int frames)
{
    double ss = 0;
    for (int i = 0; i < frames; i++) {
        double v = buf[i * 2] / 32768.0;
        ss += v * v;
    }
    return sqrt(ss / frames);
}

int main(int argc, char **argv)
{
    const char *so = argc > 1 ? argv[1] : "./gematria.so";
    void *h = dlopen(so, RTLD_NOW);
    if (!h) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 2; }
    audio_fx_api_v2_t *(*init)(const host_api_v1_t *) = dlsym(h, "move_audio_fx_init_v2");
    if (!init) { fprintf(stderr, "no move_audio_fx_init_v2\n"); return 2; }
    host_api_v1_t host; memset(&host, 0, sizeof host); host.sample_rate = SR;
    api = init(&host);
    printf("api_version %u\n\n", api->api_version);

    const int T = SR * 3;
    char mbuf[32];

    puts("== 1. SILENT INPUT, module defaults (mix 0.5) -- anything nonzero is generated inside the module");
    { void *i = mk(NULL, 0); int16_t *o = render(i, 0, T); analyse("defaults, silence", o, T, 0); free(o); api->destroy_instance(i); }

    puts("\n== 2. MIX SWEEP, sine 440, every other parameter at its module.json default");
    double mixes[] = { 0, 0.0005, 0.001, 0.01, 0.05, 0.1, 0.25, 0.5, 1.0 };
    for (unsigned m = 0; m < sizeof mixes / sizeof *mixes; m++) {
        snprintf(mbuf, sizeof mbuf, "%g", mixes[m]);
        kv_t kv[] = { { "mix", mbuf } };
        void *i = mk(kv, 1); int16_t *o = render(i, 1, T);
        char lab[64]; snprintf(lab, sizeof lab, "mix %g", mixes[m]);
        analyse(lab, o, T, 440); free(o); api->destroy_instance(i);
    }

    puts("\n== 3. MIX SWEEP, sine 440, every effect amount at ZERO (echo/reverb/dynamics/fb all 0)");
    for (unsigned m = 0; m < sizeof mixes / sizeof *mixes; m++) {
        snprintf(mbuf, sizeof mbuf, "%g", mixes[m]);
        void *i = api->create_instance(".", "{}");
        for (int k = 0; ALLZERO_FLOATS[k]; k++) api->set_param(i, ALLZERO_FLOATS[k], "0");
        api->set_param(i, "mix", mbuf);
        int16_t *o = render(i, 1, T);
        char lab[64]; snprintf(lab, sizeof lab, "zeros, mix %g", mixes[m]);
        analyse(lab, o, T, 440); free(o); api->destroy_instance(i);
    }

    /* == 5. EVERY KEY, low vs high: which controls actually change the output */
    {
        static const char *FKEYS[] = {
            "echo_fb","echo_tone","echo_level","reverb","rev_bass","rev_mid",
            "rev_cross","rev_treble","predelay","cutoff","reso",
            "link","sweep_depth","mix","output","s1_amt","s2_amt", 0 };
        static const char *IKEYS[] = {
            "echo_div","pattern","tape","metre_num","metre_den","decoder",
            "filt_type","shape","circuit","pitch_voice","s1_src","s1_dst",
            "s2_src","s2_dst", 0 };
        int k;

        puts("\n== 5. PARAMETER SWEEP: each key low then high, output must differ");

        puts("\n== 5b. GATED KEYS, measured with their gate OPEN");
        {
            /* { key, setup1_k, setup1_v, setup2_k, setup2_v, setup3_k, setup3_v,
             *   low, high }  -- enums swept by NAME, floats by value. */
            static const char *gate[][9] = {
              { "circuit",  "dynamics","0.8",  "circuit","FET",  0,0,  "Off","FET" },
              { "dynamics", "circuit", "FET",  "dynamics","0.8", 0,0,  "0.0","0.8" },
              { "makeup",   "circuit", "FET",  "dynamics","0.8", 0,0,  "-0.5","0.5" },
              { "swing",    "s1_src",  "ClkA", "s1_dst","Cutoff","s1_amt","0.9", "0.0","0.9" },
              { "shape",    "s1_src",  "ClkA", "s1_dst","Cutoff","s1_amt","0.9", "Sine","Square" },
              { "predelay", "reverb",  "0.9",  "reverb_decay","0.9", 0,0,  "0.0","0.9" },
              { "s1_src",   "s1_dst",  "Cutoff","s1_amt","0.9",  0,0,  "None","ClkA" },
              { "s1_dst",   "s1_src",  "ClkA",  "s1_amt","0.9",  0,0,  "None","Cutoff" },
              { "s1_amt",   "s1_src",  "ClkA",  "s1_dst","Cutoff",0,0,  "0.0","0.9" },
              { "s2_src",   "s2_dst",  "Cutoff","s2_amt","0.9",  0,0,  "None","ClkA" },
              { "s2_dst",   "s2_src",  "ClkA",  "s2_amt","0.9",  0,0,  "None","Cutoff" },
              { "s2_amt",   "s2_src",  "ClkA",  "s2_dst","Cutoff",0,0,  "0.0","0.9" },
              { 0,0,0,0,0,0,0,0,0 }
            };
            for (int g = 0; gate[g][0]; g++) {
                int maxd = 0;
                int16_t *keep = NULL;
                for (int lo = 0; lo < 2; lo++) {
                    void *i = api->create_instance(".", "{}");
                    api->set_param(i, "mix", "1.0");
                    api->set_param(i, gate[g][1], gate[g][2]);
                    api->set_param(i, gate[g][3], gate[g][4]);
                    if (gate[g][5]) api->set_param(i, gate[g][5], gate[g][6]);
                    api->set_param(i, gate[g][0], lo ? gate[g][8] : gate[g][7]);
                    int16_t *o = render(i, 1, T);
                    if (lo == 0) { keep = o; continue; }
                    if (keep) for (int j = 0; j < T * 2; j++) {
                        int d = abs(o[j] - keep[j]); if (d > maxd) maxd = d;
                    }
                    free(keep); keep = NULL;
                    free(o); api->destroy_instance(i);
                }
                printf("  %-12s gated   %5d %s\n", gate[g][0], maxd, maxd ? "ok" : "<-- DEAD");
            }
        }

        for (k = 0; FKEYS[k]; k++) {
            void *i = api->create_instance(".", "{}");
            api->set_param(i, "mix", "0.6");
            api->set_param(i, "reverb", "0.5");
            api->set_param(i, "echo_level", "0.6");
            int16_t *lo = render(i, 1, NA);
            double rlo = level_of(lo, NA);
            api->set_param(i, FKEYS[k], "1.0");
            int16_t *hi = render(i, 1, NA);
            double rhi = level_of(hi, NA);
            printf("  %-14s low %.4f  high %.4f  %s\n", FKEYS[k], rlo, rhi,
                   (fabs(rlo - rhi) < 1e-4) ? "<-- DEAD" : "ok");
            free(lo); free(hi);
            api->destroy_instance(i);
        }
        for (k = 0; IKEYS[k]; k++) {
            void *i = api->create_instance(".", "{}");
            api->set_param(i, "mix", "0.6");
            int16_t *lo = render(i, 1, NA);
            double rlo = level_of(lo, NA);
            api->set_param(i, IKEYS[k], "3");
            int16_t *hi = render(i, 1, NA);
            double rhi = level_of(hi, NA);
            printf("  %-14s idx0 %.4f  idx3 %.4f  %s\n", IKEYS[k], rlo, rhi,
                   (fabs(rlo - rhi) < 1e-4) ? "<-- DEAD" : "ok");
            free(lo); free(hi);
            api->destroy_instance(i);
        }
    }

    puts("\n== 4. STAGE ISOLATION at mix 0.5, sine 440: baseline is all amounts zero, then ONE stage on");
    struct { const char *lab; kv_t kv[3]; int n; } st[] = {
        { "baseline (all zero)",       { {0,0} }, 0 },
        { "echo_level 0.8",            { {"echo_level","0.8"} }, 1 },
        { "echo_level 0.8 fb 0.4",     { {"echo_level","0.8"}, {"echo_fb","0.4"} }, 2 },
        { "reverb 0.3",                { {"reverb","0.3"} }, 1 },
        { "reverb 1.0 decay 1.0",      { {"reverb","1"}, {"reverb_decay","1"} }, 2 },
        { "dynamics 0.5",              { {"dynamics","0.5"} }, 1 },
        { "cutoff 1.0",                { {"cutoff","1"} }, 1 },
        { "reso 1.0",                  { {"reso","1"} }, 1 },
    };
    for (unsigned s = 0; s < sizeof st / sizeof *st; s++) {
        void *i = api->create_instance(".", "{}");
        for (int k = 0; ALLZERO_FLOATS[k]; k++) api->set_param(i, ALLZERO_FLOATS[k], "0");
        api->set_param(i, "mix", "0.5");
        for (int j = 0; j < st[s].n; j++) api->set_param(i, st[s].kv[j].k, st[s].kv[j].v);
        int16_t *o = render(i, 1, T); analyse(st[s].lab, o, T, 440); free(o); api->destroy_instance(i);
    }

    puts("\n== 5. PARAMETER LIVENESS: does changing each key change the output at all? (max |diff| in int16 LSB)");
    struct { const char *k, *name, *idx; } pr[] = {
        {"echo_div","1/4","3"}, {"pattern","Rev","1"}, {"tape","+7","3"}, {"metre_num","5","5"}, {"metre_den","4","4"},
        {"swing","0.8","0.8"}, {"output","0.3","0.3"}, {"echo_fb","0.9","0.9"}, {"echo_tone","0.9","0.9"},
        {"echo_level","0.2","0.2"}, {"reverb","0.9","0.9"}, {"reverb_decay","0.9","0.9"}, {"predelay","0.9","0.9"},
        {"width","0.9","0.9"}, {"decoder","Lost","4"}, {"filt_type","GritHP","5"}, {"cutoff","0.2","0.2"},
        {"reso","0.9","0.9"}, {"order","Pre","0"}, {"shape","Square","2"}, {"sweep_depth","0.9","0.9"},
        {"link","0.9","0.9"}, {"dyn_sens","0.9","0.9"}, {"circuit","Tube","2"}, {"dynamics","0.9","0.9"},
        {"makeup","0.9","0.9"}, {"s1_src","Env","4"}, {"s1_dst","Cutoff","1"}, {"s1_amt","0.9","0.9"},
        {"s2_dst","Cutoff","1"}, {"s2_amt","0.9","0.9"},
    };
    const int TL = SR * 4;   /* ring return starts ~1.1 s in; a shorter window gives false DEADs */
    void *i0 = mk(NULL, 0); int16_t *base = render(i0, 2, TL); api->destroy_instance(i0);
    for (unsigned p = 0; p < sizeof pr / sizeof *pr; p++) {
        int d[2];
        for (int mode = 0; mode < 2; mode++) {
            kv_t kv[] = { { pr[p].k, mode ? pr[p].idx : pr[p].name } };
            void *i = mk(kv, 1); int16_t *o = render(i, 2, TL);
            int mx = 0; for (int j = 0; j < TL * 2; j++) { int e = abs(o[j] - base[j]); if (e > mx) mx = e; }
            d[mode] = mx; free(o); api->destroy_instance(i);
        }
        printf("  %-13s name \"%s\": %5d   index \"%s\": %5d  %s\n", pr[p].k, pr[p].name, d[0], pr[p].idx, d[1],
               (d[0] == 0 && d[1] == 0) ? "<-- DEAD" : (d[0] == 0 ? "<-- name ignored" : ""));
    }
    free(base);

    puts("\n== 6. KEYS THAT ONLY ACT IN COMBINATION (max |diff| vs the stated reference, int16 LSB)");
    struct { const char *lab; kv_t ref[3]; int nr; kv_t alt[3]; int na; } pc[] = {
        { "dynamics .9 + circuit Clean  vs  dynamics .9 + circuit Off",
          { {"dynamics","0.9"}, {"circuit","Off"} }, 2, { {"dynamics","0.9"}, {"circuit","Clean"} }, 2 },
        { "circuit Tube  vs  circuit Clean (dynamics .9)",
          { {"dynamics","0.9"}, {"circuit","Clean"} }, 2, { {"dynamics","0.9"}, {"circuit","Tube"} }, 2 },
        { "dynamics .9 makeup .9  vs  makeup .2 (circuit Clean)",
          { {"dynamics","0.9"}, {"circuit","Clean"}, {"makeup","0.2"} }, 3, { {"dynamics","0.9"}, {"circuit","Clean"}, {"makeup","0.9"} }, 3 },
        { "s1 Env -> Cutoff amt .9  vs  amt 0",
          { {"s1_src","Env"}, {"s1_dst","Cutoff"} }, 2, { {"s1_src","Env"}, {"s1_dst","Cutoff"}, {"s1_amt","0.9"} }, 3 },
        { "s1 Env -> Reverb amt .9  vs  amt 0",
          { {"s1_src","Env"}, {"s1_dst","Reverb"} }, 2, { {"s1_src","Env"}, {"s1_dst","Reverb"}, {"s1_amt","0.9"} }, 3 },
        { "s2 S/H -> Cutoff amt .9  vs  amt 0",
          { {"s2_dst","Cutoff"} }, 1, { {"s2_dst","Cutoff"}, {"s2_amt","0.9"} }, 2 },
        { "s1 ClkA -> Cutoff, shape Square  vs  Sine",
          { {"s1_src","ClkA"}, {"s1_dst","Cutoff"}, {"s1_amt","0.9"}, }, 3, { {"s1_src","ClkA"}, {"s1_dst","Cutoff"}, {"s1_amt","0.9"} }, 3 },
    };
    for (unsigned c = 0; c < sizeof pc / sizeof *pc; c++) {
        void *ia = mk(pc[c].ref, pc[c].nr), *ib = mk(pc[c].alt, pc[c].na);
        if (c == 6) api->set_param(ib, "shape", "Square");
        int16_t *a = render(ia, 2, TL), *b = render(ib, 2, TL);
        int mx = 0; for (int j = 0; j < TL * 2; j++) { int e = abs(a[j] - b[j]); if (e > mx) mx = e; }
        printf("  %-58s %6d %s\n", pc[c].lab, mx, mx ? "" : "<-- DEAD");
        free(a); free(b); api->destroy_instance(ia); api->destroy_instance(ib);
    }

    puts("\n== 7. DECODER positions and CLICKS (sine 440; step = largest sample-to-sample jump, clean sine is ~513 LSB)");
    static const char *dec[] = { "Clean","Warm","Worn","Buried","Lost" };
    for (int cfg = 0; cfg < 2; cfg++) {
        for (int d = 0; d < 5; d++) {
            for (int sil = 0; sil < 2; sil++) {
                void *i = api->create_instance(".", "{}");
                if (cfg) for (int k = 0; ALLZERO_FLOATS[k]; k++) api->set_param(i, ALLZERO_FLOATS[k], "0");
                api->set_param(i, "decoder", dec[d]);
                int16_t *o = render(i, sil ? 0 : 1, T);
                int pk = 0, mxstep = 0, nbig = 0, jmax = 0;
                for (int j = T - NA; j < T; j++) {
                    int v = abs(o[j * 2]); if (v > pk) pk = v;
                    if (j > T - NA) { int st = abs(o[j * 2] - o[(j - 1) * 2]); if (st > mxstep) { mxstep = st; jmax = j;
    printf("   STAGE at %d: pre=%d post=%d prev=%d\n", j, o[j*2], o[(j+1)*2], o[(j-1)*2]); } if (st > 1500) nbig++; }
                }
                char lab[80]; snprintf(lab, sizeof lab, "%s decoder %-6s %s", cfg ? "zeros," : "defaults,", dec[d], sil ? "silent" : "sine");
                if (sil) printf("%-38s peak %5d LSB\n", lab, pk);
                else { analyse(lab, o, T, 440); printf("%-38s   max step %5d LSB, steps>1500: %d\n", "", mxstep, nbig); printf("%-38s   at %d  mod-eighth %d  mod-block %d  |", "", jmax, jmax % (int)(SR / 4), jmax % BLK); for (int q = -4; q <= 4; q++) printf(" %d", o[(jmax + q) * 2]); printf("\n"); }
                free(o); api->destroy_instance(i);
            }
        }
    }

    puts("\n== 8. PITCH VOICE ratios (440 Hz in; expect 220 / ~293 / 440 / 660 / 880)");
    {
        static const char *pvnames[] = { "-12", "-7", "1x", "+7", "+12" };
        /* Zero everything except the echo itself: echo_level gates the whole
         * stage, so zeroing it made the previous run measure the dry path. */
        static const char *KEEP[] = { "echo_level", "echo_fb", NULL };
        for (int pvi = 0; pvi < 5; pvi++) {
            void *i = api->create_instance(".", "{}");
            for (int k = 0; ALLZERO_FLOATS[k]; k++) {
                int keep = 0;
                for (int q = 0; KEEP[q]; q++) if (!strcmp(ALLZERO_FLOATS[k], KEEP[q])) keep = 1;
                if (!keep) api->set_param(i, ALLZERO_FLOATS[k], "0");
            }
            api->set_param(i, "echo_level", "0.9");
            api->set_param(i, "echo_fb",    "0.5");
            api->set_param(i, "mix",        "1.0");   /* wet only: hear the repeat */
            api->set_param(i, "speed", pvnames[pvi]);
            int16_t *o = render(i, 1, T);
            int last = 0, zc = 0;
            for (int j = T / 3; j < T; j++) {
                int v = o[j * 2];
                if ((v >= 0) != (last >= 0)) zc++;
                last = v;
            }
            double f = (double)zc * (double)SR / (2.0 * (double)(T - T / 3));
            printf("   pitch_voice %s  %8.1f Hz  (%d zero crossings)\n", pvnames[pvi], f, zc);
            free(o); api->destroy_instance(i);
        }
    }


    puts("\n== 9. PATTERN and ECHO DIVISION, each option against the first");
    {
        /* Wet-only and a long feedback so the repeats are the whole signal:
         * at the default mix the dry path hides every timing change. */
        static const char *pat[] = { "Fwd","Rev","Pend","Step","Stutr" };
        static const char *div[] = { "1/16","1/8","3/16","1/4","3/8","1/2" };
        int16_t *base = NULL;

        puts("  -- pattern (echo_div fixed at 1/4)");
        for (int i = 0; i < 5; i++) {
            void *in = api->create_instance(".", "{}");
            api->set_param(in, "mix", "1.0");
            api->set_param(in, "echo_level", "0.9");
            api->set_param(in, "echo_fb", "0.6");
            api->set_param(in, "echo_div", "1/4");
            api->set_param(in, "pattern", pat[i]);
            int16_t *o = render(in, 1, T);
            if (i == 0) { base = o; } else {
                int maxd = 0;
                for (int j = 0; j < T * 2; j++) {
                    int d = abs(o[j] - base[j]); if (d > maxd) maxd = d;
                }
                printf("   pattern %-6s vs Fwd   %6d %s\n", pat[i], maxd,
                       maxd ? "ok" : "<-- DEAD");
                free(o);
            }
            api->destroy_instance(in);
        }
        if (base) free(base);

        puts("  -- echo_div (pattern fixed at Fwd)");
        for (int i = 0; i < 6; i++) {
            void *in = api->create_instance(".", "{}");
            api->set_param(in, "mix", "1.0");
            api->set_param(in, "echo_level", "0.9");
            api->set_param(in, "echo_fb", "0.6");
            api->set_param(in, "pattern", "Fwd");
            api->set_param(in, "echo_div", div[i]);
            int16_t *o = render(in, 1, T);
            if (i == 0) { base = o; } else {
                int maxd = 0;
                for (int j = 0; j < T * 2; j++) {
                    int d = abs(o[j] - base[j]); if (d > maxd) maxd = d;
                }
                printf("   echo_div %-6s vs 1/16  %6d %s\n", div[i], maxd,
                       maxd ? "ok" : "<-- DEAD");
                free(o);
            }
            api->destroy_instance(in);
        }
        if (base) free(base);
    }


    puts("\n== 10. REMAINING SWEEPS: speed, filter type, decoder, stereo, hiss, reverb");
    {
        struct { const char *key; const char *opts[20]; } tiles[] = {
          { "speed",     { "Stop","33","-12","-7","1x","+7","+12","45","78", 0 } },
          { "filt_type", { "SmoothLP","SmoothBP","SmoothHP","GritLP","GritBP",
                           "GritHP","GritNotch","Hybrid", 0 } },
          { "decoder",   { "Clean","Warm","Worn","Buried","Lost", 0 } },
          { "stereo",    { "Mono","Stereo","Stereo Wide", 0 } },
          { "circuit",   { "Off","Clean","Tube","FET","VCA","Optical","Diode", 0 } },
          { 0, { 0 } }
        };
        for (int t = 0; tiles[t].key; t++) {
            int16_t *base = NULL;
            printf("  -- %s\\n", tiles[t].key);
            for (int i = 0; tiles[t].opts[i]; i++) {
                void *in = api->create_instance(".", "{}");
                api->set_param(in, "mix", "1.0");
                api->set_param(in, "echo_level", "0.9");
                api->set_param(in, "reverb", "0.5");
                api->set_param(in, "dynamics", "0.7");
                api->set_param(in, "cutoff", "0.6");
                api->set_param(in, tiles[t].key, tiles[t].opts[i]);
                int16_t *o = render(in, 1, T);
                if (i == 0) { base = o; }
                else {
                    int maxd = 0;
                    for (int j = 0; j < T * 2; j++) {
                        int d = abs(o[j] - base[j]); if (d > maxd) maxd = d;
                    }
                    printf("     %-11s vs %-11s %6d %s\\n", tiles[t].opts[i], tiles[t].opts[0],
                           maxd, maxd ? "ok" : "<-- DEAD");
                    free(o);
                }
                api->destroy_instance(in);
            }
            if (base) free(base);
        }

        puts("  -- hiss (swept, then held 20 s for NaN/stability)");
        for (int v = 0; v < 2; v++) {
            void *in = api->create_instance(".", "{}");
            api->set_param(in, "mix", "1.0");
            api->set_param(in, "echo_level", "0.9");
            api->set_param(in, "echo_fb", "0.7");
            api->set_param(in, "hiss", v ? "0.9" : "0.0");
            int16_t *o = render(in, 1, T * 6);            /* ~18 s */
            int pk = 0, nan = 0;
            for (int j = 0; j < T * 6 * 2; j++) {
                int a = abs(o[j]); if (a > pk) pk = a;
                if (a > 32000) nan++;
            }
            printf("     hiss %-4s peak %6d  clipped %d %s\\n", v ? "0.9" : "0.0",
                   pk, nan, pk ? "ok" : "<-- SILENT");
            free(o); api->destroy_instance(in);
        }
    }


    puts("\n== 11. FULL PANEL SWEEP: every key, every option, wet-only");
    {
        /* mix 1.0 so nothing hides under the dry path, and every dependent
         * knob set non-zero so gated stages can actually run. */
        struct { const char *key; const char *opts[20]; } tiles[] = {
          { "echo_type", { "0","1","2","3","4","5","6","7","8","9","10","11" } },
          { "pattern",   { "Fwd","Rev","Pend","Step","Stutr", 0 } },
          { "echo_div",  { "1/16","1/8","3/16","1/4","3/8","1/2", 0 } },
          { "speed",     { "Stop","33","-12","-7","1x","+7","+12","45","78", 0 } },
          { "filt_type", { "SmoothLP","SmoothBP","SmoothHP","GritLP","GritBP",
                           "GritHP","GritNotch","Hybrid", 0 } },
          { "decoder",   { "Clean","Warm","Worn","Buried","Lost", 0 } },
          { "stereo",    { "Mono","Stereo","Stereo Wide", 0 } },
          { "circuit",   { "Off","Clean","Tube","FET","VCA","Optical","Diode", 0 } },
          { "s1_src",    { "None","ClkA","ClkB","S/H","Env", 0 } },
            { "s1_dst",    {"None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed", 0} },
          { "s2_dst",    {"None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed", 0} },
          { "s3_dst",    {"None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed", 0} },
          { "s4_dst",    {"None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed", 0} },
          { "s2_src",    { "None","ClkA","ClkB","S/H","Env", 0 } },
          { "s2_dst",    { "None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel",
                           "Reverb","RevMid","Mix","Swing","Output", 0 } },
          { 0, { 0 } }
        };
        for (int t = 0; tiles[t].key; t++) {
            int16_t *base = NULL;
            int dead = 0, live = 0;
            printf("  -- %s\n", tiles[t].key);
            for (int i = 0; tiles[t].opts[i]; i++) {
                void *in = api->create_instance(".", "{}");
                /* everything else up, so a gated stage is open */
                api->set_param(in, "mix", "1.0");
                api->set_param(in, "echo_level", "0.9");
                api->set_param(in, "echo_fb", "0.6");
                api->set_param(in, "reverb", "0.5");
                api->set_param(in, "cutoff", "0.6");
                api->set_param(in, "reso", "0.4");
                api->set_param(in, "link", "0.3");
                api->set_param(in, "dynamics", "0.7");
                                /* complete both matrix slots */
                api->set_param(in, "s1_src", "ClkA");
                api->set_param(in, "s1_dst", "Cutoff");
                api->set_param(in, "s1_amt", "0.8");
                api->set_param(in, "s2_src", "ClkB");
                api->set_param(in, "s2_dst", "Reso");
                api->set_param(in, "s2_amt", "0.8");
                /* the key under test last, so the setup cannot overwrite it */
                api->set_param(in, tiles[t].key, tiles[t].opts[i]);
                int16_t *o = render(in, 1, T);
                if (i == 0) { base = o; }
                else {
                    int maxd = 0, clip = 0;
                    for (int j = 0; j < T * 2; j++) {
                        int d = abs(o[j] - base[j]); if (d > maxd) maxd = d;
                        if (abs(o[j]) > 32000) clip++;
                    }
                    if (maxd) live++; else dead++;
                    printf("     %-11s vs %-11s %6d %s%s\n", tiles[t].opts[i], tiles[t].opts[0],
                           maxd, maxd ? "ok" : "<-- DEAD", clip ? "  CLIP!" : "");
                    free(o);
                }
                api->destroy_instance(in);
            }
            if (base) free(base);
            printf("     live %d  dead %d\n", live, dead);
        }

        puts("  -- long hold: 30 s with everything up, watching for runaway");
        {
            void *in = api->create_instance(".", "{}");
            api->set_param(in, "mix", "1.0");
            api->set_param(in, "echo_level", "0.9");
            api->set_param(in, "echo_fb", "1.0");
            api->set_param(in, "reverb", "0.6");
            api->set_param(in, "dynamics", "0.8");
                        int16_t *o = render(in, 1, T * 10);
            int pk = 0, clip = 0;
            for (int j = 0; j < T * 10 * 2; j++) {
                int a = abs(o[j]); if (a > pk) pk = a;
                if (a > 32000) clip++;
            }
            printf("     peak %6d  clipped %d  %s\n", pk, clip,
                   clip ? "RUNAWAY" : (pk ? "stable" : "SILENT"));
            free(o); api->destroy_instance(in);
        }
    }


    puts("\n== 12. STATE ROUND TRIP: set every enum option, save, restore, compare");
    {
        /* Each enum and the names the manifest declares, in manifest order. */
                        struct { const char *key; const char *opts[20]; } E[] = {
          { "echo_div",  { "1/16","1/8","3/16","1/4","3/8","1/2", 0 } },
          { "pattern",   { "Fwd","Rev","Pend","Step","Stutr", 0 } },
          { "rev_mode",  { "Room","Plate","Hall", 0 } },
          { "filt_type", { "SmoothLP","SmoothBP","SmoothHP","GritLP","GritBP","GritHP","GritNotch","Hybrid", 0 } },
          { "s1_src",    { "None","LFO A","LFO B","Sample & Hold","Envelope Follower", 0 } },
          { "s1_dst",    { "None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed", 0 } },
          { "s2_src",    { "None","LFO A","LFO B","Sample & Hold","Envelope Follower", 0 } },
          { "s2_dst",    { "None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed", 0 } },
          { "s3_src",    { "None","LFO A","LFO B","Sample & Hold","Envelope Follower", 0 } },
          { "s3_dst",    { "None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed", 0 } },
          { "s4_src",    { "None","LFO A","LFO B","Sample & Hold","Envelope Follower", 0 } },
          { "s4_dst",    { "None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed", 0 } },
          { "stereo",    { "Mono","Stereo","Stereo Wide", 0 } },
          { "speed",     { "Stop","33","-12","-7","1x","+7","+12","45","78", 0 } },
          { "echo_type", { "Drum Multi-Tap","Chorus Analog","Flag Sweep","Studio Mod","Reverse Mod","Dark BBD","Twin-Drum","Tube Reel","Multi-Head Tape","Hybrid Cluster","Octave Reverse","Tape Sketchpad","Harmonic Reso", 0 } },
          { 0, { 0 } }
        };
        char state[4096];
        int fails_before = fails;

        /* 1. set every option of every enum by NAME, then read each back */
        for (int e = 0; E[e].key; e++) {
            for (int o = 0; E[e].opts[o]; o++) {
                void *i = api->create_instance(".", "{}");
                api->set_param(i, E[e].key, E[e].opts[o]);
                char got[64] = {0};
                int n = api->get_param(i, E[e].key, got, sizeof got);
                /* the engine answers an enum with its INDEX; compare on that */
                char want[16];
                snprintf(want, sizeof want, "%d", o);
                CHECK(n > 0 && !strcmp(got, want),
                      "%s=%s read back as \"%s\" (want index %s)",
                      E[e].key, E[e].opts[o], got, want);
                api->destroy_instance(i);
            }
        }

        /* 2. full save -> fresh instance -> restore -> every key matches */
        {
            static const kv_t set[] = {
                {"cutoff","0.8"},{"reso","0.6"},{"mix","0.3"},{"stereo","Stereo Wide"},
                {"echo_div","1/4"},{"pattern","Rev"},{"speed","+7"},
                {"rev_mode","Plate"},{"rattle","0.7"},{"filt_type","GritBP"},
                {"s2_src","LFO B"},{"s2_dst","Cutoff"},{"s2_amt","-0.5"},
            };
            void *a = mk(set, sizeof set / sizeof set[0]);
            int n = api->get_param(a, "state", state, sizeof state);
            CHECK(n > 0 && state[0] == '{',
                  "state read returned %d bytes starting \"%c\"", n, n > 0 ? state[0] : '?');
            printf("     state: %.120s%s\n", state, strlen(state) > 120 ? "..." : "");

            void *b = api->create_instance(".", "{}");
            api->set_param(b, "state", state);

            for (unsigned j = 0; j < sizeof set / sizeof set[0]; j++) {
                char ga[64] = {0}, gb[64] = {0};
                api->get_param(a, set[j].k, ga, sizeof ga);
                api->get_param(b, set[j].k, gb, sizeof gb);

                /* Enum keys answer with an INDEX; a value set by NAME and a
                 * value restored from the state blob answer in different
                 * shapes. Normalise both to the index before comparing. */
                for (unsigned e = 0; E[e].key; e++) {
                    if (strcmp(E[e].key, set[j].k)) continue;
                    for (unsigned o = 0; E[e].opts[o]; o++) {
                        if (!strcmp(E[e].opts[o], ga)) snprintf(ga, sizeof ga, "%u", o);
                        if (!strcmp(E[e].opts[o], gb)) snprintf(gb, sizeof gb, "%u", o);
                    }
                    break;
                }
                CHECK(!strcmp(ga, gb), "%s: saved \"%s\" restored as \"%s\"",
                      set[j].k, ga, gb);
            }
            api->destroy_instance(a);
            api->destroy_instance(b);
        }

        /* 3. an index-style blob must restore to the same values */
        {
            void *a = api->create_instance(".", "{}");
            api->set_param(a, "echo_div", "3");
            api->set_param(a, "rev_mode", "2");
            char sa[64] = {0}, sb[64] = {0};
            api->get_param(a, "echo_div", sa, sizeof sa);

            void *b = api->create_instance(".", "{}");
            api->set_param(b, "state", "{\"echo_div\":3,\"rev_mode\":2}");
            api->get_param(b, "echo_div", sb, sizeof sb);
            CHECK(!strcmp(sa, sb), "index blob: echo_div \"%s\" vs \"%s\"", sa, sb);
            api->destroy_instance(a);
            api->destroy_instance(b);
        }

        printf("   round trip: %s (%d checks failed)\n",
               fails == fails_before ? "ok" : "<-- FAIL", fails - fails_before);
    }

    return 0;
}
