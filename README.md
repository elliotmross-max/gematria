# Gematria

A clocked echo, a four-mode reverb and a dual filter for Ableton Move, as a
[Schwung](https://github.com/charlesvestal/schwung) audio FX.

**Status: gates 1, 2 and 3 all pass. Parameter locks are untested on hardware.**

**Read the manual: [docs/gematria-manual.pdf](docs/gematria-manual.pdf)** — 8 pages,
with the signal-chain and modulation-matrix diagrams.

---

## What it is

Gematria takes the dry signal and sends it through three stages in series:

```
   in ──► FILTER ──► ECHO ──► REVERB ──► mix ──► out
            ▲          ▲         ▲
            └──────────┴─────────┘
              modulation matrix (4 slots)
```

- **Filter** — one stereo filter with eight characters, a cutoff, a resonance
  and three widths. The grit characters add saturation inside the feedback
  path, so the resonance bites differently from the smooth ones.
- **Echo** — a real clocked delay line with thirteen voices, six divisions, a
  metre and five patterns. It is locked to the host's tempo, so the repeats sit
  on the grid without a tempo knob.
- **Reverb** — a feedback delay network: eight modulated lines into four
  allpass diffusers. Room, Plate, Hall and Spring. Bass and mids decay
  independently, which is the point of the design — a room does not lose its
  low end at the same rate as its middle.
- **Matrix** — four slots, each a source, a destination and a bipolar depth.

**Mix sets dry against wet. Output stays at full.** There is no output knob to
turn down when you want the effect loud.

## The four pages

A page holds eight knobs. That is the host grid, not a limit of the
instrument.

| Page | Knobs |
|---|---|
| **Filter** | Filter Type · Cutoff · Resonance · Filter · Mix · Mod Source · Mod Target · Mod Depth |
| **Chop** | Echo Division · Echo Type · Pattern · Metre Numerator · Metre Denominator · Speed · Mod Source 2 · Mod Target 2 |
| **Space** | Echo Tone · Echo Level · Echo Feedback · Reverb · Reverb Mode · Bass Decay · Mid Decay · Tank Rattle |
| **Matrix** | Mod Depth 2 · Mod Source 3 · Mod Target 3 · Mod Depth 3 · Mod Source 4 · Mod Target 4 · Treble Damp · Mod Depth 4 |

Thirty-two parameters across four pages, every one of them reachable.

## The echo

**Division** sets the repeat spacing against the host tempo: 1/16, 1/8, 3/16,
1/4, 3/8 or 1/2.

**Pattern** decides what happens to each successive repeat. Fwd plays them in
order, Rev backwards, Pend back and forth, Step takes every other one, Stutr
repeats the same tap in place.

**Metre Numerator** and **Metre Denominator** are the cycle length in eighths.
Set 7 and 8 and the echo walks across a 4/4 bar, realigning every second bar.
That is what makes the echo drift rather than sit still.

**Speed** transposes in five authorised positions: -12, -7, unity, +7, +12
semitones. There is no continuous pitch drift — the ratio table is the only
pitch authority in the engine.

**Echo Type** chooses the voice, from Drum Multi-Tap through the BBD and tape
emulations to Octave Reverse and Harmonic Reso. A type changes the tap
structure, the filtering and the feedback path, not just the tone.

**Tone** damps the repeats. **Level** sets how much echo reaches the output.
**Feedback** decides how long the tail runs; it is capped below the stability
point, so nothing sustains forever.

## The reverb

| Mode | What it is |
|---|---|
| **Room** | Short, tight, non-commensurate delays. The smallest of the four. |
| **Plate** | Dense and bright, with the longest diffusion. |
| **Hall** | Long delays, dark damping, the biggest space. |
| **Spring** | Adds a physical tank rattle on every clock step: a metal tick, a spring chirp and a chassis thump, each with its own pitch drift and high-pass filtering. |

**Bass Decay** and **Mid Decay** are independent, so the low end can outlast
the middle or the other way round. **Treble Damp** is high-frequency
absorption: down for a dark space, up for a bright one. **Tank Rattle** sets
how hard Spring is shaken.

## The matrix

Four slots. Each one is a source, a destination and a depth.

```mermaid
flowchart LR
  subgraph SRC[Sources]
    A[LFO A]
    B[LFO B]
    H[Sample and Hold]
    E[Envelope Follower]
  end
  subgraph DST[Destinations]
    C[Cutoff]
    R[Resonance]
    F[Echo Feedback]
    T[Echo Tone]
    L[Echo Level]
    V[Reverb]
    M[Rev Mid]
    X[Mix]
    W[Swing]
    O[Output]
    P[Sweep]
  end
  A & B & H & E --> SLOT[Depth, bipolar]
  SLOT --> C & R & F & T & L & V & M & X & W & O & P
```

The destinations drawn are the ones the engine sums. The full list on each
slot runs to fifteen entries and also includes Echo Time, Clock and Speed.

**Depth is bipolar.** A negative depth inverts the modulation, which is how
you get a sweep that opens when the LFO falls.

Two things worth knowing about the sources. **LFO A** and **LFO B** are
free-running and independent of each other. **Sample and Hold** steps on its
own clock, which gives a stepped movement rather than a smooth one.
**Envelope Follower** tracks the input level, so a slot aimed at Echo Feedback
tightens as you play harder — a gate that runs in the background with no extra
knob.

## First five minutes

1. Play something with the defaults. Mix is at 0.5, echo at 1/8, reverb at 30%.
2. Turn **Pattern** to Pend and **Metre Numerator** to 5. The echo starts
   walking against the grid.
3. Set **Reverb Mode** to Spring and turn **Tank Rattle** up. Every clock step
   shakes the tank.
4. On the Matrix page set **Mod Source** to Sample & Hold and **Mod Target** to
   Cutoff, then bring **Mod Depth** up. The filter steps in rhythm.
5. Set **Mod Source** to Envelope Follower, **Mod Target** to Echo Feedback and
   **Mod Depth** to about 0.3. The echo tightens as you dig in.

## Installing on Move

```bash
./build.sh                                   # cross-compile gematria.so in Docker
bash scripts/install.sh                      # staged, atomic install + restart
```

Or by hand:

```bash
scp dist/gematria-module.tar.gz ableton@move.local:/tmp/
ssh ableton@move.local 'tar xzf /tmp/gematria-module.tar.gz \
  -C /data/UserData/schwung/modules/audio_fx/gematria'
```

The package is **flat**: `gematria.so`, `module.json` and `help.json` sit at
the top level and extract straight into the module folder. Wrapping them in a
`gematria/` directory and extracting into the parent nests them one level too
deep and the module never loads.

Reboot the Move, then add Gematria to a Signal Chain slot.

## Build and test

Needs only a C compiler. No Schwung checkout, no device:

```bash
tests/run.sh
```

It builds the module natively, then dlopens it and drives
`create_instance` / `set_param` / `process_block` exactly as the chain host
does. On top of that:

```bash
python3 tests/section12_state.py build/native/gematria.so
```

Three gates, all passing: every enum option written by name reads back as the
same option; an all-keys state round trip into a fresh instance; and an
index-style blob restoring to the same values, which is the shape Schwung
requires a module to accept for every declared key.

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
tools/build_manual.py         rebuilds the manual PDF and its two figures
docs/gematria-manual.pdf      the manual (8 pages)
tests/run.sh                  native build and harness
tests/section12_state.py      the three gates
scripts/build.sh              cross-compile for the Move in Docker
scripts/install.sh            staged, atomic install
vendor/schwung/               the host headers, vendored verbatim
```

## Design notes

### The wrapper owns the boundary

The engine is plain C with no host types. The wrapper includes the host's
header rather than restating the struct, uses designated initializers so a
misspelled field is a compile error and an omitted one stays NULL, and carries
a `_Static_assert` on field order. A module cannot extend that ABI from its own
side.

### The base-value table lives in the instance

A plain `get_param` must answer the **base** value, not the modulated one.
While the matrix drives a parameter the engine holds the driven value, and
answering with that makes the host believe the knob moved, so the wrapper keeps
the written values in a table and answers from it. `<key>:effective` returns
the modulated value for a UI that wants the moving number.

That table is **per instance**, not a file-level static. As a static it was
shared by every instance and `create_instance` cleared it, so building a second
instance wiped the first one's knob values — which is what gate 3 was catching.

### Nothing prints from the audio callback

Every live entry point runs on the SPI callback. `fprintf(stderr, ...)` is a
`write()` syscall even when a debug flag is off, and the symptom is not a
glitch in this module but a dropout across the device. The wrapper contains no
`fprintf` at all.

### Enums report as an index and accept a name

`get_param` answers an enum as its index; `set_param` accepts the index or the
option name. An unknown name is ignored rather than silently becoming index 0 —
`atoi("Cutoff")` is 0, which is NONE on every enum here, and that would turn a
typo into "off".

### Every control needs a page and a reachable setter

Both failures look identical on the panel: a knob that renders and snaps back
to zero. A parameter on no page gets a generic widget; a setter that falls
through its own dispatch never stores. Two faults of exactly this kind were
found here — a clamp of `0..7` against a fifteen-option destination list, and
missing int branches for `rev_mode` and `stereo`.

### The manifest and the headers cannot drift

`pages.json` and `module.json` are the source; `tools/gen.py` writes
`gematria_names.h` and `gematria_ui.h` from them and aborts on an inconsistent
layout — more than eight knobs on a page, a key on two pages, a parameter on no
page, more than 33 parameters. Never hand-edit the generated headers.

### Selections and clock

The echo is locked to the host tempo through `get_bpm` / `get_beat_position`.
The engine works in float stereo and knows nothing about the host; the wrapper
clips and converts to interleaved int16 once, at the boundary.

## Known open items

- **Parameter locks are untested on hardware.** Automation recording needs the
  module loaded into a slot, unmuted, with the Record arm steady — a host-side
  condition, not something the module can fix.
- **`tools/build_manual.py` on `main` carries a syntax error** from a bad
  transcription; the working version produces the committed PDF.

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
