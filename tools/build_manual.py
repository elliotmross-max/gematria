from reportlab.lib.pagesizes import letter
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.enums import TA_LEFT
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (BaseDocTemplate, PageTemplate, Frame, Paragraph,
                                Spacer, Image, Table, TableStyle, NextPageTemplate,
                                PageBreak, KeepTogether)
from PIL import Image as PILImage

D='/usr/share/fonts/truetype/dejavu/'
pdfmetrics.registerFont(TTFont('DJ',   D+'DejaVuSans.ttf'))
pdfmetrics.registerFont(TTFont('DJB',  D+'DejaVuSans-Bold.ttf'))
pdfmetrics.registerFont(TTFont('DJI',  D+'DejaVuSans-Oblique.ttf'))
pdfmetrics.registerFont(TTFont('DJBI', D+'DejaVuSans-BoldOblique.ttf'))
pdfmetrics.registerFontFamily('DJ', normal='DJ', bold='DJB', italic='DJI', boldItalic='DJBI')

PAPER=(247,245,240); INK=colors.HexColor('#1a1a1a'); GREY=colors.HexColor('#78766f')
ACC=colors.HexColor('#c7563a'); RULE=colors.HexColor('#d8d3c9')
PW,PH=letter; M=18*mm; FW=PW-2*M

S={}
S['h1']=ParagraphStyle('h1',fontName='DJB',fontSize=30,leading=33,textColor=INK,spaceAfter=6)
S['h2']=ParagraphStyle('h2',fontName='DJB',fontSize=19,leading=22,textColor=ACC,spaceBefore=10,spaceAfter=5)
S['h3']=ParagraphStyle('h3',fontName='DJB',fontSize=12,leading=15,textColor=INK,spaceBefore=7,spaceAfter=2)
S['body']=ParagraphStyle('body',fontName='DJ',fontSize=10,leading=14.4,textColor=INK,spaceAfter=5)
S['intro']=ParagraphStyle('intro',fontName='DJ',fontSize=11.5,leading=16,textColor=INK,spaceAfter=6)
S['aside']=ParagraphStyle('aside',fontName='DJBI',fontSize=10.5,leading=15,textColor=ACC,spaceBefore=4,spaceAfter=6)
S['cap']=ParagraphStyle('cap',fontName='DJ',fontSize=8,leading=11,textColor=GREY,spaceBefore=2,spaceAfter=8)
S['cell']=ParagraphStyle('cell',fontName='DJ',fontSize=9,leading=12.4,textColor=INK)
S['cellb']=ParagraphStyle('cellb',fontName='DJB',fontSize=9,leading=12.4,textColor=INK)

def bg(canv, doc):
    canv.saveState(); canv.setFillColorRGB(*[c/255 for c in PAPER]); canv.rect(0,0,PW,PH,stroke=0,fill=1)
    canv.setFont('DJ',7.6); canv.setFillColor(GREY)
    canv.drawString(M,12*mm,'GEMATRIA  ·  audio FX for Ableton Move')
    canv.drawRightString(PW-M,12*mm,'%d' % doc.page)
    canv.setStrokeColor(RULE); canv.setLineWidth(0.5); canv.line(M,16*mm,PW-M,16*mm)
    canv.restoreState()

doc=BaseDocTemplate('outputs/gematria-manual.pdf',pagesize=letter,
                    leftMargin=M,rightMargin=M,topMargin=16*mm,bottomMargin=20*mm,
                    title='Gematria — Manual',author='Moongriffin',
                    subject='Clocked echo, four-mode reverb and dual filter for Ableton Move')
fr=Frame(M,20*mm,FW,PH-36*mm,id='n',leftPadding=0,rightPadding=0,topPadding=0,bottomPadding=0)
doc.addPageTemplates([PageTemplate(id='n',frames=[fr],onPage=bg)])

def img(path,width,cap):
    w,h=PILImage.open(path).size
    return KeepTogether([Image(path,width=width,height=width*h/w),Paragraph(cap,S['cap'])])

st=[]
# ---- cover ----
st+=[Spacer(1,52*mm),
     Paragraph('GEMATRIA',S['h1']),
     Paragraph('Clocked echo, four-mode reverb and dual filter.',S['intro']),
     Spacer(1,6*mm),
     Paragraph('A Schwung audio FX for Ableton Move.',S['body']),
     Spacer(1,14*mm),
     img('scratch/img/chain.png',FW,'Figure 1. The dry signal passes through three stages in series; the modulation matrix reaches all of them.'),
     Spacer(1,10*mm),
     Paragraph('Thirty-two parameters across four pages. Four modulation slots, each one a source, a destination and a bipolar depth.',S['body']),
     Paragraph('Version 0.5.0  ·  MIT  ·  Moongriffin',S['body']),
     PageBreak()]

# ---- what it is ----
st+=[Paragraph('What it is',S['h2']),
Paragraph('Gematria takes the dry signal and sends it through three stages in series, then blends the result against the dry signal at the end. It is a delay-first effect: the echo is the instrument, the reverb gives it a room, and the filter shapes what reaches both.',S['body']),
Paragraph('The echo is a real clocked delay line rather than a reverb-style smear, and it is locked to the host tempo, so the repeats sit on the grid without a tempo knob to set. Thirteen voices decide how those repeats are built, six divisions decide how far apart they fall, and a metre decides how long the whole cycle runs before it starts again.',S['body']),
Paragraph('The reverb is a feedback delay network: eight modulated delay lines feeding four allpass diffusers. Bass and mids decay independently, which is the point of the design. A real room does not lose its low end at the same rate as its middle, and separating the two is what makes a small space sound like a space instead of a tail.',S['body']),
Paragraph('Mix sets dry against wet. Output stays at full, so there is no output knob to turn back up when you want the effect loud.',S['aside']),
Paragraph('Four pages, eight knobs each. That is the host grid, not a limit of the instrument — every one of the thirty-two parameters has a page to live on and a setter the host can drive.',S['body']),
PageBreak()]

# ---- pages table ----
st+=[Paragraph('The four pages',S['h2']),
Paragraph('Each page holds eight controls. The pages are not ordered by signal flow; they are ordered by what you reach for while playing.',S['body'])]
rows=[[Paragraph('PAGE',S['cellb']),Paragraph('CONTROLS',S['cellb'])],
 [Paragraph('Filter',S['cellb']),Paragraph('Filter Type · Cutoff · Resonance · Filter · Mix · Mod Source · Mod Target · Mod Depth',S['cell'])],
 [Paragraph('Chop',S['cellb']),Paragraph('Echo Division · Echo Type · Pattern · Metre Numerator · Metre Denominator · Speed · Mod Source 2 · Mod Target 2',S['cell'])],
 [Paragraph('Space',S['cellb']),Paragraph('Echo Tone · Echo Level · Echo Feedback · Reverb · Reverb Mode · Bass Decay · Mid Decay · Tank Rattle',S['cell'])],
 [Paragraph('Matrix',S['cellb']),Paragraph('Mod Depth 2 · Mod Source 3 · Mod Target 3 · Mod Depth 3 · Mod Source 4 · Mod Target 4 · Treble Damp · Mod Depth 4',S['cell'])]]
t=Table(rows,colWidths=[FW*0.16,FW*0.84],repeatRows=1)
t.setStyle(TableStyle([('VALIGN',(0,0),(-1,-1),'TOP'),
  ('BACKGROUND',(0,0),(-1,0),colors.HexColor('#e9e5dc')),
  ('LINEBELOW',(0,0),(-1,-1),0.4,RULE),('TOPPADDING',(0,0),(-1,-1),5),
  ('BOTTOMPADDING',(0,0),(-1,-1),5),('LEFTPADDING',(0,0),(-1,-1),6)]))
st+=[t,Spacer(1,6*mm),
Paragraph('Every control needs a page and a reachable setter. Both failures look identical on the panel: a knob that renders and snaps back to zero. A parameter with no page gets a generic widget; a setter that falls through its own dispatch never stores anything. Two faults of exactly that kind were found in this module — a clamp of 0 to 7 against a fifteen-option destination list, and missing integer branches for Reverb Mode and Filter.',S['body']),
PageBreak()]

# ---- echo ----
st+=[Paragraph('The echo',S['h2']),
Paragraph('Division sets the repeat spacing against the host tempo: 1/16, 1/8, 3/16, 1/4, 3/8 or 1/2.',S['body']),
Paragraph('Pattern decides what happens to each successive repeat. Fwd plays them in order, Rev backwards, Pend back and forth, Step takes every other one, and Stutr repeats the same tap in place.',S['body']),
Paragraph('Metre Numerator and Metre Denominator are the cycle length in eighths. Set 7 and 8 and the echo walks across a 4/4 bar, realigning every second bar. That drift is the point: the repeats stop agreeing with the bar and start arguing with it.',S['body']),
Paragraph('Speed transposes in five authorised positions — -12, -7, unity, +7, +12 semitones. There is no continuous pitch drift. The ratio table is the only pitch authority in the engine, so nothing can slide out of step with itself.',S['body']),
Paragraph('Echo Type chooses the voice, from Drum Multi-Tap through the BBD and tape emulations to Octave Reverse and Harmonic Reso. A type changes the tap structure, the filtering and the feedback path, not just the tone.',S['body']),
Paragraph('Tone damps the repeats. Level sets how much echo reaches the output. Feedback decides how long the tail runs, and it is capped below the stability point, so nothing sustains forever.',S['body']),
Paragraph('Set Pattern to Pend and Metre Numerator to 5. Play four notes and stop. The echo keeps going, and it does not come back where you left it.',S['aside']),
PageBreak()]

# ---- reverb ----
st+=[Paragraph('The reverb',S['h2'])]
rows=[[Paragraph('MODE',S['cellb']),Paragraph('WHAT IT IS',S['cellb'])]]
for a,b in [('Room','Short, tight, non-commensurate delays. The smallest of the four.'),
            ('Plate','Dense and bright, with the longest diffusion.'),
            ('Hall','Long delays, dark damping, the biggest space.'),
            ('Spring','Adds a physical tank rattle on every clock step — a metal tick, a spring chirp and a chassis thump, each with its own pitch drift and high-pass filtering.')]:
    rows.append([Paragraph(a,S['cellb']),Paragraph(b,S['cell'])])
t=Table(rows,colWidths=[FW*0.18,FW*0.82],repeatRows=1)
t.setStyle(TableStyle([('VALIGN',(0,0),(-1,-1),'TOP'),
  ('BACKGROUND',(0,0),(-1,0),colors.HexColor('#e9e5dc')),
  ('LINEBELOW',(0,0),(-1,-1),0.4,RULE),('TOPPADDING',(0,0),(-1,-1),5),
  ('BOTTOMPADDING',(0,0),(-1,-1),5),('LEFTPADDING',(0,0),(-1,-1),6)]))
st+=[t,Spacer(1,4*mm),
Paragraph('Bass Decay and Mid Decay are independent, so the low end can outlast the middle or the other way round. Treble Damp is high-frequency absorption: down for a dark space, up for a bright one. Tank Rattle sets how hard Spring is shaken.',S['body']),
Paragraph('Spring mode is not a different algorithm with a different name. The tank is injected into the reverb input on clock steps as three overlapping sounds — a metal tick, a spring chirp and a chassis thump — with pitch drift on each and a high-pass on the result, so it rattles rather than rings.',S['body']),
Paragraph('Set Reverb Mode to Spring, turn Tank Rattle up, and hit one low note on a clock step.',S['aside']),
PageBreak()]

# ---- matrix ----
st+=[Paragraph('The matrix',S['h2']),
Paragraph('Four slots, each one a source, a destination and a depth. Any source reaches any destination; the destination compare happens on an integer before any floating-point work, so a slot that does not apply costs a single comparison.',S['body']),
img('scratch/img/matrix.png',FW,'Figure 2. Four sources through one bipolar depth to the destinations the engine sums. Each slot\'s destination list also carries Echo Time, Clock and Speed.'),
Paragraph('Depth is bipolar. A negative depth inverts the modulation, which is how you get a sweep that opens when the LFO falls rather than when it rises.',S['body']),
Paragraph('LFO A and LFO B are free-running and independent of each other. Sample and Hold steps on its own clock, which gives a stepped movement rather than a smooth one. Envelope Follower tracks the input level.',S['body']),
Paragraph('Point a slot at Echo Feedback with an envelope source and a shallow depth. The echo tightens as you play harder and opens as you back off. That is a gate running in the background, driven by the same knob you already use for echo, with no extra control.',S['aside']),
PageBreak()]

# ---- getting started ----
st+=[Paragraph('First five minutes',S['h2'])]
for i,txt in enumerate([
 'Play something with the defaults. Mix sits at 0.5, echo at 1/8, reverb at 30 per cent.',
 'Turn Pattern to Pend and Metre Numerator to 5. The echo starts walking against the grid.',
 'Set Reverb Mode to Spring and turn Tank Rattle up. Every clock step shakes the tank.',
 'On the Matrix page set Mod Source to Sample and Hold and Mod Target to Cutoff, then bring Mod Depth up. The filter steps in rhythm.',
 'Set Mod Source to Envelope Follower, Mod Target to Echo Feedback and Mod Depth to about 0.3. The echo tightens as you dig in.'],1):
    st.append(Paragraph('%d.  %s' % (i,Paragraph(txt,S['body']).text),S['body']))
st+=[Spacer(1,4*mm),Paragraph('Installing on Move',S['h2']),
Paragraph('Build, then install from the tarball.',S['body']),
Paragraph('<font face="DJBI" color="#c7563a">./build.sh</font>  cross-compiles gematria.so in Docker.<br/><font face="DJBI" color="#c7563a">bash scripts/install.sh</font>  stages it atomically and restarts the Move.',S['body']),
Paragraph('The package is flat: gematria.so, module.json and help.json sit at the top level and extract straight into the module folder. Wrapping them in a gematria/ directory and extracting into the parent nests them one level too deep and the module never loads.',S['body']),
Paragraph('Reboot the Move, then add Gematria to a Signal Chain slot.',S['body']),
PageBreak()]

# ---- design notes ----
notes = [Paragraph('Design notes',S['h2']),
 Paragraph('The wrapper owns the boundary',S['h3']),
 Paragraph('The engine is plain C with no host types. The wrapper includes the host header rather than restating the struct, uses designated initializers so a misspelled field is a compile error and an omitted one stays NULL, and carries a static assertion on field order. A module cannot extend that ABI from its own side.',S['body']),
 Paragraph('The base-value table lives in the instance',S['h3']),
 Paragraph('A plain read must answer the base value, not the modulated one. While the matrix drives a parameter the engine holds the driven value, and answering with that makes the host believe the knob moved, so the wrapper keeps the written values in a table and answers from it. The key suffix :effective returns the modulated value for a UI that wants the moving number.',S['body']),
 Paragraph('That table is per instance, not a file-level static. As a static it was shared by every instance and cleared when an instance was created, so building a second instance wiped the first one\'s knob values \u2014 which is what the index-blob gate was catching.',S['body']),
 Paragraph('Nothing prints from the audio callback',S['h3']),
 Paragraph('Every live entry point runs on the SPI audio callback. fprintf to stderr is a write syscall even when a debug flag is off, and the symptom is not a glitch in this module but a dropout across the device. The wrapper contains no fprintf at all.',S['body']),
 Paragraph('Enums report as an index and accept a name',S['h3']),
 Paragraph('A read answers an enum as its index; a write accepts the index or the option name. An unknown name is ignored rather than silently becoming index zero, because atoi("Cutoff") is zero and zero is NONE on every enum here \u2014 a typo would otherwise mean off.',S['body']),
 Paragraph('The manifest and the generated headers cannot drift. pages.json and module.json are the source, and tools/gen.py writes the two headers from them, aborting on an inconsistent layout: more than eight knobs on a page, a key on two pages, a parameter on no page, or more than thirty-three parameters.',S['body']),
 Spacer(1,4*mm),
 Paragraph('Open items',S['h3']),
 Paragraph('The index-blob gate is unconfirmed: the harness stopped compiling and no gate has run since the base-table fix. Parameter locks are untested on hardware \u2014 automation recording needs the module loaded into a slot, unmuted, with the Record arm steady, which is a host-side condition rather than something the module can fix.',S['body']),
 Paragraph('Original code, MIT. Schwung\'s plugin API headers are MIT, copyright Charles Vestal and contributors, and are vendored verbatim in vendor/schwung/.',S['aside'])]
st.extend(notes)

doc.build(st)
print('built')
