/* gematria.h -- engine interface for the Gematria audio processor.
 *
 * No host types in this header: the engine is plain C and knows nothing about
 * the plugin ABI. The wrapper (schwung_gematria.c) owns the boundary.
 *
 * SAFETY (this instrument must not crash, overdrive, or run away):
 *   - All buffers are allocated in gematria_create(), which the loader calls
 *     off the audio thread. Nothing allocates in gematria_render().
 *   - Feedback coefficients are hard-capped below the stability point, so
 *     every tail decays to silence. Nothing sustains.
 *   - Howl's pole radius stays below 1 (the original's rule), so its
 *     resonator cannot self-oscillate.
 *   - Each stage soft-clips in place; output is clamped below full scale
 *     before the int16 cast, so full-scale output is unreachable.
 *   - Transposition is confined to four authorised positions: -12, +12, -7,
 *     +7 semitones. There is no continuous pitch drift.
 */

#ifndef GEMATRIA_H
#define GEMATRIA_H

#include <stdint.h>

typedef struct gematria_state_t gematria_state_t;

/* Build / tear down. Both run on the loader thread, never on the callback. */
gematria_state_t *gematria_create(double sample_rate);
void gematria_destroy(gematria_state_t *s);

/* Zero the buffers and reset the clock. Called by the host between loads. */
void gematria_reset(gematria_state_t *s);

/* The host's tempo. Called once when the instance is built; the module uses
 * it instead of a Tempo knob, so the echo locks to the grid. */
void  gematria_set_host_tempo(gematria_state_t *s, double bpm);

/* Parameters: strings in, mirroring the manifest keys. */
void  gematria_set_float(gematria_state_t *s, const char *key, float value);
void  gematria_set_int(gematria_state_t *s, const char *key, int value);
int   gematria_write_effective(gematria_state_t *s, const char *key,
                               char *buf, int buf_len);
int   gematria_write_float(gematria_state_t *s, const char *key,
                           char *buf, int buf_len);
int   gematria_write_int(gematria_state_t *s, const char *key,
                         char *buf, int buf_len);

/* Clock phase, 0..1, for the note emitter. Exposed rather than read from the
 * struct so the adapter never reaches into engine state. */
float gematria_clock_phase(gematria_state_t *s);

/* In-place stereo int16, interleaved, one block. */
void  gematria_render(gematria_state_t *s, int16_t *buf, int frames);

#endif /* GEMATRIA_H */
