# Gematria Manual

The manual is [gematria-manual.pdf](gematria-manual.pdf) — four pages, built from
`tools/build_manual.py`.

Rebuild it with:

```bash
python3 tools/build_manual.py
soffice --headless --convert-to pdf --outdir docs docs/Gematria-manual.docx
```

The generator reads `module.json` (for the control names it narrates), `pages.json`
and the plates in `docs/img/`. It writes `docs/Gematria-manual.docx`; `soffice`
converts that to the PDF. The docx is an intermediate and is not tracked.

It needs `python-docx` and `Pillow`.

## The six sections

The manual is written as a catalogue rather than a reference, in six parts:

| Section | What it covers |
|---|---|
| **The Pulse** | the echo: division, pattern, the metre pair, speed, the thirteen types |
| **The Panel** | the four pages of eight, and which control sits where |
| **The Chamber** | the reverb: Room, Plate and Hall, the two-band decay, Thunder |
| **The Loom** | the modulation matrix: four sources, fifteen destinations |
| **First Light** | five steps from the defaults |
| **Rigging** | building, installing, and the parameter-lock precondition |

## Figures

Three plates in `docs/img/`, cropped into cells by the generator:

- `collage.png` — the cover
- `chain.png` — Figure 1, the three stages in series
- `pages.png` — Figure 2, the four pages of eight
- `matrix.png` — Figure 3, four sources through one bipolar depth
- `alien.png` and `gear.png` — the divider plates, cropped 4x3

The generator crops these into `docs/img/_cells/` on each build; that directory is
generated and not tracked.

## Status

Gates 1, 2 and 3 pass. Parameter locks are untested on hardware — automation
recording needs the module in a slot, unmuted, with the Record arm steady, which
is a host-side condition.
