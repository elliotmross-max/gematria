# Gematria

A clocked echo, a three-space reverb and a dual filter for Ableton Move, as a
[Schwung](https://github.com/charlesvestal/schwung) audio FX.

**Status: gates 1, 2 and 3 all pass. Parameter locks are untested on hardware.**

**The manual: [PDF](docs/Gematria-manual.pdf) — four pages, with the three illustrations below.**

---

## What it is

Gematria takes the dry signal and sends it through three stages in series, then
blends the result against the dry signal at the end. It is a delay-first effect:
the echo is the instrument, the reverb gives it a room, and the filter shapes
what reaches both. There are four pages of eight knobs, plus a matrix that can
drive any of them from an LFO, a stepped sample and hold, or the level of what
you are playing.

**Mix sets dry against wet. Output stays at full.**

![Signal chain](docs/img/chain.png)

Figure 1. Three stages in series; the modulation matrix reaches all of them.

## The Panel

A page holds eight knobs. That is the host grid, not a limit of the instrument.

![The four pages](docs/img/pages.png)

Figure 2. Each page holds eight controls, as drawn.

| Page | Knobs |
|---|---|
| **Filter** | Filter Type · Cutoff · Resonance · Width · Mix · Mod Source 1 · Mod Target 1 · Mod Depth 1 |
| **Chop** | Echo Division · Echo Type · Pattern · Num · Den · Speed · Mod Source 2 · Mod Target 2 |
| **Space** | Echo Tone · Echo Level · Echo Feedback · Reverb · Reverb Mode · Bass Decay · Mid Decay · Thunder |
| **Matrix** | Mod Depth 2 · Mod Source 3 · Mod Target 3 · Mod Depth 3 · Mod Source 4 · Mod Target 4 · Treble Damp · Mod Depth 4 |

## The Pulse

**Division** sets the repeat spacing against the host tempo: 1/16, 1/8, 3/16,
1/4, 3/8 or 1/2. It is locked to the grid, so there is no tempo knob.

**Pattern** decides what happens to each successive repeat. Fwd plays them in
order, Rev backwards, Pend back and forth, Step takes every other one, Stutr
repeats the same tap in place.

**Num** and **Den** are the cycle length in eighths. Set 7 over 8 and the echo
walks across a 4/4 bar, realigning every second bar. That drift is the point:
the repeats stop agreeing with the bar.

**Speed** runs at 45 for the sharpest repeats, or 33 for the long ones. The five
positions between those two speeds transpose by tape ratio, -12, -7, unity, +7
and +12 semitones, with no continuous drift. The ends are the lathe: pick the
speed the plate was cut at.

**Echo Type** chooses one of thirteen voices, from Drum Multi-Tap through the
BBD and tape emulations to Octave Reverse and Harmonic Reso. A type changes the
tap structure and the feedback path, not just the tone.

**Tone** damps the repeats. **Level** sets how much reaches the output, and
**Feedback** decides how long the tail runs, capped below the stability point so
nothing sustains forever.

## The Chamber

Eight modulated delay lines feed four allpass diffusers. Bass and mids decay
independently, which is the point: a room does not lose its low end at the same
rate as its middle.

| Mode | What it is |
|---|---|
| **Room** | Short, tight, non-commensurate delays. The smallest of the three. |
| **Plate** | Dense and bright, with the longest diffusion. |
| **Hall** | Long delays, dark damping, the biggest space. |

**Bass Decay** and **Mid Decay** are independent. **Treble Damp** is absorption,
down for dark and up for bright. **Thunder** strikes the tank: a metal clang, a
rising tick and a chirp, each with its own pitch drift and a high-pass, so it
rattles rather than rings. It is silent at zero.

## The Loom

Four slots, each one a source, a destination and a bipolar depth.

![The matrix](docs/img/matrix.png)

Figure 3. Four sources, one bipolar depth, fifteen destinations.

**Depth is bipolar**: a negative depth inverts the modulation, which is how a
sweep opens as the LFO falls. **LFO A** and **LFO B** free-run independently,
**Sample and Hold** steps on its own clock, and **Envelope Follower** tracks the
input level.

Aim a slot at Echo Feedback with an envelope source and a shallow depth and the
echo tightens as you play harder, then opens as you back off — a gate running in
the background, with no extra knob.

## First Light

1. Play with the defaults: Mix 0.5, Echo Division 1/8, Reverb 30 per cent.
2. **Pattern** to Pend, **Num** to 5. The echo starts walking against the grid.
3. **Reverb Mode** to Plate, **Thunder** up. Every clock step shakes the tank.
4. Matrix page: **Mod Source 1** to Sample & Hold, **Mod Target 1** to Cutoff, then raise **Mod Depth 1**. The filter steps in rhythm.
5. **Mod Source 1** to Envelope Follower, **Mod Target 1** to Echo Feedback, **Mod Depth 1** about 0.3. The echo tightens as you dig in.

## Rigging

```bash
./build.sh                                   # cross-compile gematria.so in Docker
bash scripts/install.sh                      # staged, atomic install + restart
```

The package is **flat**: `gematria.so`, `module.json` and `help.json` sit at the
top level and extract straight into the module folder. Wrapping them in a
`gematria/` directory and extracting into the parent nests them one level too
deep and the module never loads.

Reboot the Move, then add Gematria to a Signal Chain slot.

## Build and test

```bash
tests/run.sh
python3 tests/section12_state.py build/native/gematria.so
```

Three gates, all passing: every enum option written by name reads back as the
same option; an all-keys state round trip into a fresh instance; and an
index-style blob restoring to the same values, which is the shape Schwung
requires a module to accept for every declared key.

**Note:** `tests/test_gematria.c` needs `static int fails;` and a `CHECK` macro
above `#define SR 44100`, or the harness does not compile.

## Files

```
src/gematria.c                the engine: ring, echo line, filter, matrix
src/gematria.h                engine interface, no host types
src/gematria_reverb.c/.h      the FDN reverb: eight lines, two-band decay
src/gematria_names.h          GENERATED - option tables and int-key list
src/gematria_ui.h             GENERATED - chain_params and ui_hierarchy
src/schwung_gematria.c        the plugin wrapper
src/help.json                 on-device help pages
module.json                   the manifest
pages.json                    which key sits on which page, and in what order
tools/gen.py                  generates the two headers and checks the layout
tools/build_manual.py         rebuilds the manual PDF and its three figures
docs/Gematria-manual.pdf      the manual (four pages)
tests/run.sh                  native build and harness
tests/section12_state.py      the three gates
scripts/build.sh              cross-compile for the Move in Docker
scripts/install.sh            staged, atomic install
vendor/schwung/               the host headers, vendored verbatim
```

## Design notes

### The wrapper owns the boundary

The engine is plain C with no host types. The wrapper includes the host's header
rather than restating the struct, uses designated initializers so a misspelled
field is a compile error and an omitted one stays NULL, and carries a
`_Static_assert` on field order. A module cannot extend that ABI from its own
side.

### The base-value table lives in the instance

A plain `get_param` must answer the **base** value, not the modulated one. While
the matrix drives a parameter the engine holds the driven value, and answering
with that makes the host believe the knob moved, so the wrapper keeps the written
values in a table and answers from it. `<key>:effective` returns the modulated
value for a UI that wants the moving number.

That table is **per instance**, not a file-level static. As a static it was
shared by every instance and `create_instance` cleared it, so building a second
instance wiped the first one's knob values — which is what gate 3 was catching.

### Nothing prints from the audio callback

Every live entry point runs on the SPI callback. `fprintf(stderr, ...)` is a
`write()` syscall even when a debug flag is off, and the symptom is not a glitch
in this module but a dropout across the device. The wrapper contains no
`fprintf` at all.

### Enums report as an index and accept a name

`get_param` answers an enum as its index; `set_param` accepts the index or the
option name. An unknown name is ignored rather than silently becoming index 0 —
`atoi("Cutoff")` is 0, which is NONE on every enum here, and that would turn a
typo into "off".

### Every control needs a page and a reachable setter

Both failures look identical on the panel: a knob that renders and snaps back to
zero. A parameter on no page gets a generic widget; a setter that falls through
its own dispatch never stores. Two faults of exactly this kind were found here —
a clamp of `0..7` against a fifteen-option destination list, and missing int
branches for `rev_mode` and `stereo`.

### The manifest and the headers cannot drift

`pages.json` and `module.json` are the source; `tools/gen.py` writes
`gematria_names.h` and `gematria_ui.h` from them and aborts on an inconsistent
layout — more than eight knobs on a page, a key on two pages, a parameter on no
page, more than 33 parameters. Never hand-edit the generated headers.

## Known open items

- **Parameter locks are untested on hardware.** Automation recording needs the
  module loaded into a slot, unmuted, with the Record arm steady — a host-side
  condition, not something the module can fix.
- **`Stop` and the lathe ends are declared but not yet wired.** The manifest
  offers nine speed positions; the engine's ratio table, clamp and unity test
  were written for five. Selecting a position past the fifth reads beyond the
  table.
- **`transport_run` never goes false.** The platter gate tests `a_hz > 0`,
  which is always true, so the drag is unconditional rather than running only
  while the clock advances.
- **The sections that sweep raw keys still list retired ones** (`swing`,
  `tape`, `circuit`, `order`, `shape`, `pitch_voice`, `link`, `dyn_sens`,
  `dynamics`, `makeup`, `predelay`, `hiss`) and report false `DEAD` lines.

## Credits and licensing

Original code, MIT. No third-party source is copied. Schwung's plugin API
headers are MIT, © Charles Vestal and contributors, and are vendored verbatim in
`vendor/schwung/`.

Thanks to [Schwung](https://github.com/charlesvestal/schwung) for the module
platform and its documentation, and to
[Model-72](https://github.com/sd88me/schwung-model72),
[setBfree for Schwung](https://github.com/pdubucq/schwung-setbfree) and
[Shimwash](https://github.com/twinpowers/schwung-shimwash) for the module layout
conventions followed here.
