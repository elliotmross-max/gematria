#!/usr/bin/env python3
"""Build docs/Gematria-manual.docx and its PDF.

    pip install python-docx
    python3 tools/build_manual.py
    soffice --headless --convert-to pdf --outdir docs docs/Gematria-manual.docx

Figures are read from docs/img/ and nothing else is opened, so this works from
a clean checkout. This is the generator that produced the committed four-page
manual; the earlier reportlab script built eight pages and has been removed.

Chase Bliss sets its manuals in Poppins, which is not installed in the build
environment. This uses Arial, the closest geometric sans that survives to Word.
Point FONT at the Poppins files and the letterforms will match the reference.
"""
import os
from docx import Document
from docx.shared import Pt, Inches, RGBColor
from docx.enum.text import WD_ALIGN_PARAGRAPH
from docx.oxml.ns import qn
from PIL import Image as PILImage

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
IMG = os.path.join(ROOT, 'docs', 'img')
OUT = os.path.join(ROOT, 'docs', 'Gematria-manual.docx')
FONT = 'Arial'

ACC = RGBColor(0xC7, 0x56, 0x3A)
INK = RGBColor(0x1A, 0x1A, 0x1A)
GREY = RGBColor(0x78, 0x76, 0x6F)


def grid_cells(name, cols, rows):
    """Crop a plate into its cells. All three plates are clean grids at
    1536x1024, so the divisions are exact and need no eyeballing."""
    src = os.path.join(IMG, name)
    if not os.path.exists(src):
        return []
    im = PILImage.open(src).convert('RGB')
    w, h = im.size
    cw, ch = w // cols, h // rows
    out = os.path.join(IMG, '_cells')
    os.makedirs(out, exist_ok=True)
    paths = []
    for r in range(rows):
        for c in range(cols):
            cp = os.path.join(out, '%s_%d_%d.png' % (name[:-4], r, c))
            im.crop((c * cw, r * ch, (c + 1) * cw, (r + 1) * ch)).save(cp)
            paths.append(cp)
    return paths


def icon_cells():
    """Crop docs/img/icon-panel.png into its five cells: the emblem at the
    top, then the four dividers in a row. One source image, five placements,
    so the manuals never need five separate files."""
    src = os.path.join(IMG, 'icon-panel.png')
    if not os.path.exists(src):
        return None, []
    im = PILImage.open(src).convert('RGB')
    w, h = im.size
    top_h = int(h * 0.52)
    row_y = int(h * 0.58)
    row_h = h - row_y
    cw = w // 4
    emblem = im.crop((0, 0, w, top_h))
    cells = [im.crop((i * cw, row_y, (i + 1) * cw, h)) for i in range(4)]
    out = os.path.join(IMG, '_cells')
    os.makedirs(out, exist_ok=True)
    emblem_path = os.path.join(out, 'emblem.png'); emblem.save(emblem_path)
    paths = []
    for i, c in enumerate(cells):
        cp = os.path.join(out, 'div%d.png' % i); c.save(cp); paths.append(cp)
    return emblem_path, paths


def base():
    d = Document()
    s = d.sections[0]
    s.page_width, s.page_height = Inches(8.5), Inches(11)
    s.left_margin = s.right_margin = Inches(1.0)
    s.top_margin = s.bottom_margin = Inches(0.9)
    n = d.styles['Normal']
    n.font.name = FONT
    n.font.size = Pt(10.5)
    n.font.color.rgb = INK
    n.paragraph_format.space_after = Pt(6)
    n.paragraph_format.line_spacing = 1.15
    for st, sz in (('Heading 1', 20), ('Heading 2', 12)):
        h = d.styles[st]
        h.font.name = FONT
        h.font.size = Pt(sz)
        h.font.bold = True
        h.font.color.rgb = ACC if st == 'Heading 1' else INK
        # the built-in heading styles take their font from the theme, which wins
        for a in ('w:asciiTheme', 'w:hAnsiTheme', 'w:eastAsiaTheme', 'w:cstheme'):
            h.element.rPr.rFonts.attrib.pop(qn(a), None)
    return d


def h1(d, t):
    d.add_heading(t, level=1)


def h2(d, t):
    d.add_heading(t, level=2)


def p(d, t, italic=False):
    q = d.add_paragraph()
    r = q.add_run(t)
    r.italic = italic
    if italic:
        r.font.color.rgb = ACC
    return q


def bullet(d, label, text):
    q = d.add_paragraph()
    q.add_run(label + '. ').bold = True
    q.add_run(text)
    return q


def fig(d, name, cap):
    path = os.path.join(IMG, name)
    w, h = PILImage.open(path).size
    tw = d.sections[0].page_width - d.sections[0].left_margin - d.sections[0].right_margin
    d.add_picture(path, width=tw)
    d.paragraphs[-1].alignment = WD_ALIGN_PARAGRAPH.CENTER
    c = d.add_paragraph()
    r = c.add_run(cap)
    r.font.size = Pt(8)
    r.font.color.rgb = GREY
    c.alignment = WD_ALIGN_PARAGRAPH.CENTER


def numbered(d, items):
    for i, t in enumerate(items, 1):
        q = d.add_paragraph()
        q.add_run('%d.  ' % i).bold = True
        q.add_run(t)


def build():
    d = base()
    _cover = os.path.join(IMG, 'collage.png')
    if os.path.exists(_cover):
        fig(d, 'collage.png', '')
    h1(d, 'Gematria')
    p(d, 'Clocked echo, three-space reverb and dual filter for Ableton Move. A Schwung audio FX.')
    fig(d, 'chain.png', 'Figure 1. Three stages in series; the matrix reaches all of them.')
    p(d, 'Gematria is a delay-first effect. The echo is the instrument, the reverb gives it a room, and the filter shapes what reaches both. There are four pages of eight knobs, plus a matrix of four slots that can drive any of them from an LFO, a stepped sample and hold, or the level of what you are playing.')
    p(d, 'Mix sets dry against wet. There is no output trim: the effect is unity at every mix position.', italic=True)

    h2(d, 'The Pulse')
    p(d, 'Division sets the repeat spacing against the host tempo: 1/16, 1/8, 3/16, 1/4, 3/8 or 1/2. It is locked to the grid, so there is no tempo knob. Pattern decides what happens to each successive repeat: Fwd in order, Rev backwards, Pend back and forth, Step takes every other one, Stutr repeats the same tap in place.')
    p(d, 'Num and Den set the cycle length in eighths. Set 7 over 8 and the echo walks across a 4/4 bar, realigning every second bar. That drift is the point: the repeats stop agreeing with the bar.')
    p(d, 'Speed runs at 45 for the sharpest repeats, or 33 for the long ones. The five positions between those two speeds transpose by tape ratio, -12, -7, unity, +7 and +12 semitones, with no continuous drift.')
    p(d, 'Echo Type chooses one of thirteen voices, from Drum Multi-Tap through the BBD and tape emulations to Octave Reverse and Harmonic Reso. A type changes the tap structure and the feedback path, not just the tone. Tone damps the repeats, Level sets how much reaches the output, and Feedback decides how long the tail runs, capped below the stability point so nothing sustains forever.')

    d.add_page_break()
    _d = grid_cells('alien.png', 4, 3)
    if len(_d) > 0:
        fig(d, '_cells/alien_0_0.png', '')
    h1(d, 'The Panel')
    fig(d, 'pages.png', 'Figure 2. Each page holds eight controls, as drawn.')
    p(d, 'Filter holds Filter Type, Cutoff, Resonance, the width control, Mix, then slot 1 of the matrix. Chop holds echo Division and Type, Pattern, the metre pair, Speed, then slot 2. Space holds echo Tone, Level and Feedback, Reverb amount and Mode, then Bass Decay, Mid Decay and Thunder. Matrix holds slot 2 depth, slots 3 and 4 complete, and Treble Damp.')
    p(d, 'Every control needs a page and a reachable setter. Both failures look identical on the panel: a knob that renders and snaps back to zero.', italic=True)

    d.add_page_break()
    _d = grid_cells('alien.png', 4, 3)
    if len(_d) > 1:
        fig(d, '_cells/alien_0_1.png', '')
    h1(d, 'The Chamber')
    p(d, 'Eight modulated delay lines feed four allpass diffusers. Bass and mids decay independently, which is the point: a room does not lose its low end at the same rate as its middle.')
    for n, t in [('Room', 'Short, tight, non-commensurate delays. The smallest of the three.'),
                 ('Plate', 'Dense and bright, with the longest diffusion.'),
                 ('Hall', 'Long delays, dark damping, the biggest space.')]:
        bullet(d, n, t)
    p(d, 'Bass Decay and Mid Decay are independent. Treble Damp is absorption, down for dark and up for bright.')
    p(d, 'Thunder strikes the tank: a metal clang, a rising tick and a chirp, each with its own pitch drift and a high-pass, so it rattles rather than rings. It is silent at zero.', italic=True)

    _d = grid_cells('alien.png', 4, 3)
    if len(_d) > 2:
        fig(d, '_cells/alien_0_2.png', '')
    h1(d, 'The Loom')
    fig(d, 'matrix.png', 'Figure 3. Four sources, one bipolar depth, fifteen destinations.')
    p(d, 'Depth is bipolar: a negative depth inverts the modulation, which is how a sweep opens as the LFO falls. LFO A and LFO B free-run independently of each other, and Sample and Hold steps on its own clock, which gives a stepped movement rather than a smooth one. Envelope Follower tracks the input level.')
    p(d, 'Aim a slot at Echo Feedback with an envelope source and a shallow depth and the echo tightens as you play harder, then opens as you back off. That is a gate running in the background, with no extra knob.', italic=True)

    d.add_page_break()
    h1(d, 'First Light')
    numbered(d, ['Play with the defaults: Mix 0.5, echo Division 1/8, Reverb 30 per cent.',
                 'Pattern to Pend, Num to 5. The echo starts walking against the grid.',
                 'Reverb Mode to Plate, Thunder up. Every clock step shakes the tank.',
                 'Matrix page: Mod Source 1 to Sample & Hold, Mod Target 1 to Cutoff, then raise Mod Depth. The filter steps in rhythm.',
                 'Mod Source 1 to Envelope Follower, Mod Target 1 to Echo Feedback, Mod Depth about 0.3. The echo tightens as you dig in.'])
    h1(d, 'Rigging')
    p(d, './build.sh cross-compiles gematria.so in Docker; bash scripts/install.sh stages it atomically and restarts the Move. The package is flat: gematria.so, module.json and help.json sit at the top level and extract straight into the module folder. Nested one level deeper, the module never loads. Reboot, then add Gematria to a Signal Chain slot.')
    p(d, 'Parameter locks need the module in a slot, unmuted, with the Record arm steady. That is a host-side condition, not something the module can fix.', italic=True)

    d.save(OUT)
    print('wrote', OUT)


if __name__ == '__main__':
    build()
