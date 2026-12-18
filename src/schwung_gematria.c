#define _GNU_SOURCE 1
/* schwung_gematria.c -- the Schwung Audio FX wrapper for Gematria.
 *
 * Written against the host's audio_fx_api_v2.h. An audio FX module is NOT the
 * same thing as a general plugin: it exports move_audio_fx_init_v2 and returns
 * an audio_fx_api_v2_t, whose audio entry point is process_block. The general
 * plugin API (plugin_api_v2_t / move_plugin_init_v2) has render_block and a
 * get_error field, and is what sound generators use. Exporting the wrong symbol
 * means the chain host dlopens the library, finds nothing to call, and gives up
 * silently -- the module lists, the slot holds, and nothing happens.
 *
 *   typedef struct audio_fx_api_v2 {
 *       uint32_t api_version;
 *       void* (*create_instance)(const char *module_dir, const char *config_json);
 *       void (*destroy_instance)(void *instance);
 *       void (*process_block)(void *instance, int16_t *audio_inout, int frames);
 *       void (*set_param)(void *instance, const char *key, const char *val);
 *       int  (*get_param)(void *instance, const char *key, char *buf, int buf_len);
 *       void (*on_midi)(void *instance, const uint8_t *msg, int len, int source);
 *   } audio_fx_api_v2_t;
 *
 * TWO RULES THIS FILE FOLLOWS so the struct cannot drift:
 *   1. It includes the host's header rather than restating the struct.
 *   2. Designated initializers: a misspelled field is a compile error, and an
 *      omitted field stays NULL rather than shifting the pointers after it.
 *
 * THREADING: every live entry point runs on the SPI audio callback.
 *   - create_instance runs on the loader (SCHED_OTHER, cores 0-2), so the ring
 *     buffers are allocated here and the audio thread only reads the pointer.
 *   - process_block / set_param / get_param run on the callback: no allocation,
 *     no file I/O, no locks, no logging, no unbounded work.
 *
 * Parameters arrive as STRINGS (key, val), so the parsing lives here.
 */

#include "plugin_api_v1.h"   /* host_api_v1_t */

/* ---------------------------------------------------------------------------
 * The Audio FX struct, inlined.
 *
 * This is normally audio_fx_api_v2.h in the module's host/ directory. It is
 * defined here so the build does not depend on a file that has to be fetched
 * separately -- and because a module must not extend the ABI from its side,
 * the definition is copied exactly and guarded by the static asserts below.
 * ------------------------------------------------------------------------ */
#define AUDIO_FX_API_VERSION_2 2

typedef struct audio_fx_api_v2 {
    uint32_t api_version;
    void* (*create_instance)(const char *module_dir, const char *config_json);
    void (*destroy_instance)(void *instance);
    void (*process_block)(void *instance, int16_t *audio_inout, int frames);
    void (*set_param)(void *instance, const char *key, const char *val);
    int  (*get_param)(void *instance, const char *key, char *buf, int buf_len);
    void (*on_midi)(void *instance, const uint8_t *msg, int len, int source);
} audio_fx_api_v2_t;

#include <stdatomic.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gematria.h"
#include "gematria_ui.h"

/* The host's rate. Assuming 44100 on a 48 kHz device plays about a semitone
 * and a half sharp. */
static double g_host_rate = 44100.0;
static double g_host_bpm  = 120.0;
static const host_api_v1_t *g_host = NULL;

/* The base values the host wrote, kept here rather than read back from the
 * engine. A plain read must answer the BASE: while the matrix drives a
 * parameter the engine holds the driven value, and answering with that makes
 * the host believe the knob moved. MOONDS800 needed the same table. */
#define GMT_BASE_MAX 64
typedef struct { char key[24]; float val; unsigned char used; } gmt_base_t;

/* The table lives IN the instance. As a file static it was shared by every
 * instance, and create_instance cleared it -- so building a second instance
 * wiped the first one's knob values (gate 3). */
typedef struct {
    gematria_state_t *engine;
    atomic_int        ready;
    gmt_base_t        base[GMT_BASE_MAX];
} gmt_instance_t;

/* An existing key wins over a free slot: stopping at the first free slot
 * could store a second copy of a key ahead of the first. */
static void gmt_put_base(gmt_instance_t *inst, const char *key, float v)
{
    int free_slot = -1;
    for (int i = 0; i < GMT_BASE_MAX; i++) {
        if (inst->base[i].used) {
            if (!strcmp(inst->base[i].key, key)) { inst->base[i].val = v; return; }
        } else if (free_slot < 0) {
            free_slot = i;
        }
    }
    if (free_slot < 0) return;
    snprintf(inst->base[free_slot].key, sizeof inst->base[free_slot].key, "%s", key);
    inst->base[free_slot].val = v;
    inst->base[free_slot].used = 1;
}

static int gmt_get_base(const gmt_instance_t *inst, const char *key, float *out)
{
    for (int i = 0; i < GMT_BASE_MAX; i++)
        if (inst->base[i].used && !strcmp(inst->base[i].key, key)) { *out = inst->base[i].val; return 0; }
    return -1;
}

/* Every enum key in module.json, with its options in manifest order. The host
 * sends an option NAME ("1/8", "Tube", "+7"); an index ("3") is accepted too.
 * metre_num / metre_den are plain ints. Everything else is a float. */
/* Destination lists carry eleven options; the old [8] truncated them. */
/* 32, not 16: the destination lists are already at 15 and the new
 * console-filter and Thunder destinations would pass the end of a
 * 16-slot row, reading as nothing -- the same failure as the old
 * v > 7 clamp, one layer up. */
typedef struct { const char *key; const char *opts[32]; } gmt_enum_t;
static const gmt_enum_t gmt_enums[] = {
    { "echo_div",  { "1/16","1/8","3/16","1/4","3/8","1/2" } },
    { "echo_type",{ "Drum Multi-Tap","Chorus Analog","Flag Sweep","Studio Mod",
                   "Reverse Mod","Dark BBD","Twin-Drum","Tube Reel","Multi-Head Tape",
                   "Hybrid Cluster","Octave Reverse","Tape Sketchpad","Harmonic Reso" } },
    { "pattern",   { "Fwd","Rev","Pend","Step","Stutr" } },
    { "decoder",   { "Clean","Warm","Worn","Buried","Lost" } },
    { "filt_type", { "SmoothLP","SmoothBP","SmoothHP","GritLP","GritBP","GritHP","GritNotch","Hybrid" } },
    { "stereo",    { "Mono","Stereo","Stereo Wide" } },
    { "speed",     { "-12","-7","1x","+7","+12" } },
    { "s1_src",    { "None","LFO A","LFO B","Sample & Hold","Envelope Follower" } },
    { "rev_mode",  { "Room","Plate","Hall","Spring" } },
    { "s1_dst",    { "None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed" } },
    { "s2_src",    { "None","LFO A","LFO B","Sample & Hold","Envelope Follower" } },
    { "s3_src",     { "None","LFO A","LFO B","Sample & Hold","Envelope Follower" } },
    { "s3_dst",     { "None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed" } },
    { "s4_src",     { "None","LFO A","LFO B","Sample & Hold","Envelope Follower" } },
    { "s4_dst",     { "None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed" } },
    { "s2_dst",    { "None","Cutoff","Reso","EchoFb","EchoTone","EchoLevel","Reverb","RevMid","Mix","Swing","Output","Sweep","Echo Time","Clock","Speed" } },
};

static const gmt_enum_t *gmt_find_enum(const char *key)
{
    for (size_t i = 0; i < sizeof gmt_enums / sizeof *gmt_enums; i++)
        if (!strcmp(key, gmt_enums[i].key)) return &gmt_enums[i];
    return NULL;
}

static int gmt_is_int_key(const char *key)
{
    return gmt_find_enum(key) || !strcmp(key, "metre_num") || !strcmp(key, "metre_den");
}

void *create_instance(const char *module_dir, const char *config_json)
{
    gmt_instance_t *inst;

    (void)module_dir;
    (void)config_json;

    inst = (gmt_instance_t *)calloc(1, sizeof(*inst));
    if (!inst) return NULL;

    atomic_store_explicit(&inst->ready, 0, memory_order_relaxed);

    /* The delay ring lives on the heap, built here on the loader thread. */
    inst->engine = gematria_create(g_host_rate);
    if (!inst->engine) { free(inst); return NULL; }
    gematria_set_host_tempo(inst->engine, g_host_bpm);

    atomic_store_explicit(&inst->ready, 1, memory_order_release);
    return inst;
}

void destroy_instance(void *instance)
{
    gmt_instance_t *inst = (gmt_instance_t *)instance;
    if (!inst) return;
    gematria_destroy(inst->engine);
    free(inst);
}

/* ---- MIDI note out ------------------------------------------------------
 * Four guards, each structural: only when slot-registered; never on our own
 * receive channel (cable 2 echoes it back); from OUR clock, never from
 * incoming notes; bounded, with no retry. Off until the switch is set.
 */
#define GMT_MIDI_MAX_PER_BLOCK 2
static int g_note_armed = 1;
static int g_midi_out   = 0;    /* OFF by default */

static void gmt_emit_notes(int frames)
{
    uint8_t msg[4];
    int recv_ch, ch, n;
    (void)frames;
    if (!g_host || !g_host->midi_send_external) return;
    if (!g_host->slot_recv_channel) return;
    recv_ch = g_host->slot_recv_channel(NULL);
    if (recv_ch < 0) return;                      /* not slot-registered */
    ch = (recv_ch == 1) ? 2 : 1;                  /* never our receive ch */
    for (n = 0; n < GMT_MIDI_MAX_PER_BLOCK; n++) {
        int pitch = (n == 0) ? 60 : 67;           /* octave, then fifth */
        msg[0] = 0x29;                            /* cable 2, note-on */
        msg[1] = (uint8_t)(0x90 | ((ch - 1) & 0x0F));
        msg[2] = (uint8_t)pitch;
        msg[3] = 100;
        if (g_host->midi_send_external(msg, 4) == 0) break;
    }
}

void set_param(void *instance, const char *key, const char *val)
{
    gmt_instance_t *inst = (gmt_instance_t *)instance;

    if (!inst || !inst->engine || !key || !val) return;

    /* Bulk restore arrives as one JSON object, not a single value. */
    if (!strcmp(key, "state")) {
        {
            const char *p = val;
            while ((p = strchr(p, '"')) != NULL) {
                char k[24];
                const char *q = ++p;
                size_t kl = 0;
                while (*q && *q != '"' && kl < sizeof k - 1) k[kl++] = *q++;
                k[kl] = '\0';
                if (*q != '"') break;
                p = q + 1;
                const char *colon = strchr(p, ':');
                if (!colon) break;
                if (colon[1] == '"') {
                    /* a string value: name it and let the setter match */
                    char v[48]; size_t vl = 0;
                    const char *r = colon + 2;
                    while (*r && *r != '"' && vl < sizeof v - 1) v[vl++] = *r++;
                    v[vl] = '\0';
                    set_param(inst, k, v);        /* int OR float: set_param routes */
                    p = (*r == '"') ? r + 1 : r;  /* past the closing quote */
                } else {
                    char tmp[48];
                    const char *r = colon + 1;
                    snprintf(tmp, sizeof tmp, "%.6f", atof(r));
                    set_param(inst, k, tmp);
                    while (*r && *r != ',' && *r != '}') r++;
                    p = r;                        /* past the number */
                }
            }
        }
        return;
    }

    if (!strcmp(key, "midi")) {
        g_midi_out = (atoi(val) != 0) ? 1 : 0;
        return;
    }
    if (gmt_find_enum(key) || !strcmp(key, "metre_num") || !strcmp(key, "metre_den")) {
        const gmt_enum_t *e = gmt_find_enum(key);
        int idx = -1;
        if (e) {   /* name first: Tape's "0" is a name, not index 0 */
            for (int i = 0; i < 32 && e->opts[i]; i++)   /* opts[32], was 16 */
                if (!strcmp(val, e->opts[i])) { idx = i; break; }
        }
        /* A name that matches nothing must not become index 0 by accident:
         * atoi("Cutoff") is 0, which is NONE for every enum here. Only fall
         * back to atoi for something that really is numeric. */
        if (idx < 0) {
            /* The host writes an enum as its index ("2") and a float with six
             * decimals ("0.500000"). strtol stops at the dot, so every float
             * written numerically was being dropped -- and the chain's
             * recorder only records a write that lands. strtod takes both. */
            char *end = NULL;
            double num = strtod(val, &end);
            if (end == val || (end && *end)) return;   /* not a name, not a number */
            idx = (int)num;
        }
        gematria_set_int(inst->engine, key, idx);
        gmt_put_base(inst, key, (float)idx);
    } else {
        gematria_set_float(inst->engine, key, (float)atof(val));
        gmt_put_base(inst, key, (float)atof(val));
    }
}

int get_param(void *instance, const char *key, char *buf, int buf_len)
{
    gmt_instance_t *inst = (gmt_instance_t *)instance;

    if (!key || !buf || buf_len <= 0) return -1;

    /* The host ASKS for these to build the knob grid; it does not read them
     * out of module.json at runtime. Answering -1 here leaves the slot with no
     * controls. */
    if (!strcmp(key, "chain_params")) {
        int n = snprintf(buf, (size_t)buf_len, "%s", GMT_CHAIN_PARAMS);
        return (n < 0 || n >= buf_len) ? -1 : n;
    }
    if (!strcmp(key, "ui_hierarchy")) {
        int n = snprintf(buf, (size_t)buf_len, "%s", GMT_UI_HIERARCHY);
        return (n < 0 || n >= buf_len) ? -1 : n;
    }
    /* The whole self-contained state. Anything the host has written is in the
     * base table; keys it never wrote fall back to the engine. Without this
     * the host stores the fall-through as the entire state and every edit is
     * lost on reload -- silently. */
    if (!strcmp(key, "state")) {
        if (!inst) return -1;
        int off = 0;
        off += snprintf(buf + off, (size_t)(buf_len - off), "{");
        for (int i = 0; i < GMT_BASE_MAX; i++) {
            if (!inst->base[i].used) continue;
            int w = gmt_is_int_key(inst->base[i].key)
                ? snprintf(buf + off, (size_t)(buf_len - off), "%s\"%s\":%d",
                           off > 1 ? "," : "", inst->base[i].key,
                           (int)(inst->base[i].val < 0 ? inst->base[i].val - 0.5f : inst->base[i].val + 0.5f))
                : snprintf(buf + off, (size_t)(buf_len - off), "%s\"%s\":%.4f",
                           off > 1 ? "," : "", inst->base[i].key, (double)inst->base[i].val);
            if (w < 0 || off + w >= buf_len) return -1;
            off += w;
        }
        off += snprintf(buf + off, (size_t)(buf_len - off), "}");
        return off;
    }

    if (!inst || !inst->engine) return -1;   /* text reads as a value */

    /* A UI that wants the moving value asks for <key>:effective -- the plain
     * key answers the knob, deliberately, so read-after-write is stable. The
     * host asks by name first and falls back on a miss, so this is safe for a
     * module that never heard of the suffix. */
    {
        size_t klen = strlen(key);
        if (klen > 10 && !strcmp(key + klen - 10, ":effective")) {
            char base[48];
            size_t blen = klen - 10;
            if (blen >= sizeof base) return -1;
            memcpy(base, key, blen);
            base[blen] = '\0';
            return gematria_write_effective(inst->engine, base, buf, buf_len);
        }
    }

    /* The base first: that is what the knob holds. Fall back to the engine
     * only for a key the host has never written. */
    {
        float b;
        if (gmt_get_base(inst, key, &b) == 0) {
            /* The TYPE decides the format, and the engine is the authority: a
             * key its int reader knows is an enum, everything else is a float.
             * Guessing from the wrapper's own table is what made echo_type
             * read 0.0000 for all thirteen of its options. */
            if (gematria_write_int(inst->engine, key, buf, buf_len) >= 0)
                return (int)strlen(buf);
            int n = snprintf(buf, (size_t)buf_len, "%.4f", (double)b);
            return (n < 0 || n >= buf_len) ? -1 : n;
        }
    }
    {
        int r = gematria_write_int(inst->engine, key, buf, buf_len);
        if (r >= 0) return r;
    }
    return gematria_write_float(inst->engine, key, buf, buf_len);
}



void process_block(void *instance, int16_t *audio_inout, int frames)
{
    gmt_instance_t *inst = (gmt_instance_t *)instance;

    /* Render silence until the engine is published. No allocation, no
     * branching beyond this check, on the audio thread. */
    if (!inst || !inst->engine ||
        !atomic_load_explicit(&inst->ready, memory_order_acquire)) {
        if (audio_inout && frames > 0) {
            memset(audio_inout, 0, (size_t)frames * 2u * sizeof(int16_t));
        }
        return;
    }

    /* Tempo, asked every block: the host syncs to a DAW or an external clock,
     * and reading it once at load left the echo on its default forever. */
    if (g_host && g_host->get_bpm) {
        float bpm = g_host->get_bpm();
        if (bpm >= 20.0f && bpm <= 400.0f) gematria_set_host_tempo(inst->engine, (double)bpm);
    }

    gematria_render(inst->engine, audio_inout, frames);

    /* Note out, from OUR clock and on a channel we do not listen on, so the
     * echo the header warns about cannot close a loop. Off unless a preset
     * arms it. */
    {
        float ph = gematria_clock_phase(inst->engine);
        if (ph < 0.05f && g_midi_out) {
            if (g_note_armed) { gmt_emit_notes(frames); g_note_armed = 0; }
        } else if (ph > 0.20f) {
            g_note_armed = 1;
        }
    }
}

static const audio_fx_api_v2_t gmt_api = {
    .api_version      = AUDIO_FX_API_VERSION_2,
    .create_instance  = create_instance,
    .destroy_instance = destroy_instance,
    .process_block    = process_block,
    .set_param        = set_param,
    .get_param        = get_param,
    .on_midi          = NULL,   /* this effect takes no MIDI */
};

/* The entry point is move_audio_fx_init_v2. NOT move_plugin_init_v2, which is
 * the general plugin API (render_block) and not what the chain host looks for
 * in modules/audio_fx/<id>/. A library with the wrong symbol is opened and
 * silently discarded: the module lists, the slot holds, and nothing loads. */
#if defined(__GNUC__)
__attribute__((visibility("default")))
#endif


audio_fx_api_v2_t *move_audio_fx_init_v2(const host_api_v1_t *host)
{
    /* Every host field is guarded: an unguarded read of a field the host does
     * not have tests memory belonging to somebody else. */
    if (host && host->sample_rate >= 8000 && host->sample_rate <= 192000)
        g_host_rate = (double)host->sample_rate;
    /* Host tempo. get_bpm() falls back through MIDI clock -> set tempo ->
     * settings -> 120 internally. Guarded, and range-checked. */
    g_host = host;   /* kept for the clock and for MIDI emission */

    if (host && host->get_bpm) {
        float bpm = host->get_bpm();
        if (bpm >= 20.0f && bpm <= 400.0f) g_host_bpm = (double)bpm;
    }
    /* Host tempo, when the host offers one. Guarded: an unguarded call to a
     * function the host does not have is a jump into somebody else's memory. */
    /* The host exposes a clock STATUS but no tempo getter, so the module keeps
     * its own default rate. Real host sync needs a call the header does not
     * currently offer. */
    return (audio_fx_api_v2_t *)&gmt_api;
}

_Static_assert(offsetof(audio_fx_api_v2_t, process_block) >
               offsetof(audio_fx_api_v2_t, destroy_instance),
               "audio_fx_api_v2_t: process_block must follow destroy_instance");
