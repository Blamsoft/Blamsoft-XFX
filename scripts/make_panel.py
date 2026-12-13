#!/usr/bin/env python3
"""Generate the XFX Chain panel SVGs (one per tab) and comparison PNGs.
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
W, H = 315, 380      # 21 HP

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
    return inner_svg(fn, cx - w / 2, cy - h / 2)[0]

REV = XFX + '/Blamsoft-XFXReverb/res/'
KNOB_M, KNOB_S, PORT = REV + 'XFXReverbMediumKnob.svg', REV + 'XFXReverbSmallKnob.svg', REV + 'XFXReverbPort.svg'
# XFX Wave's Mod 1 trim (XFXWaveSmallestKnob), recolored to this module's gold.
TRIM = os.path.join(os.path.dirname(__file__), '..', 'res', 'XFXChainTrimKnob.svg')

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
        out.append(f'<{t} transform="translate(52.5,0)" {attr}="{d}" style="{st}"/>')
    return '\n'.join(out)

def frame():
    st = f'fill: none;stroke: {CREAM};stroke-miterlimit: 10'
    # Inner ends track the recentered logo. The outer right edge stays one corner-radius in from the 315 px panel.
    l = f'<path d="M98.23,358.8H12.33a5,5,0,0,1-5-5V24.8a5,5,0,0,1,5-5H95.16" style="{st}"/>'
    r = f'<path d="M220.41,19.8H302.67a5,5,0,0,1,5,5v329a5,5,0,0,1-5,5H215.73" style="{st}"/>'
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
    'PHASER': [('STAGES', 'S'), ('RATE', 'M'), ('FREQUENCY', 'M'), ('FEEDBACK', 'M'),
               ('SHAPE', 'S'), ('OFFSET', 'M'), ('SPREAD', 'M'), ('MIX', 'M')],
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
# Fresh-module default: only REV is enabled. Renders show that state (gold REV, gray rest).
ENABLED = {'REV'}

def build(tab_idx, artwork=True, enabled=None):
    if enabled is None:
        enabled = ENABLED
    tab = TABS[tab_idx]
    e = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">',
         f'<title>XFX multi-FX mockup - {tab} tab</title>',
         f'<rect width="{W}" height="{H}" style="fill: {BG}"/>', frame(), header_footer()]
    # subtitle: Lexend Exa ExtraBold, 10 pt, tracking 2.6, centered at (157.5, 43.35)
    e.append(text('CHAIN', 157.5, 43.35, font=TER, fill=ACCENT, track=2.6))
    # tabs: one row of 7, widths proportional to the label plus equal padding, spread across the extra HP
    x0, x1, gap, ty, th = 14, 301, 4.0, 52, 17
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
    # Four-knob rows are centered on the panel (pitch 70). A short row uses the same pitch, still centered.
    cols = [52.5, 122.5, 192.5, 262.5]
    if tab == 'DEL':
        # 9 small knobs: a centered row of 5, then a centered row of 4, same pitch so the gaps match.
        top = [(['MODE'], 33.5), (['LEFT TIME'], 95.5), (['RIGHT TIME'], 157.5), (['FEEDBACK'], 219.5), (['MOD', 'AMOUNT'], 281.5)]
        bot = [(['TONE'], 64.5), (['WIDTH'], 126.5), (['MOD RATE'], 188.5), (['MIX'], 250.5)]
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
            if r == 1 and len(ks) - 4 < 4:
                n2 = len(ks) - 4
                cx = 157.5 + (c - (n2 - 1) / 2) * 70
            else:
                cx = cols[c]
            if artwork:
                e.append(place(KNOB_M if kind == 'M' else KNOB_S, cx, cy))
            e.append(text(lab, cx, cy + 32))
    e.append(f'<line x1="16" y1="198" x2="299" y2="198" style="fill: none;stroke: {DARKLINE};stroke-miterlimit: 10"/>')
    # chain display: bezel in the panel; slot outlines are drawn by the widget (and, for screenshots, below)
    e.append(text('CHAIN', 16, 210, anchor='start'))
    dx, dy, dw, dh = 14, 214, 287, 26
    e.append(f'<rect x="{dx}" y="{dy}" width="{dw}" height="{dh}" rx="4" style="fill: {DISP};stroke: {CREAM};stroke-miterlimit: 10"/>')
    if artwork:
        # Match ChainDisplay: every slot outlined, gold when enabled, gray when bypassed, inset so neighbours and the rules don't touch.
        wx, wy, ww, wh = 16, 216, 283, 22
        gap, pad, font = 3.0, 2.0, 9.0
        slot_w = (ww - 6 * gap) / 7
        slot_h = wh - 2 * pad
        for i, t in enumerate(LCD):
            x = wx + i * (slot_w + gap)
            y = wy + pad
            col = ACCENT if t in enabled else '#6b6b6b'
            e.append(f'<rect x="{x:.2f}" y="{y:.2f}" width="{slot_w:.2f}" height="{slot_h:.2f}" rx="{slot_h / 4:.2f}" style="fill: none;stroke: {col};stroke-width: 1"/>')
            e.append(f'<text x="{x + slot_w / 2:.2f}" y="{y + slot_h / 2 + font * 0.38:.2f}" text-anchor="middle" style="font-family: Segment14; font-size: {font:.0f}px; fill: {col}">{t}</text>')
    e.append(f'<line x1="16" y1="246" x2="299" y2="246" style="fill: none;stroke: {DARKLINE};stroke-miterlimit: 10"/>')
    # SIDE, SYNC, and three CV jack+trim pairs, evenly gapped and centered.
    # Trim sits 29 px to the right of its jack, the same center offset as XFX Wave Mod 1.
    jacks = [('SIDE', 46.46, None), ('SYNC', 81.89, None),
             ('CV 1', 117.32, 146.32), ('CV 2', 179.54, 208.54), ('CV 3', 241.75, 270.75)]
    line = f'fill: none;stroke: {CREAM};stroke-miterlimit: 10'
    for lab, x, trim in jacks:
        if trim is not None:
            e.append(f'<line x1="{x + 8:.2f}" y1="273" x2="{trim - 4:.2f}" y2="273" style="{line}"/>')
    for lab, x, trim in jacks:
        e.append(text(lab, x, 258))
        if artwork:
            e.append(place(PORT, x, 273))
            if trim is not None:
                e.append(place(TRIM, trim, 273))
    # Audio jacks sit a little lower so the gap under the CV row stays even.
    e.append(text('IN', 70, 306)); e.append(text('OUT', 245, 306))
    e.append(text('ENABLE', 157.5, 306))
    for lab, x in (('I', 47.5), ('II', 92.5), ('I', 222.5), ('II', 267.5)):
        if artwork:
            e.append(place(PORT, x, 322))
        e.append(text(lab, x, 347))
    e.append('</svg>')
    return '\n'.join(e)

def write_switches():
    """XFX Reverb's ENABLE rocker, with the lit bars recolored to Chain gold."""
    os.makedirs(OUT, exist_ok=True)
    for i in (0, 1):
        src = open(REV + f'XFXReverbSwitch{i}.svg').read()
        src = src.replace('XFXReverbSwitch', 'XFXChainSwitch')
        src = src.replace('fill: red', 'fill: #f2b705')
        open(os.path.join(OUT, f'XFXChainSwitch{i}.svg'), 'w').write(src)
        print(os.path.join(OUT, f'XFXChainSwitch{i}.svg'))

if __name__ == '__main__':
    import cairosvg, os
    os.makedirs(OUT, exist_ok=True)
    write_switches()
    shot = os.environ.get('CHAIN_SHOTS', '/tmp')
    os.makedirs(shot, exist_ok=True)
    for i, t in enumerate(TABS):
        panel = build(i, artwork=False)
        open(f'{OUT}/XFXChainPanel{i}.svg', 'w').write(panel)
        full = build(i, artwork=True)
        png = f'{shot}/chain-tab-{i + 1}-{FILES[i]}.png'
        cairosvg.svg2png(bytestring=full.encode(), write_to=png, scale=2)
        print(png)
    def with_switch(svg, on):
        rocker = place(os.path.join(OUT, f'XFXChainSwitch{1 if on else 0}.svg'), 157.5, 323.12)
        return svg.replace('</svg>', rocker + '</svg>')
    art = os.environ.get('CHAIN_ARTIFACTS', '')
    if art:
        os.makedirs(art, exist_ok=True)
        base = build(6, artwork=True)
        for on, name in ((1, 'chain-enable-on.png'), (0, 'chain-enable-off.png')):
            png = os.path.join(art, name)
            cairosvg.svg2png(bytestring=with_switch(base, on).encode(), write_to=png, scale=2)
            print(png)
    # REV tab with a mix of enabled and bypassed slots, so the chain fit is visible in both colours.
    mix = build(6, artwork=True, enabled={'COMP', 'CHOR', 'DIST', 'REV'})
    mix_png = f'{shot}/chain-rev-mix.png'
    cairosvg.svg2png(bytestring=mix.encode(), write_to=mix_png, scale=2)
    print(mix_png)
