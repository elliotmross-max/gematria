# Reverb replacement: integration guide

The old `gm_reverb` (a Freeverb-style six-comb design with one decay for the whole spectrum) is replaced by a self-contained module, `src/gematria_reverb.{h,c}`, built from the Chase Bliss CXM 1978 description. It was developed and measured **on its own**, then wired into a **scratch copy of an older engine** to prove the interface fits. It has **not** been merged into the current tree, because that tree was not available. Get a fresh zip and the hash first (`md5 -q src/gematria.c`), then follow this guide.

## What is in the module

A stereo feedback delay network: eight modulated delay lines, Householder mixing, per-line two-band absorption.

| CXM feature | In the module | Exposed as a knob? |
|---|---|---|
| Crossover decay, bass and mids independent | Exact digital allpass crossover; each band has its own RT60 | `rev_bass`, `rev_mid`, `rev_cross` |
| Cross spans 0 to 1700 Hz, about 362 Hz at centre | `1700 * x^2.23`, floored at 20 Hz | `rev_cross` |
| Treble (high-frequency absorption) | Damping corner moved up to 4x or down to 1/4 of the space's own | `rev_treble` |
| Pre-delay | 0 to 0.5 s, glides when moved | `predelay` |
| Type: Room, Hall, Plate | Three delay-length sets with their own damping | Fixed to Hall |
| Diffusion | Four-stage input allpass, crossfaded so 0 means no smear | Fixed at 0.6 |
| Tank Mod: Low, Med, High | Delay modulation; High adds a rotating-speaker amplitude swirl | Fixed to Low |
| Variable fidelity (Hifi, Standard 24 kHz, Lofi 48 kHz to 2.4 kHz) | Sample-and-hold at the chosen clock | Fixed to Hifi |

Not implemented: the CXM's "sparse mode" easter egg, 16-bit rounding (inaudible, about -98 dB, and left out on purpose), and the fidelity-linked pre-delay lengths.

## Measured (host build, not on the Move)

| Check | Result |
|---|---|
| Silent input | Exactly 0 output, every type and mod mode |
| Mid-band decay, decay=0.5 (target 3.00 s) | Room 3.00, Hall 2.99, Plate 3.00 s; same at 44.1 kHz |
| Bass decay at x0.5, x1, x2 (targets 1.5, 3.0, 6.0 s) | 1.56 to 1.69, 2.9 to 3.2, 5.2 to 5.8 s |
| Treble sweep (Hall) | High band 0.57 s at 0, 1.21 s at 0.5, 2.65 s at 1.0; mids unchanged |
| Return level vs decay (white noise) | 0.5x to 1.2x of input across 0.15 s to 60 s decay |
| Worst case (full-scale noise, 60 s decay, bass x4) | Stable, no NaN, peak 7.96 |
| Clicks | Type change step 0.017 (settled 0.005); sweeping all controls 0.027; High to Off 0.010 |
| Sanitizers (address + undefined, leaks on) | Clean |
| `-Ofast` (the production flag) | All checks pass |
| CPU | 1.4 to 2.5% of one core on an x86 desktop. **Not measured on the Move; its CPU is slower.** |

Not verified: how it sounds on the Move, and Move CPU cost.

## Integration edits (all verified compiling and passing in the scratch copy)

The full change is in `reverb-engine-edits-REFERENCE.diff`. It is written against an **older** engine and will not apply to the current tree, so treat it as a reference and redo the edits by hand. They are small:

1. **Include and state.** Add `#include "gematria_reverb.h"`. In the state struct add `gm_rev_t *rev; float p_rev_bass, p_rev_cross, p_rev_treble; float rv_wet_prev;`.
2. **Create.** `s->rev = gm_rev_create(s->sr);` (free the state and return NULL if it fails). Defaults: `p_rev_bass = p_rev_cross = p_rev_treble = 0.5f`.
3. **Destroy and reset.** `gm_rev_destroy(s->rev);` in destroy. `gm_rev_reset(s->rev); s->rv_wet_prev = 0.0f;` in reset.
4. **Keys.** In the float setter: `rev_mid` takes over `reverb_decay`'s field (`p_reverb_decay`); add `rev_bass`, `rev_cross`, `rev_treble`. Mirror them in `get_param`. The wrapper needs no change; these are plain floats.
5. **Replace `gm_reverb`.** Fill a `gm_rev_params_t` from the knobs every block, call `gm_rev_set` then `gm_rev_process` into scratch buffers, and add the wet signal in with the Reverb amount ramped across the block. The module runs **always**, so turning Reverb down fades the tail instead of cutting it. The reverb is now additive (a return level), not the old crossfade.
6. **Build lists.** Add `src/gematria_reverb.c` to `build.sh`'s source list and to `tests/run.sh`.
7. **Delete the old reverb's state and allocations.** The twelve comb and allpass buffers (`comb_l/r`, `ap_l/r` and their length, index and filter-state fields), `rv_fb`, `rv_damp`, `rv_mix`, and the allocation block in create. **The scratch copy left these in place, unused, so it still allocated and leaked them. Do not copy that.**

Fixed values passed from the engine: Hall, diffusion 0.6, tank mod Low, Hifi, width 0.5. Change those in one place if you later expose them.

The modulation matrix destination `RV_DECAY` now drives `rev_mid`; `REVERB` drives the amount. Nothing in the matrix reaches bass, cross or treble.

## Decisions you need to make

1. **The Space page has to be recounted.** The agreed set is `echo_fb`, `echo_tone`, `echo_level`, `reverb`, `rev_bass`, `rev_mid`, `rev_cross`, `rev_treble`, `predelay`, plus Age: **ten knobs on an eight-knob page.** Options: move Age (or Echo Tone) to another page, using a slot freed from the dead controls (`swing`, `shape`, `sweep_depth`, `link`, `dyn_sens`); or split the reverb onto its own page. Check how many pages Schwung allows before choosing.
2. **Where should Type, Diffusion, Tank Mod and Fidelity live?** They are in the module but not on knobs. Tying Age to Fidelity (Clean and Warm to Hifi, Worn and Buried to Standard, Lost to Lofi) is a natural fit and costs no knob.
3. **Presets.** Rename `reverb_decay` to `rev_mid`, add `rev_bass`, `rev_cross` and `rev_treble` at 0.5, and drop `width`. A preset's reverb character will change; the old comb tails are gone.
4. **Reverb is now additive.** At high Reverb values the wet signal adds to the signal rather than replacing it. If the old crossfade feel is preferred, say so.

## Tests to add

`tests/test_reverb.c` is standalone:

```
cc -O1 -g -Wall -Wextra -fsanitize=address,undefined -Isrc -o /tmp/t tests/test_reverb.c src/gematria_reverb.c -lm && /tmp/t
```

Add this to `tests/test_gematria.c` as a final section (after the existing ones) to check the engine wiring: for each of `reverb`, `rev_mid`, `rev_bass`, `rev_cross`, `rev_treble`, `predelay`, render twice (with `mix`=1, `echo_level`=0, `reverb`=0.6) at a low and a high value and require the output to differ; and require silent input to give silent output with `reverb`=1 and `rev_mid`=0.9. In the scratch copy all six differ and silence holds.

## Not done / known

- No listening test. Decay time and level are measured, not heard.
- Pre-delay glides when moved (a short pitch effect), which is intended to avoid clicks.
- `gematria_destroy` still frees only part of the engine's buffers (the leak in the existing handoff). The new module frees all of its own memory.
- Once step 7 is done the old comb and allpass buffers no longer exist, so their leak is gone. The echo-buffer leak in `gematria_destroy` is separate and remains until you free `echo_l` and `echo_r` there.
