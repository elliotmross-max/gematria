# Gematria

A clocked dub delay for Ableton Move. An echo engine called **Spool**, a
three-space reverb and a seven-type resonant filter, locked to the host tempo
so every repeat lands on the grid.

**38 parameters · five pages · seven filter types · v0.7.0**

## Signal path

```
in ──▶ Filter (Pre) ──▶ Spool ──▶ Reverb ──▶ Filter (Post) ──▶ out
            ▲                                      ▲
            └──── Order picks which end ───────────┘
```

**Pre** puts the filter first, so it shapes what feeds the echo. **Post** puts
it last, where it colours the whole wet result and behaves like a master
filter — the position it wants when Gematria sits on a master track.

## Pages

| Page | Controls |
|---|---|
| Filter | Type, Cutoff, Resonance, Order, Shape, Sweep Depth, Width, Mix |
| The Pulse | Division, Type, Pattern, Interval, Feedback, Tone, Level, Swing |
| The Chamber | Reverb, Mode, Bass, Mid, Cross, Treble, Pre-Delay |
| The Matrix | Numerator, Denominator, slots 1–2 |
| The Matrix II | slots 3–4, Width Link |

## The filter

Seven types sharing one exponential cutoff range, about 20 Hz to 20 kHz:

**LP · HP · BP · Notch · Peak · Allpass · Ladder**

The first six are a TPT state-variable core. **Ladder** is an ARP 4012 — four
poles with a saturated feedback path, the circuit at the centre of the ARP
patent suit. It is the one that thickens: it loses up to about 30% of its
passband as resonance rises, which is most of why it bites rather than
pretties, and it rings hard — nearly self-oscillating — at the top of the
Resonance knob.

It also rolls off well below its nominal cutoff. Wide open with no resonance,
the corner sits near 2.3 kHz rather than at the top of the band. That is the
DS800 tuning, not a fault; the cutoff knob still covers the full range on the
other six types.

## Spool

The echo's delay time is musical. **Division** picks a note value against the
host tempo, and **Metre** decides how long the pattern cycle runs before it
repeats. **Pattern** is how the taps are read: Fwd, Rev, Pend, Step, Stutr.

**Interval** sets the tape ratio in octaves and fifths — −12, −7, 0, +7, +12 —
and moves two things at once the way one capstan does: the pitch of the repeats
and the gap between them. Turning it while the echo runs drags the pitch over
roughly a sixth of a second rather than stepping. That drag is the spooling
sound the engine is named for.

**Thirteen echo types**, each named for the machine its behaviour comes from:
the Binson Echorec's four heads around a wire drum, the RE-301's chorus, the
RE-201's floating tape, the Echoplex's Sound-on-Sound, bucket-brigade delay,
and the self-oscillation that tape saturation allows where a clean digital
delay would just clip.

## The reverb

Room, Plate or Hall, with the decay shaped per band: **Bass Decay**, **Mid
Decay** and **Treble Damp** each work on their part of the tail, so a long low
tail and a short bright one can coexist. **Rev Cross** spreads the tail across
the stereo field. **Pre-Delay** holds the reverb back from the dry signal.

There is no spring mode and no tank rattle. Room, Plate and Hall are the three
spaces.

## Modulation

Four slots, each a source, a destination and a bipolar depth. Sources are LFO
A, LFO B, Sample & Hold and the Envelope Follower; destinations include Cutoff,
Reso, EchoTone, Reverb, RevMid, Sweep, Echo Time and Clock. A negative depth
inverts the source.

The two LFOs run free against the host clock and are reshaped by one shared
**Shape** control — there are no separate rate knobs, because the rate is the
clock.

**Width Link** acts on the stereo width of the whole wet path.

## Building

```sh
python3 tools/gen.py     # regenerates the UI header from module.json + pages.json
bash build.sh            # cross-compiles gematria.so in Docker
bash scripts/install.sh  # copies the tarball to the Move
```

`build.sh` cross-compiles for aarch64, so it needs Docker. Check its exit code
rather than piping it through `tail` — a pipe hides the failure and the install
step then puts the previous build back on the device.

## Licence

MIT · Moongriffin
