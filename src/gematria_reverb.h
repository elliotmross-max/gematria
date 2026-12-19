/* gematria_reverb.h -- stereo reverb for Gematria.
 *
 * A feedback delay network (eight modulated delay lines, Householder mixing)
 * with two-band decay, designed from the published description of a late-70s
 * studio reverb: Room / Hall / Plate / Spring spaces, a crossover that gives
 * bass and mids their own decay time, three depths of tank motion, input
 * diffusion, pre-delay, and a variable-fidelity clock. Clean-room: written
 * from that description and from the open FDN literature (Jot; Stautner and
 * Puckette).
 *
 * SPRING is not a room. A spring's line lengths are short and tightly
 * clustered, and the coil is dispersive: highs travel slightly slower than
 * lows, so an impulse arrives as a chirp that climbs rather than as a bloom.
 * The twang control sets how deep the signal is driven into that dispersion.
 *
 * The module is 100% wet. The caller decides how much of it to add.
 * No allocation after gm_rev_create(); safe to call from the audio thread.
 */
#ifndef GEMATRIA_REVERB_H
#define GEMATRIA_REVERB_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct gm_rev gm_rev_t;

/* SPRING is last so every existing index keeps its meaning: 0 Room, 1 Plate,
 * 2 Hall in the module's order, 3 Spring. */
enum { GM_REV_ROOM = 0, GM_REV_HALL, GM_REV_PLATE, GM_REV_SPRING, GM_REV_TYPES };
enum { GM_REV_MOD_OFF = 0, GM_REV_MOD_LOW, GM_REV_MOD_MED, GM_REV_MOD_HIGH, GM_REV_MODS };
enum { GM_REV_HIFI = 0, GM_REV_STANDARD, GM_REV_LOFI, GM_REV_FIDELITIES };

typedef struct {
    int   type;        /* GM_REV_ROOM / HALL / PLATE / SPRING                    */
    float decay;       /* 0..1: mid-band RT60, 0.15 s .. 60 s (exponential)       */
    float low_decay;   /* 0..1: bass RT60 relative to mid, 0.25x .. 4x; 0.5 = equal */
    float cross;       /* 0..1: crossover 0 .. 1700 Hz, ~362 Hz at 0.5 (floored at 20 Hz) */
    float treble;      /* 0..1: high-frequency absorption; 0.5 = the space's own, up = brighter */
    int   mod;         /* GM_REV_MOD_*: tank motion                               */
    float diffusion;   /* 0..1: smear of the initial attack                       */
    float predelay;    /* 0..1: 0 .. 0.5 s                                        */
    float width;       /* 0..1: 0 mono, 0.5 natural, 1 wide                       */
    int   fidelity;    /* GM_REV_HIFI / STANDARD (24 kHz) / LOFI (variable)       */
    float lofi_rate;   /* 0..1: Lofi sample rate 48 kHz .. 2.4 kHz                */
    float twang;       /* 0..1: SPRING only -- depth into the dispersive chain     */
} gm_rev_params_t;

void      gm_rev_params_default(gm_rev_params_t *p);
gm_rev_t *gm_rev_create(float sample_rate);          /* NULL on failure */
void      gm_rev_destroy(gm_rev_t *r);               /* NULL-safe       */
void      gm_rev_reset(gm_rev_t *r);                 /* clears the tank */
void      gm_rev_set(gm_rev_t *r, const gm_rev_params_t *p);   /* call once per block */

/* Wet signal only. in and out may be the same buffers. */
void      gm_rev_process(gm_rev_t *r, const float *inl, const float *inr,
                         float *outl, float *outr, int frames);

#ifdef __cplusplus
}
#endif
#endif
