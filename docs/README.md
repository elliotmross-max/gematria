# Gematria Manual

The designed manual is [gematria-manual.pdf](gematria-manual.pdf) (8 pages).
It follows the shape of the Chase Bliss MOOD MKII manual: an overview, the
controls page by page, then sections that walk each stage, with a diagram and a
short italic aside pointing at what to try.

Rebuild it with:

```bash
python3 tools/build_manual.py
```

That draws the two figures and typesets the PDF, reading no other input files.
It needs `reportlab` and `Pillow`.

## Figures

![Signal chain](img/chain.png)

Figure 1. The dry signal passes through three stages in series; the modulation
matrix reaches all of them.

![Modulation matrix](img/matrix.png)

Figure 2. Four sources through one bipolar depth to the destinations the engine
sums. Each slot's destination list also carries Echo Time, Clock and Speed.

## Typography note

Chase Bliss sets its manuals in Poppins. That font is not installed in the
build sandbox and cannot be fetched there, so this manual uses DejaVu Sans as
the closest geometric sans. Point `FONT` at the Poppins `.ttf` files and change
the four `registerFont` calls to match, and the letterforms will match the
reference exactly.

Status at time of writing: gates 1, 2 and 3 all pass. Parameter locks are
untested on hardware.
