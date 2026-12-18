#!/usr/bin/env python3
"""Build docs/gematria-manual.pdf.

   python3 tools/build_manual.py

Needs reportlab and Pillow, and DejaVu Sans (see FONT below). Draws the two
figures into docs/img/ and typesets the manual. Self-contained: no other
input files are read, so the manual can be rebuilt from a clean checkout.

Chase Bliss sets its manuals in Poppins. That font is not installed in the
build sandbox and cannot be fetched there, so this uses DejaVu Sans as the
closest geometric sans. Point FONT at the Poppins .ttf files and the
letterforms will match the reference exactly.
"""
import os
from reportlab.lib.pagesizes import letter
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph,
                                Spacer, Image, Table, TableStyle, PageBreak,
                                KeepTogether)
from PIL import Image as PILImage, ImageDraw, ImageFont

FONT = '/usr/share/fonts/truetype/dejavu/'
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'docs')
IMGD = os.path.join(OUT, 'img')
os.makedirs(IMGD, exist_ok=True)

pdfmetrics.registerFont(TTFont('DJ', FONT + 'DejaVuSans.ttf'))
pdfmetrics.registerFont(TTFont('DJB', FONT + 'DejaVuSans-Bold.ttf'))
pdfmetrics.registerFont(TTFont('DJI', FONT + 'DejaVuSans-Oblique.ttf'))
pdfmetrics.registerFont(TTFont('DJBI', FONT + 'DejaVuSans-BoldOblique.ttf'))
pdfmetrics.registerFontFamily('DJ', normal='DJ', bold='DJB', italic='DJI', boldItalic='DJBI')

BG = (247, 245, 240)
INK = (26, 26, 26)
ACCENT = (199, 86, 58)
INKP = colors.HexColor('#1a1a1a')
GREYP = colors.HexColor('#78766f')
ACCP = colors.HexColor('#c7563a')
RULE = colors.HexColor('#d8d3c9')

# ---------------------------------------------------------------- figures
FB = ImageFont.truetype(FONT + 'DejaVuSans-Bold.ttf', 26)
FS = ImageFont.truetype(FONT + 'DejaVuSans.ttf', 17)
FT = ImageFont.truetype(FONT + 'DejaVuSans-Bold.ttf', 24)
FL = ImageFont.truetype(FONT + 'DejaVuSans-Bold.ttf', 22)
FE = ImageFont.truetype(FONT + 'DejaVuSans-Bold.ttf', 20)


def box(d, x, y, w, h, label, sub=None, fill=INK, fg=BG, r=12, f=None):
    d.rounded_rectangle([x, y, x + w, y + h], r, fill=fill)
    f = f or FB
    d.text((x + (w - d.textlength(label, font=f)) / 2,
            y + (h - 30) / 2 - (6 if sub else 0)), label, font=f, fill=fg)
    if sub:
        d.text((x + (w - d.textlength(sub, font=FS)) / 2, y + h / 2 + 14), sub, font=FS, fill=fg)


def arrow(d, x1, y1, x2, y2, w=3, col=INK):
    import math
    d.line([x1, y1, x2, y2], fill=col, width=w)
    a = math.atan2(y2 - y1, x2 - x1)
    L = 13
    d.polygon([(x2, y2),
               (x2 - L * math.cos(a - 0.42), y2 - L * math.sin(a - 0.42)),
               (x2 - L * math.cos(a + 0.42), y2 - L * math.sin(a + 0.42))], fill=col)


im = Image.new('RGB', (1500, 430), BG)
d = ImageDraw.Draw(im)
d.text((50, 34), 'SIGNAL CHAIN', font=FT, fill=ACCENT)
box(d, 50, 110, 210, 110, 'FILTER', 'type, cutoff, reso')
box(d, 330, 110, 210, 110, 'ECHO', 'division, type, fb')
box(d, 610, 110, 210, 110, 'REVERB', 'room / plate / hall / spring')
box(d, 890, 110, 210, 110, 'MIX', 'dry vs wet')
for x in (260, 540, 820):
    arrow(d, x, 165, x + 68, 165)
arrow(d, 1100, 165, 1170, 165)
d.text((1180, 152), 'OUT', font=FL, fill=INK)
d.text((50, 86), 'IN', font=FL, fill=INK)
d.rounded_rectangle([50, 300, 1100, 360], 14, outline=ACCENT, width=3)
d.text((76, 318), 'MODULATION MATRIX  \u2014  four slots, source to destination', font=FE, fill=ACCENT)
for cx in (155, 435, 715):
    arrow(d, cx, 300, cx, 228, w=3, col=ACCENT)
im.save(os.path.join(IMGD, 'chain.png'))

im = Image.new('RGB', (1500, 700), BG)
d = ImageDraw.Draw(im)
d.text((50, 34), 'MODULATION MATRIX', font=FT, fill=ACCENT)
for i, (n, s) in enumerate([('LFO A', 'free-running'), ('LFO B', 'independent'),
                            ('SAMPLE & HOLD', 'stepped'), ('ENVELOPE', 'tracks input')]):
    box(d, 50, 120 + i * 130, 320, 100, n, s)
box(d, 540, 300, 220, 120, 'DEPTH', 'bipolar', fill=ACCENT)
for i in range(4):
    arrow(d, 370, 170 + i * 130, 540, 360)
for i, n in enumerate(['CUTOFF', 'ECHO FB', 'ECHO TONE', 'REVERB', 'REV MID',
                       'MIX', 'SWING', 'SWEEP', 'SPEED']):
    box(d, 940, 60 + i * 68, 420, 54, n, fill=(233, 229, 222), fg=INK, r=10)
arrow(d, 760, 360, 940, 360, w=3, col=ACCENT)
im.save(os.path.join(IMGD, 'matrix.png'))

# ---------------------------------------------------------------- document
PW, PH = letter
M = 18 * mm
FW = PW - 2 * M

S = {}
S['h1'] = ParagraphStyle('h1', fontName='DJB', fontSize=30, leading=33, textColor=INKP, spaceAfter=6)
S['h2'] = ParagraphStyle('h2', fontName='DJB', fontSize=19, leading=22, textColor=ACCP, spaceBefore=10, spaceAfter=5)
S['h3'] = ParagraphStyle('h3', fontName='DJB', fontSize=12, leading=15, textColor=INKP, spaceBefore=7, spaceAfter=2)
S['body'] = ParagraphStyle('body', fontName='DJ', fontSize=10, leading=14.4, textColor=INKP, spaceAfter=5)
S['intro'] = ParagraphStyle('intro', fontName='DJ', fontSize=11.5, leading=16, textColor=INKP, spaceAfter=6)
S['aside'] = ParagraphStyle('aside', fontName='DJBI', fontSize=10.5, leading=15, textColor=ACCP, spaceBefore=4, spaceAfter=6)
S['cap'] = ParagraphStyle('cap', fontName='DJ', fontSize=8, leading=11, textColor=GREYP, spaceBefore=2, spaceAfter=8)
S['cell'] = ParagraphStyle('cell', fontName='DJ', fontSize=9, leading=12.4, textColor=INKP)
S['cellb'] = ParagraphStyle('cellb', fontName='DJB', fontSize=9, leading=12.4, textColor=INKP)


def bg(canv, doc):
    canv.saveState()
    canv.setFillColorRGB(*[c / 255 for c in BG])
    canv.rect(0, 0, PW, PH, stroke=0, fill=1)
    canv.setFont('DJ', 7.6)
    canv.setFillColor(GREYP)
    canv.drawString(M, 12 * mm, 'GEMATRIA  \u00b7  audio FX for Ableton Move')
    canv.drawRightString(PW - M, 12 * mm, '%d' % doc.page)
    canv.setStrokeColor(RULE)
    canv.setLineWidth(0.5)
    canv.line(M, 16 * mm, PW - M, 16 * mm)
    canv.restoreState()

doc = BaseDocTemplate(os.path.join(OUT, 'gematria-manual.pdf'), pagesize=letter,
                      leftMargin=M, rightMargin=M, topMargin=16 * mm, bottomMargin=20 * mm,
                      title='Gematria \u2014 Manual', author='Moongriffin',
                      subject='Clocked echo, four-mode reverb and dual filter for Ableton Move')
fr = Frame(M, 20 * mm, FW, PH - 36 * mm, id='n', leftPadding=0, rightPadding=0,
           topPadding=0, bottomPadding=0)
doc.addPageTemplates([PageTemplate(id='n', frames=[fr], onPage=bg)])


def fig(name, width, cap):
    p = os.path.join(IMGD, name)
    w, h = PILImage.open(p).size
    return KeepTogether([Image(p, width=width, height=width * h / w), Paragraph(cap, S['cap'])])


def table(rows, widths):
    t = Table(rows, colWidths=widths, repeatRows=1)
    t.setStyle(TableStyle([('VALIGN', (0, 0), (-1, -1), 'TOP'),
                           ('BACKGROUND', (0, 0), (-1, 0), colors.HexColor('#e9e5dc')),
                           ('LINEBELOW', (0, 0), (-1, -1), 0.4, RULE),
                           ('TOPPADDING', (0, 0), (-1, -1), 5),
                           ('BOTTOMPADDING', (0, 0), (-1, -1), 5),
                           ('LEFTPADDING', (0, 0), (-1, -1), 6)]))
    return t


st = []
st += [Spacer(1, 52 * mm),
       Paragraph('GEMATRIA', S['h1']),
       Paragraph('Clocked echo, four-mode reverb and dual filter.', S['intro']),
       Spacer(1, 6 * mm),
       Paragraph('A Schwung audio FX for Ableton Move.', S['body']),
       Spacer(1, 14 * mm),
       fig('chain.png', FW, 'Figure 1. The dry signal passes through three stages in series; the modulation matrix reaches all of them.'),
       Spacer(1, 10 * mm),
       Paragraph('Thirty-two parameters across four pages. Four modulation slots, each one a source, a destination and a bipolar depth.', S['body']),
       Paragraph('Version 0.5.0  \u00b7  MIT  \u00b7  Moongriffin', S['body']),
       PageBreak()]

st += [Paragraph('What it is', S['h2']),
       Paragraph('Gematria takes the dry signal and sends it through three stages in series, then blends the result against the dry signal at the end. It is a delay-first effect: the echo is the instrument, the reverb gives it a room, and the filter shapes what reaches both.', S['body']),
       Paragraph('The echo is a real clocked delay line rather than a reverb-style smear, and it is locked to the host tempo, so the repeats sit on the grid without a tempo knob to set. Thirteen voices decide how those repeats are built, six divisions decide how far apart they fall, and a metre decides how long the whole cycle runs before it starts again.', S['body']),
       Paragraph('The reverb is a feedback delay network: eight modulated delay lines feeding four allpass diffusers. Bass and mids decay independently, which is the point of the design. A real room does not lose its low end at the same rate as its middle, and separating the two is what makes a small space sound like a space instead of a tail.', S['body']),
       Paragraph('Mix sets dry against wet. Output stays at full, so there is no output knob to turn back up when you want the effect loud.', S['aside']),
       Paragraph('Four pages, eight knobs each. That is the host grid, not a limit of the instrument \u2014 every one of the thirty-two parameters has a page to live on and a setter the host can drive.', S['body']),
       PageBreak()]

st += [Paragraph('The four pages', S['h2']),
       Paragraph('Each page holds eight controls. The pages are not ordered by signal flow; they are ordered by what you reach for while playing.', S['body']),
       table([[Paragraph('PAGE', S['cellb']), Paragraph('CONTROLS', S['cellb'])],
              [Paragraph('Filter', S['cellb']), Paragraph('Filter Type \u00b7 Cutoff \u00b7 Resonance \u00b7 Filter \u00b7 Mix \u00b7 Mod Source \u00b7 Mod Target \u00b7 Mod Depth', S['cell'])],
              [Paragraph('Chop', S['cellb']), Paragraph('Echo Division \u00b7 Echo Type \u00b7 Pattern \u00b7 Metre Numerator \u00b7 Metre Denominator \u00b7 Speed \u00b7 Mod Source 2 \u00b7 Mod Target 2', S['cell'])],
              [Paragraph('Space', S['cellb']), Paragraph('Echo Tone \u00b7 Echo Level \u00b7 Echo Feedback \u00b7 Reverb \u00b7 Reverb Mode \u00b7 Bass Decay \u00b7 Mid Decay \u00b7 Tank Rattle', S['cell'])],
              [Paragraph('Matrix', S['cellb']), Paragraph('Mod Depth 2 \u00b7 Mod Source 3 \u00b7 Mod Target 3 \u00b7 Mod Depth 3 \u00b7 Mod Source 4 \u00b7 Mod Target 4 \u00b7 Treble Damp \u00b7 Mod Depth 4', S['cell'])]],
             [FW * 0.16, FW * 0.84]),
       Spacer(1, 6 * mm),
       Paragraph('Every control needs a page and a reachable setter. Both failures look identical on the panel: a knob that renders and snaps back to zero. A parameter with no page gets a generic widget; a setter that falls through its own dispatch never stores anything. Two faults of exactly that kind were found in this module \u2014 a clamp of 0 to 7 against a fifteen-option destination list, and missing integer branches for Reverb Mode and Filter.', S['body']),
       PageBreak()]

st += [Paragraph('The echo', S['h2']),
       Paragraph('Division sets the repeat spacing against the host tempo: 1/16, 1/8, 3/16, 1/4, 3/8 or 1/2.', S['body']),
       Paragraph('Pattern decides what happens to each successive repeat. Fwd plays them in order, Rev backwards, Pend back and forth, Step takes every other one, and Stutr repeats the same tap in place.', S['body']),
       Paragraph('Metre Numerator and Metre Denominator are the cycle length in eighths. Set 7 and 8 and the echo walks across a 4/4 bar, realigning every second bar. That drift is the point: the repeats stop agreeing with the bar and start arguing with it.', S['body']),
       Paragraph('Speed transposes in five authorised positions \u2014 -12, -7, unity, +7, +12 semitones. There is no continuous pitch drift. The ratio table is the only pitch authority in the engine, so nothing can slide out of step with itself.', S['body']),
       Paragraph('Echo Type chooses the voice, from Drum Multi-Tap through the BBD and tape emulations to Octave Reverse and Harmonic Reso. A type changes the tap structure, the filtering and the feedback path, not just the tone.', S['body']),
       Paragraph('Tone damps the repeats. Level sets how much echo reaches the output. Feedback decides how long the tail runs, and it is capped below the stability point, so nothing sustains forever.', S['body']),
       Paragraph('Set Pattern to Pend and Metre Numerator to 5. Play four notes and stop. The echo keeps going, and it does not come back where you left it.', S['aside']),
       PageBreak()]

st += [Paragraph('The reverb', S['h2']),
       table([[Paragraph('MODE', S['cellb']), Paragraph('WHAT IT IS', S['cellb'])]
              + [[Paragraph(a, S['cellb']), Paragraph(b, S['cell'])] for a, b in
                 [('Room', 'Short, tight, non-commensurate delays. The smallest of the four.'),
                  ('Plate', 'Dense and bright, with the longest diffusion.'),
                  ('Hall', 'Long delays, dark damping, the biggest space.'),
                  ('Spring', 'Adds a physical tank rattle on every clock step \u2014 a metal tick, a spring chirp and a chassis thump, each with its own pitch drift and high-pass filtering.')]]
              [0], [FW * 0.18, FW * 0.82]),
       Spacer(1, 4 * mm),
       Paragraph('Bass Decay and Mid Decay are independent, so the low end can outlast the middle or the other way round. Treble Damp is high-frequency absorption: down for a dark space, up for a bright one. Tank Rattle sets how hard Spring is shaken.', S['body']),
       Paragraph('Spring mode injects the tank into the reverb input on clock steps as three overlapping sounds, with pitch drift on each and a high-pass on the result, so it rattles rather than rings.', S['body']),
       Paragraph('Set Reverb Mode to Spring, turn Tank Rattle up, and hit one low note on a clock step.', S['aside']),
       PageBreak()]

st += [Paragraph('The matrix', S['h2']),
       Paragraph('Four slots, each one a source, a destination and a depth. Any source reaches any destination; the destination compare happens on an integer before any floating-point work, so a slot that does not apply costs a single comparison.', S['body']),
       fig('matrix.png', FW, "Figure 2. Four sources through one bipolar depth to the destinations the engine sums. Each slot's destination list also carries Echo Time, Clock and Speed."),
       Paragraph('Depth is bipolar. A negative depth inverts the modulation, which is how you get a sweep that opens when the LFO falls rather than when it rises.', S['body']),
       Paragraph('LFO A and LFO B are free-running and independent of each other. Sample and Hold steps on its own clock, which gives a stepped movement rather than a smooth one. Envelope Follower tracks the input level.', S['body']),
       Paragraph('Point a slot at Echo Feedback with an envelope source and a shallow depth. The echo tightens as you play harder and opens as you back off \u2014 a gate running in the background, driven by the same knob you already use for echo, with no extra control.', S['aside']),
       PageBreak()]

st += [Paragraph('First five minutes', S['h2'])]
for i, txt in enumerate([
        'Play something with the defaults. Mix sits at 0.5, echo at 1/8, reverb at 30 per cent.',
        'Turn Pattern to Pend and Metre Numerator to 5. The echo starts walking against the grid.',
        'Set Reverb Mode to Spring and turn Tank Rattle up. Every clock step shakes the tank.',
        'On the Matrix page set Mod Source to Sample and Hold and Mod Target to Cutoff, then bring Mod Depth up. The filter steps in rhythm.',
        'Set Mod Source to Envelope Follower, Mod Target to Echo Feedback and Mod Depth to about 0.3. The echo tightens as you dig in.'], 1):
    st.append(Paragraph('%d.  %s' % (i, txt), S['body']))
st += [Spacer(1, 4 * mm), Paragraph('Installing on Move', S['h2']),
       Paragraph('Build, then install from the tarball.', S['body']),
       Paragraph('<font face="DJBI" color="#c7563a">./build.sh</font>  cross-compiles gematria.so in Docker.<br/><font face="DJBI" color="#c7563a">bash scripts/install.sh</font>  stages it atomically and restarts the Move.', S['body']),
       Paragraph('The package is flat: gematria.so, module.json and help.json sit at the top level and extract straight into the module folder. Wrapping them in a gematria/ directory and extracting into the parent nests them one level too deep and the module never loads.', S['body']),
       Paragraph('Reboot the Move, then add Gematria to a Signal Chain slot.', S['body']),
       PageBreak()]

st += [Paragraph('Design notes', S['h2']),
       Paragraph('The wrapper owns the boundary', S['h3']),
       Paragraph('The engine is plain C with no host types. The wrapper includes the host header rather than restating the struct, uses designated initializers so a misspelled field is a compile error and an omitted one stays NULL, and carries a static assertion on field order. A module cannot extend that ABI from its own side.', S['body']),
       Paragraph('The base-value table lives in the instance', S['h3']),
       Paragraph('A plain read must answer the base value, not the modulated one. While the matrix drives a parameter the engine holds the driven value, and answering with that makes the host believe the knob moved, so the wrapper keeps the written values in a table and answers from it. The key suffix :effective returns the modulated value for a UI that wants the moving number.', S['body']),
       Paragraph("That table is per instance, not a file-level static. As a static it was shared by every instance and cleared when an instance was created, so building a second instance wiped the first one's knob values \u2014 which is what the index-blob gate was catching.", S['body']),
       Paragraph('Nothing prints from the audio callback', S['h3']),
       Paragraph('Every live entry point runs on the SPI audio callback. fprintf to stderr is a write syscall even when a debug flag is off, and the symptom is not a glitch in this module but a dropout across the device. The wrapper contains no fprintf at all.', S['body']),
       Paragraph('Enums report as an index and accept a name', S['h3']),
       Paragraph('A read answers an enum as its index; a write accepts the index or the option name. An unknown name is ignored rather than silently becoming index zero, because atoi("Cutoff") is zero and zero is NONE on every enum here \u2014 a typo would otherwise mean off.', S['body']),
       Paragraph('The manifest and the generated headers cannot drift. pages.json and module.json are the source, and tools/gen.py writes the two headers from them, aborting on an inconsistent layout: more than eight knobs on a page, a key on two pages, a parameter on no page, or more than thirty-three parameters.', S['body']),
       Spacer(1, 4 * mm),
       Paragraph('Open items', S['h3']),
       Paragraph('The index-blob gate is unconfirmed: the harness stopped compiling and no gate has run since the base-table fix. Parameter locks are untested on hardware \u2014 automation recording needs the module loaded into a slot, unmuted, with the Record arm steady, which is a host-side condition rather than something the module can fix.', S['body']),
       Paragraph("Original code, MIT. Schwung's plugin API headers are MIT, copyright Charles Vestal and contributors, and are vendored verbatim in vendor/schwung/.", S['aside'])]

doc.build(st)
print('built', os.path.join(OUT, 'gematria-manual.pdf'))
