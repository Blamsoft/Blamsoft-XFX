#!/usr/bin/env python3
"""Generate the XFX Orbit panel SVGs (one per tab) and comparison PNGs.
Labels are outlined from Barlow ExtraBold and Lexend Exa ExtraBold (SIL OFL).
Knob, port and logo art is read from a checkout of the public XFX repos (XFX_REF).
"""
import re, os, sys
from fontTools.cffLib import CFFFontSet
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.boundsPen import BoundsPen
from svgpathtools import parse_path

OUT = os.path.join(os.path.dirname(__file__), '..', 'res')
XFX = os.environ.get('XFX_REF', '/tmp/xfx-ref')
CREAM, BG, DISP, DARKLINE = '#f4f4e6', '#202020', '#353535', '#414042'
ACCENT = '#f2b705'   # placeholder accent colour (each XFX module has its own)
W, H = 300, 380      # 20 HP

# ---------------- fonts (free OFL substitutes for Nudista Bold / Termina Demi) -----------------
from fontTools.ttLib import TTFont
FONTS = os.path.join(os.path.dirname(__file__), '..', 'res', 'fonts')
class Face:
    def __init__(self, fn, track=0.0):
        self.f = TTFont(fn); self.gs = self.f.getGlyphSet(); self.cmap = self.f.getBestCmap()
        self.upm = self.f['head'].unitsPerEm; self.cap = self.f['OS/2'].sCapHeight; self.track = track
    def adv(self, ch): return self.gs[self.cmap[ord(ch)]].width / self.upm
    def path(self, ch):
        p = SVGPathPen(self.gs); self.gs[self.cmap[ord(ch)]].draw(TransformPen(p, (1.0 / self.upm, 0, 0, -1.0 / self.upm, 0, 0)))
        return p.getCommands()
# Barlow ExtraBold: cap height 700/1000 = Nudista's 700/1000, so 10 pt gives exactly 7.00 px caps. Tracking 0.1 px/char matches
# Nudista's average advance width (measured on 'TIME ENABLE DAMP M.RATE X-OVER MIX': Nudista 184.2 px, Barlow ExtraBold 180.6 px + 3.3 px).
NUD = Face(FONTS + '/Barlow-ExtraBold.ttf', track=0.1)
# Lexend Exa ExtraBold (800): cap height 700/1000 = Termina's; width of 'DEVIRO' 49.4 px vs Termina 49.5 px.
TER = Face(FONTS + '/LexendExa-ExtraBold.ttf', track=0.0)

def text_width(t, font=NUD, track=None, size=10.0):
    tr = font.track if track is None else track
    return (sum(font.adv(c) for c in t) * size + tr * (len(t) - 1))

def text(t, x, y, anchor='middle', fill=CREAM, font=NUD, size=10.0, track=None):
    tr = font.track if track is None else track
    w = text_width(t, font, tr, size)
    cx = x - w / 2 if anchor == 'middle' else (x - w if anchor == 'end' else x)
    out = []
    for c in t:
        if c != ' ':
            out.append(f'<path transform="translate({cx:.2f},{y:.2f}) scale({size})" d="{font.path(c)}" style="fill: {fill}"/>')
        cx += font.adv(c) * size + tr
    return '\n'.join(out)

# ---------------- reused XFX artwork -----------------
def inner_svg(fn, x, y):
    s = open(fn).read()
    m = re.search(r'<svg[^>]*>', s)
    vb = re.search(r'viewBox="([^"]+)"', m.group(0)).group(1)
    w, h = vb.split()[2:4]
    body = s[m.end():s.rfind('</svg>')].replace('stroke: red', 'stroke: ' + ACCENT)  # XFX modules tint ring/port to their accent (cf. F-35, Wave)
    return f'<svg x="{x:.2f}" y="{y:.2f}" width="{w}" height="{h}" viewBox="{vb}">{body}</svg>', float(w), float(h)

def place(fn, cx, cy, tint=True):
    _, w, h = inner_svg(fn, 0, 0)
    out = inner_svg(fn, cx - w / 2, cy - h / 2)[0]
    if fn == KNOB_T:  # Wave teal ring -> module accent
        out = out.replace('#00aab7', ACCENT)
    return out

REV = XFX + '/Blamsoft-XFXReverb/res/'
KNOB_M, KNOB_S, PORT = REV + 'XFXReverbMediumKnob.svg', REV + 'XFXReverbSmallKnob.svg', REV + 'XFXReverbPort.svg'
KNOB_T = XFX + '/Blamsoft-XFXWave/res/XFXWaveSmallestKnob.svg'  # smallest XFX knob, used only as trim-size knobs on XFX Wave

def header_footer():
    """XFX logo + chevrons (top) and blamsoft wordmark (bottom) copied from XFXReverbPanel.svg, shifted to the
    new width and recoloured from Reverb red to this module's accent. The REVERB subtitle is dropped."""
    s = open(REV + 'XFXReverbPanel.svg').read()
    out = []
    for m in re.finditer(r'<(path|polygon)\s+(d|points)="([^"]+)"\s+style="([^"]+)"\s*/>', s):
        t, attr, d, st = m.groups()
        if 'stroke' in st: continue
        if t == 'polygon':
            n = [float(v) for v in re.findall(r'-?\d+\.?\d*', d)]; ys = n[1::2]; y0, y1 = min(ys), max(ys)
        else:
            b = parse_path(d).bbox(); y0, y1 = b[2], b[3]
        top = y1 < 34.5; bottom = y0 > 345
        if not (top or bottom): continue
        st = st.replace('#f22020', ACCENT).replace('fill: red', 'fill: ' + ACCENT)
        out.append(f'<{t} transform="translate(45,0)" {attr}="{d}" style="{st}"/>')
    return '\n'.join(out)

def frame():
    st = f'fill: none;stroke: {CREAM};stroke-miterlimit: 10'
    l = f'<path d="M90.73,358.8H12.33a5,5,0,0,1-5-5V24.8a5,5,0,0,1,5-5H87.66" style="{st}"/>'
    r = f'<path d="M212.91,19.8H287.67a5,5,0,0,1,5,5v329a5,5,0,0,1-5,5H208.23" style="{st}"/>'
    return l + r

# ---------------- module definition -----------------
TABS = ['COMP', 'EQ', 'CHORUS', 'PHASER', 'DIST', 'DEL', 'REV']
FILES = ['compressor', 'eq', 'chorus', 'phaser', 'dist', 'delay', 'reverb']
LCD = ['COMP', 'EQ', 'CHOR', 'PHSR', 'DIST', 'DEL', 'REV']
# (label, kind) kind: M = medium knob (continuous), S = small knob (stepped/selector)
KNOBS = {
    'COMP':   [('INPUT', 'M'), ('THRESHOLD', 'M'), ('KNEE', 'M'), ('RATIO', 'M'),
               ('ATTACK', 'M'), ('RELEASE', 'M'), ('OUTPUT', 'M'), ('MIX', 'M')],
    'EQ':     [('LOW FREQ', 'M'), ('MID FREQ', 'M'), ('HIGH FREQ', 'M'), ('MID Q', 'M'),
               ('LOW GAIN', 'M'), ('MID GAIN', 'M'), ('HIGH GAIN', 'M'), ('MIX', 'M')],
    'CHORUS': [('DELAY', 'M'), ('RATE', 'M'), ('DEPTH', 'M'), ('FEEDBACK', 'M'),
               ('SPREAD', 'M'), ('MIX', 'M')],
    'PHASER': [('STAGES', 'S'), ('RATE', 'S'), ('FREQUENCY', 'M'), ('FEEDBACK', 'M'),
               ('SHAPE', 'S'), ('OFFSET', 'S'), ('SPREAD', 'M'), ('MIX', 'M')],
    # Expanse: two parallel distortion units (Mode/Amount/Tone each) + D1-D2 balance + Mix; oversample in right-click menu
    'DIST':   [('MODE 1', 'S'), ('AMOUNT 1', 'M'), ('TONE 1', 'M'), ('D1-D2', 'M'),
               ('MODE 2', 'S'), ('AMOUNT 2', 'M'), ('TONE 2', 'M'), ('MIX', 'M')],
    # 9 controls: 3 rows x 3 columns of small XFX knobs
    'DEL':    [('MODE', 'S'), ('LEFT TIME', 'S'), ('RIGHT TIME', 'S'),
               ('FEEDBACK', 'S'), ('TONE', 'S'), ('WIDTH', 'S'),
               ('MOD AMOUNT', 'S'), ('MOD RATE', 'S'), ('MIX', 'S')],
    'REV':    [('MID TIME', 'M'), ('LOW TIME', 'M'), ('CROSSOVER', 'M'), ('DAMPING', 'M'),
               ('PRE-DELAY', 'M'), ('MOD AMOUNT', 'M'), ('MOD RATE', 'M'), ('MIX', 'M')],
}
BYPASSED = {'PHSR'}   # example state shown in the chain display

def build(tab_idx, artwork=True):
    tab = TABS[tab_idx]
    e = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">',
         f'<title>XFX multi-FX mockup - {tab} tab</title>',
         f'<rect width="{W}" height="{H}" style="fill: {BG}"/>', frame(), header_footer()]
    # subtitle (10 pt, tracking as XFX Reverb) - placeholder name
    e.append(text('ORBIT', 150, 43.35, font=TER, fill=ACCENT, track=2.6))
    # tabs: one row of 7, widths proportional to the label plus equal padding
    x0, x1, gap, ty, th = 12, 288, 1.5, 52, 17
    tws = [text_width(t) for t in TABS]
    pad = ((x1 - x0) - gap * 6 - sum(tws)) / 7
    x = x0
    for i, t in enumerate(TABS):
        w = tws[i] + pad
        active = i == tab_idx
        fill = ACCENT if active else DISP
        e.append(f'<rect x="{x:.2f}" y="{ty}" width="{w:.2f}" height="{th}" rx="3" style="fill: {fill};stroke: {CREAM};stroke-miterlimit: 10"/>')
        e.append(text(t, x + w / 2, ty + th / 2 + 3.5, fill=BG if active else CREAM))
        x += w + gap
    cols = [48, 116, 184, 252]
    if tab == 'DEL':
        # 9 controls in two rows (5 + 4) of small XFX knobs; knob rows at the same heights as the other tabs (100 / 160),
        # labels 28.85 px below the knob centre (same knob-bottom-to-label gap as the other tabs' 32 px for medium knobs)
        top = [(['MODE'], 30), (['LEFT TIME'], 88), (['RIGHT TIME'], 146), (['FEEDBACK'], 204), (['MOD', 'AMOUNT'], 262)]
        bot = [(['TONE'], 59), (['WIDTH'], 117), (['MOD RATE'], 175), (['MIX'], 233)]
        for row, cy in ((top, 100), (bot, 160)):
            for lines, cx in row:
                if artwork:
                    e.append(place(KNOB_S, cx, cy))
                for k, lab in enumerate(lines):
                    e.append(text(lab, cx, cy + 28.85 + 9 * k))
    else:
        rows = [100, 160]
        ks = KNOBS[tab]
        for n, (lab, kind) in enumerate(ks):
            r, c = divmod(n, 4)
            cy = rows[r]
            if r == 1 and len(ks) - 4 < 4:   # centre a short second row
                n2 = len(ks) - 4
                cx = 150 + (c - (n2 - 1) / 2) * 68
            else:
                cx = cols[c]
            if artwork:
                e.append(place(KNOB_M if kind == 'M' else KNOB_S, cx, cy))
            e.append(text(lab, cx, cy + 32))
    e.append(f'<line x1="14" y1="205.5" x2="286" y2="205.5" style="fill: none;stroke: {DARKLINE};stroke-miterlimit: 10"/>')
    # chain display (order + bypass): always visible
    e.append(text('CHAIN', 14, 221, anchor='start'))
    dx, dy, dw, dh = 46, 210, 240, 16
    e.append(f'<rect x="{dx}" y="{dy}" width="{dw}" height="{dh}" rx="3" style="fill: {DISP};stroke: {CREAM};stroke-miterlimit: 10"/>')
    sw = dw / 7
    for i, t in enumerate(LCD):
        cx = dx + sw * (i + 0.5)
        col = ACCENT if t not in BYPASSED else '#6b6b6b'
        if i == tab_idx:
            e.append(f'<rect x="{dx + sw * i + 1.5:.2f}" y="{dy + 2}" width="{sw - 3:.2f}" height="{dh - 4}" rx="2" style="fill: none;stroke: {ACCENT};stroke-width: 0.75"/>')
        if artwork:
            e.append(f'<text x="{cx:.2f}" y="{dy + 11.6}" text-anchor="middle" style="font-family: Segment14; font-size: 10px; fill: {col}">{t}</text>')
        if i < 6:
            e.append(f'<line x1="{dx + sw * (i + 1):.2f}" y1="{dy + 4}" x2="{dx + sw * (i + 1):.2f}" y2="{dy + dh - 4}" style="stroke: #555;stroke-width: 0.5"/>')
    e.append(f'<line x1="14" y1="232.5" x2="286" y2="232.5" style="fill: none;stroke: {DARKLINE};stroke-miterlimit: 10"/>')
    # CV jacks (fixed on every tab)
    for lab, x in [('SIDE', 40), ('SYNC', 95), ('CV 1', 150), ('CV 2', 205), ('CV 3', 260)]:
        e.append(text(lab, x, 247))
        if artwork:
            e.append(place(PORT, x, 262))
    # audio jacks (fixed) - XFX convention: IN / OUT headers, I / II under the jacks
    e.append(f'<line x1="150.5" y1="287" x2="150.5" y2="336" style="fill: none;stroke: {CREAM};stroke-miterlimit: 10"/>')
    e.append(text('IN', 62.5, 296)); e.append(text('OUT', 237.5, 296))
    for lab, x in (('I', 40), ('II', 85), ('I', 215), ('II', 260)):
        if artwork:
            e.append(place(PORT, x, 312))
        e.append(text(lab, x, 337))
    e.append('</svg>')
    return '\n'.join(e)

if __name__ == '__main__':
    import cairosvg, os
    os.makedirs(OUT, exist_ok=True)
    shot = os.environ.get('ORBIT_SHOTS', '/tmp')
    os.makedirs(shot, exist_ok=True)
    for i, t in enumerate(TABS):
        panel = build(i, artwork=False)
        open(f'{OUT}/XFXOrbitPanel{i}.svg', 'w').write(panel)
        full = build(i, artwork=True)
        png = f'{shot}/orbit-tab-{i + 1}-{FILES[i]}.png'
        cairosvg.svg2png(bytestring=full.encode(), write_to=png, scale=2)
        print(png)
