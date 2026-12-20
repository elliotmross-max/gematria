# Gematria

A clocked dub delay, a four-space reverb and a dual filter for Ableton Move, as a
[Schwung](https://github.com/charlesvestal/schwung) audio FX. One unit in the
Moongriffin catalog, alongside MOONDS800, DubStarMooniCon and MooniVibe.

**Status: the module builds, loads and passes audio. The reverb is being
revised; see Known open items.**

**The manual: [PDF](docs/Gematria-manual.pdf).**

---

## What it is

Gematria takes the dry signal and sends it through one path — filter, echo,
platter, reverb, LH master sweep, limiter — then blends the result against the
dry signal. It is a delay-first effect: the echo is the instrument, the reverb
gives it a space, and the filter shapes what reaches both. The limiter is the
last element, and its trim is part of the limiting rather than a stage after it.

There are six pages of eight knobs, and a matrix that can drive any of them from
an LFO, a stepped sample and hold, or the level of what you are playing.

**Mix sets dry against wet.**

![Signal chain](docs/img/chain.png)

Figure 1. One path; the modulation matrix reaches every stage.

## The Panel

A page holds eight knobs. That is the host grid, not a limit of the instrument.
48 parameters sit across six pages.

![The pages](docs/img/pages.png)

Figure 2. Each page holds eight controls, as drawn.

| Page | Knobs |
|---|---|
| **The Loom** | Filter Type · Cutoff · Resonance · Order · Shape · Sweep Depth · Mix · Dynamics Src |
| **The Pulse** | Echo Division · Echo Type · Pattern · Interval · Num · Den · Swing · Echo Feedback |
| **The Chamber** | Reverb · Reverb Mode · Bass Decay · Mid Decay · Rev Cross · Treble Damp · Twang · Pre-Delay |
| **The Matrix** | Mod Source 1 · Mod Target 1 · Mod Depth 1 · Mod Source 2 · Mod Target 2 · Mod Depth 2 · Mod Source 3 · Mod Target 3 |
| **The Matrix II** | Mod Depth 3 · Mod Source 4 · Mod Target 4 · Mod Depth 4 · Echo Tone · Echo Level · Crackle · Width |
| **The Amp** | Thunder · Circuit · Dynamics · Makeup · Age · Speed · LH · Output |

## The Loom

One filter, the reference core: a TPT state-variable filter in float with six
modes — LP, HP, BP, Notch, Peak, AP. Cutoff is smoothed in log space and the
coefficients are recomputed only when the cutoff or resonance moves.

**Grit is not a filter shape.** The stages that used to live on the filter type
enum moved to **Circuit**: the filter chooses a shape, the circuit chooses what
is driving it.

**Order** decides whether the filter sits before the echo or after it.
**Sweep Depth** is the filter's own sweep, and **Dynamics Src** is how much the
input level moves the corner.

## The Pulse

**Division** sets the repeat spacing against the host tempo: 1/16, 1/8, 3/16,
1/4, 3/8 or 1/2. It is locked to the grid, so there is no tempo knob.

**Speed and Interval are two axes, not one.** Speed is the machine: Stop, 33,
45, 78. Interval is the note: -12, -7, 0, +7, +12 semitones. Their product is
tape speed.

**Pattern** decides what happens to each successive repeat. Fwd plays them in
order, Rev backwards, Pend back and forth, Step takes every other one, Stutr
repeats the same tap in place.

**Num** and **Den** are the cycle length in eighths. Set 7 over 8 and the echo
walks across a 4/4 bar, realigning every second bar.

**Echo Type** chooses one of thirteen voices, from Drum Multi-Tap through the
BBD and tape emulations to Octave Reverse and Harmonic Reso.

## The Chamber

Eight modulated delay lines feed four allpass diffusers. Bass and mids decay
independently.

| Mode | What it is |
|---|---|
| **Room** | Short, tight, non-commensurate delays. The smallest of the four. |
| **Plate** | Dense and bright, with the longest diffusion. |
| **Hall** | Long delays, dark damping, the biggest space. |
| **Spring** | Intended as a coil rather than a room: a dispersive chain where Twang sets how deep the signal is driven into the dispersion. Not yet voiced correctly — see Known open items. |

**Twang** applies to Spring only. A real spring's character comes from
dispersion — frequencies travel through the coil at different speeds, so an
impulse arrives as a chirp rather than a bloom.

**Bass Decay** and **Mid Decay** are independent. **Rev Cross** moves the
crossover between them, and **Treble Damp** is absorption — down for dark, up
for bright.

**Thunder** strikes the tank. It is a reverb parameter, so **it is silent when
Reverb is at zero**.

## The Matrix

Four slots, each one a source, a destination and a bipolar depth.

![The matrix](docs/img/matrix.png)

Figure 3. Four sources, one bipolar depth, fifteen destinations.

**LFO A** and **LFO B** free-run independently, **Sample and Hold** steps on its
own clock, and **Envelope Follower** tracks the input level. Depth is intended
to be bipolar; see Known open items.

## The Amp

The limiter is the module's exit, and **Output is its trim** — not a stage after
it.

**Circuit** picks the saturation stage: Off, Clean, Tube, FET, VCA, Optical or
Diode. **Dynamics** and **Makeup** set how hard it is pushed and how much level
is restored. **Age** is wear, from Clean to Lost.

**LH** is the master sweep: two filter cores, one lowpass and one highpass,
crossfaded by a single knob between the reverb and the limiter. Noon is open,
full left closes to lowpass, full right to highpass.

## First Light

1. Play with the defaults: Mix 0.5, Echo Division 1/8, Reverb 30 per cent.
2. **Pattern** to Pend, **Num** to 5. The echo starts walking against the grid.
3. **Reverb Mode** to Plate, **Thunder** up.
4. Matrix page: **Mod Source 1** to Sample & Hold, **Mod Target 1** to Cutoff. The filter steps in rhythm.
5. **Speed** to Stop and the platter drags the tape to a halt. Back to 33 and it spins up again.

## Rigging

```bash
bash build.sh                 # cross-compile gematria.so in Docker
bash scripts/install.sh       # staged, atomic install + restart
```

Reboot the Move, then add Gematria to a Signal Chain slot. **Installing is not
the same as being in the chain** — a module installed but not routed through a
slot receives no audio.

## Build and test

```bash
tests/run.sh
python3 tests/section12_state.py build/native/gematria.so
```

## Files

```
src/gematria.c                the engine: ring, echo line, filter, matrix, limiter
src/gematria.h                engine interface, no host types
src/gematria_reverb.c/.h      the FDN reverb: eight lines, two-band decay, spring
src/gematria_names.h          GENERATED - option tables and int-key list
src/gematria_ui.h             GENERATED - chain_params and ui_hierarchy
src/schwung_gematria.c        the plugin wrapper
src/help.json                 on-device help pages
module.json                   the manifest
pages.json                    which key sits on which page
tools/gen.py                  generates the two headers and checks the layout
docs/Gematria-manual.pdf      the manual
tests/                        native build, harness and state gates
scripts/install.sh            staged, atomic install
vendor/schwung/               the host headers, vendored verbatim
```

## Design notes

### The wrapper owns the boundary

The engine is plain C with no host types. The wrapper includes the host's header
rather than restating the struct, uses designated initializers, and carries a
`_Static_assert` on field order.

### The base-value table lives in the instance

A plain `get_param` answers the **base** value, not the modulated one;
`<key>:effective` returns the modulated value. The table is per instance.

### Nothing prints from the audio callback

Every live entry point runs on the SPI callback. The wrapper contains no
`fprintf` at all.

### Every control needs a page and a reachable setter

Both failures look identical on the panel: a knob that renders and writes
nothing. Nine manifest keys are currently in that state — see below.

### The manifest and the headers cannot drift

`pages.json` and `module.json` are the source; `tools/gen.py` writes the
generated headers. Never hand-edit them.

## Known open items

- **Spring does not yet sound like a spring.** The dispersion chain sits in front
  of the tank rather than in a feedback loop, its delays top out under 3 ms where
  a real tank round-trips in 33 to 41 ms, and its allpass coefficients climb to
  0.87, so it reads as a ringing comb. Twang is a dry/wet crossfade, so it can
  only trade level away rather than deepen the chirp.
- **Reverb level.** The tank's input and output gains (`gin`, `OUT_GAIN`) were
  set low enough that Reverb at full was barely audible. A rebalance has been
  built but not yet confirmed on hardware, and the four spaces have not been
  level-matched.
- **Nine keys are declared in the manifest with no setter in the engine** —
  `swing`, `rev_cross`, `s1_amt` through `s4_amt`, `dynamics`, `makeup` and
  `output`. These knobs render and write nothing, so the matrix depths and the
  limiter's trim do not currently work.
- **Parameter locks are untested on hardware.**

## Credits and licensing

Original code, MIT. Schwung's plugin API headers are MIT, © Charles Vestal and
contributors, vendored verbatim in `vendor/schwung/`.

Thanks to [Schwung](https://github.com/charlesvestal/schwung), and to
[Model-72](https://github.com/sd88me/schwung-model72),
[setBfree for Schwung](https://github.com/pdubucq/schwung-setbfree) and
[Shimwash](https://github.com/twinpowers/schwung-shimwash) for the module layout
conventions followed here.
