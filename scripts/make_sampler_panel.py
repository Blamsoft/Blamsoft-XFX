#!/usr/bin/env python3
"""Generate the XFX Sampler panel SVGs (24 HP, one per tab) and optional preview PNGs.

Usage (from the repo root):
  XFX_REF=/path/to/xfx-ref python3 scripts/make_sampler_panel.py            # writes res/XFXSamplerPanel{0,1,2}.svg
  XFX_REF=/path/to/xfx-ref python3 scripts/make_sampler_panel.py --preview /tmp/sampler-shots
  python3 scripts/make_sampler_panel.py --layout                             # prints every coordinate as JSON

XFX_REF is a folder holding checkouts of the public Blamsoft-XFXReverb and Blamsoft-XFXWave repos
(scripts/make_panel.py reads the logo, jack and knob art from them). Needs fontTools, svgpathtools, and
(for --preview only) cairosvg.
"""
import os, sys, math, random, json
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..')
os.environ.setdefault('XFX_REF', '/tmp/xfx-ref')
sys.path.insert(0, HERE)
import make_panel as mp
from make_panel import text, text_width, place, inner_svg, CREAM, BG, DISP, DARKLINE, NUD, TER, KNOB_M, KNOB_S, PORT, TRIM
# Knob: XFX Wave's small knob (25.78 px), the next XFX knob size below the 33.45 px small knob, pointer tinted to the accent.
KNOB = os.path.join(os.environ['XFX_REF'], 'Blamsoft-XFXWave', 'res', 'XFXWaveSmallKnob.svg')
KNOB_D = 25.78
def place_knob(cx, cy):
    body = inner_svg(KNOB, cx - KNOB_D / 2, cy - KNOB_D / 2)[0]
    return body.replace('stroke: #00aab7', 'stroke: ' + ACCENT)
# Sampler accent: light violet #a78bfa (hue 255), between Tube/Wave blues (196/184) and F-35 magenta (296).
ACCENT = os.environ.get('ACCENT', '#a78bfa')
mp.ACCENT = ACCENT

HP = 24
W, H = HP * 15, 380          # 24 HP = 121.92 mm x 128.5 mm
DX = (W - 315) / 2           # shift of the centred XFX logo relative to the 21 HP Chain panel
SUB = os.environ.get('SUB', 'SAMPLER')

LOGO_DY = 3.0   # blamsoft wordmark moved down 3 px (pt380u follow-up), using part of its ~15 px bottom margin

def header_footer():
    """Header and footer art; the bottom blamsoft wordmark is shifted down by LOGO_DY."""
    from svgpathtools import parse_path
    import re as _re
    out = []
    for ln in mp.header_footer().replace('translate(52.5,0)', f'translate({52.5 + DX},0)').split('\n'):
        m = _re.search(r' (d|points)="([^"]+)"', ln)
        if m:
            if m.group(1) == 'points':
                n = [float(v) for v in _re.findall(r'-?\d+\.?\d*', m.group(2))]; y0 = min(n[1::2])
            else:
                y0 = parse_path(m.group(2)).bbox()[2]
            if y0 > 345:
                ln = ln.replace('translate(', f'translate(0,{LOGO_DY}) translate(', 1)
        out.append(ln)
    return '\n'.join(out)

def frame():
    st = f'fill: none;stroke: {CREAM};stroke-miterlimit: 10'
    l = f'<path d="M{98.23 + DX:.2f},{358.8 + LOGO_DY:.2f}H12.33a5,5,0,0,1-5-5V24.8a5,5,0,0,1,5-5H{95.16 + DX:.2f}" style="{st}"/>'
    r = f'<path d="M{220.41 + DX:.2f},19.8H{W - 12.33:.2f}a5,5,0,0,1,5,5v{329 + LOGO_DY:.2f}a5,5,0,0,1-5,5H{215.73 + DX:.2f}" style="{st}"/>'
    return l + r

TABS = ['LOOP', 'PLAY', 'GRAIN']
KNOBS = {
    'LOOP':  [['INPUT', 'FEEDBACK', 'FADE', 'THRESHOLD', 'MIX'], ['QUANTIZE', 'BARS', 'REC MODE']],
    'PLAY':  [['SPEED', 'PITCH', 'START', 'LENGTH', 'GLIDE'], ['ENGINE', 'SLICES', 'SLICE', 'DIRECTION']],
    'GRAIN': [['SIZE', 'DENSITY', 'POSITION', 'SPRAY', 'SCAN'], ['SHAPE', 'DETUNE', 'SPREAD', 'BLUR']],
}
LCD = ['REC', 'PLAY', 'ODUB', 'MULT', 'INS', 'REV', 'UNDO', 'SWAP']
LCD_ON, LCD_OFF = '#ffce3a', '#c6c6c6'
MARGIN = 14
TAB_PAD = 13.31
TAB_W = text_width('GRAIN') + TAB_PAD
TAB_H, TAB_GAP, TAB_RX = 17, 4, 3
TAB_X = MARGIN
DISP_X = TAB_X + TAB_W + MARGIN
DISP_Y = 52
DISP_H = 3 * TAB_H + 2 * TAB_GAP
DISPLAY = (DISP_X, DISP_Y, W - MARGIN - DISP_X, DISP_H)
KROW = (131.06, 175.26)
KNOB_LBL_DY = 24.93
DIV1, FUNC_Y = 207.47, 214.00
FUNC_B = FUNC_Y + 26
DIV2 = 247.00
CV_LBL, CV_Y = 261.60, 279.30
AUD_LBL, AUD_Y, AUD_NUM = 307.00, 324.70, 349.60

def build(tab_idx, artwork=True, lit=('PLAY',)):
    tab = TABS[tab_idx]
    e = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">',
         f'<title>XFX Sampler - {tab} tab</title>',
         f'<rect width="{W}" height="{H}" style="fill: {BG}"/>', frame(), header_footer()]
    e.append(text(SUB, W / 2, 43.35, font=TER, fill=ACCENT, track=2.6))
    for i, t in enumerate(TABS):
        y = DISP_Y + i * (TAB_H + TAB_GAP)
        act = i == tab_idx
        e.append(f'<rect x="{TAB_X:.2f}" y="{y:.2f}" width="{TAB_W:.2f}" height="{TAB_H}" rx="{TAB_RX}" style="fill: {ACCENT if act else DISP};stroke: {CREAM};stroke-miterlimit: 10"/>')
        e.append(text(t, TAB_X + TAB_W / 2, y + TAB_H / 2 + 3.5, fill=BG if act else CREAM))
    dx, dy, dw, dh = DISPLAY
    e.append(f'<rect x="{dx}" y="{dy}" width="{dw}" height="{dh}" rx="4" style="fill: {DISP};stroke: {CREAM};stroke-miterlimit: 10"/>')
    pitch = 64
    for row, cy in zip(KNOBS[tab], KROW):
        n = len(row)
        for c, lab in enumerate(row):
            cx = W / 2 + (c - (n - 1) / 2) * pitch
            if artwork:
                e.append(place_knob(cx, cy))
            e.append(text(lab, cx, cy + KNOB_LBL_DY))
    e.append(f'<line x1="16" y1="{DIV1}" x2="{W - 16}" y2="{DIV1}" style="fill: none;stroke: {DARKLINE};stroke-miterlimit: 10"/>')
    bx, by, bw, bh = 14, FUNC_Y, W - 28, 26
    e.append(f'<rect x="{bx}" y="{by}" width="{bw}" height="{bh}" rx="4" style="fill: {DISP};stroke: {CREAM};stroke-miterlimit: 10"/>')
    e.append(f'<line x1="16" y1="{DIV2}" x2="{W - 16}" y2="{DIV2}" style="fill: none;stroke: {DARKLINE};stroke-miterlimit: 10"/>')
    line = f'fill: none;stroke: {CREAM};stroke-miterlimit: 10'
    jacks = [('REC', 30, None), ('PLAY', 64, None)]
    for k, x in enumerate([104, 168, 232, 296]):
        jacks.append((f'CV {k + 1}', x, x + 29))
    for lab, x, trim in jacks:
        if trim is not None:
            e.append(f'<line x1="{x + 8:.2f}" y1="{CV_Y}" x2="{trim - 4:.2f}" y2="{CV_Y}" style="{line}"/>')
        e.append(text(lab, x, CV_LBL))
        if artwork:
            e.append(place(PORT, x, CV_Y))
            if trim is not None:
                e.append(place(TRIM, trim, CV_Y))
    e.append(text('IN', 58, AUD_LBL)); e.append(text('OUT', W - 58, AUD_LBL))
    for lab, x in (('I', 38), ('II', 78), ('I', W - 78), ('II', W - 38)):
        if artwork:
            e.append(place(PORT, x, AUD_Y))
        e.append(text(lab, x, AUD_NUM))
    for lab, x in (('SYNC', 140), ('V/OCT', 180), ('TRIG', 220)):
        e.append(text(lab, x, AUD_LBL))
        if artwork:
            e.append(place(PORT, x, AUD_Y))
    e.append('</svg>')
    return '\n'.join(e)

if __name__ == '__main__':
    out = os.path.join(ROOT, 'res')
    os.makedirs(out, exist_ok=True)
    for i, t in enumerate(TABS):
        fn = f'{out}/XFXSamplerPanel{i}.svg'
        open(fn, 'w').write(build(i, artwork=False))
        print(fn)
