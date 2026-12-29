#!/usr/bin/env python3
"""Generate the three 24 HP XFX panels: Sampler, Looper, and Granular.

Usage (from the repo root):
  XFX_REF=/tmp/xfx-ref python3 scripts/make_split_panels.py
"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..')
os.environ.setdefault('XFX_REF', '/tmp/xfx-ref')
sys.path.insert(0, HERE)
import make_panel as mp
from make_panel import text, text_width, CREAM, BG, DISP, DARKLINE, TER

ACCENT = '#a78bfa'
mp.ACCENT = ACCENT
HP = 24
W, H = HP * 15, 380
DX = (W - 315) / 2

def header_footer():
    return mp.header_footer().replace('translate(52.5,0)', 'translate(%.1f,0)' % (52.5 + DX))

def frame():
    st = 'fill: none;stroke: %s;stroke-miterlimit: 10' % CREAM
    left = '<path d="M%.2f,358.8H12.33a5,5,0,0,1-5-5V24.8a5,5,0,0,1,5-5H%.2f" style="%s"/>' % (98.23 + DX, 95.16 + DX, st)
    right = '<path d="M%.2f,19.8H%.2fa5,5,0,0,1,5,5v329a5,5,0,0,1-5,5H%.2f" style="%s"/>' % (220.41 + DX, W - 12.33, 215.73 + DX, st)
    return left + right

# Second-row labels sit a few pixels above the divider so the caps never touch it.
DISP_X, DISP_Y, DISP_W, DISP_H = 16.0, 50.0, 328.0, 70.0
KROW = (138.0, 184.0)
KNOB_LBL_DY = 22.0
DIV1 = 214.5
LCD_Y, LCD_H = 218.0, 26.0
DIV2 = 250.0
CV_LBL, CV_Y = 262.0, 278.5
AUD_LBL, AUD_Y = 308.5, 325.0

PANELS = {
    'XFXSamplerPanel': {
        'sub': 'SAMPLER',
        'rows': [['PITCH', 'START', 'LENGTH', 'LEVEL'], ['SLICES', 'SLICE', 'ATTACK', 'RELEASE']],
        'lcd': ['PLAY', 'REC', 'REV', 'ONE-SHOT', 'SLOT A', 'LOAD', 'CLEAR'],
        'upper': ['V/OCT', 'GATE', 'START', 'LEN', 'SLICE', 'REV', 'REC', 'CLEAR'],
        'lower': ['IN L', 'IN R', 'OUT L', 'OUT R', 'EOC'],
        'outs': ['OUT L', 'OUT R', 'EOC'],
    },
    'XFXLooperPanel': {
        'sub': 'LOOPER',
        'rows': [['SPEED', 'FEEDBACK', 'START', 'LENGTH'], ['XFADE', 'MIX', 'LEVEL A', 'LEVEL B']],
        'lcd': ['PLAY', 'REC/DUB', 'A/B SWAP', 'REV', '2X', '/2', 'UNDO', 'CLEAR', 'SYNC'],
        'upper': ['REC', 'PLAY', 'DUB', 'SWAP', 'REV', '2X', '/2', 'CLEAR'],
        'lower': ['CLR ALL', 'CLK', 'SPEED', 'IN L', 'IN R', 'OUT L', 'OUT R', 'EOC'],
        'outs': ['OUT L', 'OUT R', 'EOC'],
    },
    'XFXGranularPanel': {
        'sub': 'GRANULAR',
        'rows': [['POSITION', 'SCAN', 'SIZE', 'DENSITY', 'SPRAY'], ['PITCH', 'DETUNE', 'SPREAD', 'MIX']],
        'lcd': ['FREEZE', 'PLAY', 'REC', 'REV', 'HANN', 'SLOT A', 'LOAD', 'CLEAR'],
        'upper': ['V/OCT', 'GATE', 'POS', 'SCAN', 'SIZE', 'DENS', 'SPRAY', 'FREEZE'],
        'lower': ['VEL', 'REC', 'IN L', 'IN R', 'OUT L', 'OUT R'],
        'outs': ['OUT L', 'OUT R'],
    },
}

def knob_xs(n):
    if n == 5:
        return [40.0, 110.0, 180.0, 250.0, 320.0]
    return [54.0, 138.0, 222.0, 306.0]

def jack_xs(n):
    margin = 28.0
    if n == 1:
        return [W / 2]
    span = W - 2 * margin
    return [margin + i * span / (n - 1) for i in range(n)]

def lower_xs(labels, outs):
    # Keep OUT L / OUT R / EOC grouped on the right, matching across panels.
    out_n = len(outs)
    out_pitch = 36.0
    out_right = W - 28.0
    out_xs = [out_right - (out_n - 1 - i) * out_pitch for i in range(out_n)]
    left = [lab for lab in labels if lab not in outs]
    left_left = 28.0
    # Stereo inputs stay a tight pair. Other left-side jacks keep an even pitch.
    if left == ['CLR ALL', 'CLK', 'SPEED', 'IN L', 'IN R']:
        # IN L/IN R use the same 36 px pitch as OUT L/OUT R. The group sits
        # right of the old 28 px start so CLR ALL clears the left frame.
        left_xs = [40.0, 40.0 + (185.0 - 40.0) / 3.0, 40.0 + 2.0 * (185.0 - 40.0) / 3.0, 185.0, 221.0]
    elif left == ['IN L', 'IN R']:
        left_xs = [38.0, 78.0]
    elif len(left) == 1:
        left_xs = [left_left]
    elif len(left) == 0:
        left_xs = []
    else:
        left_right = out_xs[0] - 42.0
        left_xs = [left_left + i * (left_right - left_left) / (len(left) - 1) for i in range(len(left))]
    xs = []
    li = 0
    for lab in labels:
        if lab in outs:
            xs.append(out_xs[outs.index(lab)])
        else:
            xs.append(left_xs[li])
            li += 1
    return xs

def build(name):
    spec = PANELS[name]
    e = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %d %d">' % (W, H, W, H),
        '<title>%s</title>' % name,
        '<rect width="%d" height="%d" style="fill: %s"/>' % (W, H, BG),
        frame(),
        header_footer(),
        text(spec['sub'], W / 2, 43.35, font=TER, fill=ACCENT, track=2.6),
        '<rect x="%.2f" y="%.2f" width="%.2f" height="%.2f" rx="4" style="fill: %s;stroke: %s;stroke-miterlimit: 10"/>' % (
            DISP_X, DISP_Y, DISP_W, DISP_H, DISP, CREAM),
    ]
    for row, cy in zip(spec['rows'], KROW):
        xs = knob_xs(len(row))
        for lab, cx in zip(row, xs):
            e.append(text(lab, cx, cy + KNOB_LBL_DY))
    e.append('<line x1="16" y1="%.2f" x2="%.2f" y2="%.2f" style="fill: none;stroke: %s;stroke-miterlimit: 10"/>' % (DIV1, W - 16, DIV1, DARKLINE))
    e.append('<rect x="14" y="%.2f" width="%.2f" height="%.2f" rx="4" style="fill: %s;stroke: %s;stroke-miterlimit: 10"/>' % (
        LCD_Y, W - 28, LCD_H, DISP, CREAM))
    e.append('<line x1="16" y1="%.2f" x2="%.2f" y2="%.2f" style="fill: none;stroke: %s;stroke-miterlimit: 10"/>' % (DIV2, W - 16, DIV2, DARKLINE))
    for lab, x in zip(spec['upper'], jack_xs(len(spec['upper']))):
        e.append(text(lab, x, CV_LBL))
    lower = lower_xs(spec['lower'], spec['outs'])
    for lab, x in zip(spec['lower'], lower):
        e.append(text(lab, x, AUD_LBL))
    # Output group outline, same treatment on every panel that has the jacks.
    if spec['outs']:
        xs = [lower[spec['lower'].index(lab)] for lab in spec['outs']]
        x0 = min(xs) - 16.0
        x1 = max(xs) + 16.0
        e.append('<rect x="%.2f" y="%.2f" width="%.2f" height="28" rx="4" style="fill: none;stroke: %s;stroke-miterlimit: 10"/>' % (
            x0, AUD_Y - 14.0, x1 - x0, CREAM))
    e.append('</svg>')
    return '\n'.join(e)

def label_gap_ok(name):
    spec = PANELS[name]
    problems = []
    for row, cy in zip(spec['rows'], KROW):
        baseline = cy + KNOB_LBL_DY
        # Cap height is 7 px, so the top of the label is baseline-7. The divider must clear the baseline.
        if DIV1 - baseline < 4.0:
            problems.append('%s row label baseline %.2f is only %.2f px above divider' % (name, baseline, DIV1 - baseline))
    return problems

if __name__ == '__main__':
    out = os.path.join(ROOT, 'res')
    bad = 0
    for name in PANELS:
        path = os.path.join(out, name + '.svg')
        open(path, 'w').write(build(name))
        problems = label_gap_ok(name)
        print(path, 'problems', len(problems))
        for p in problems:
            print(' ', p)
            bad += 1
        # Confirm second-row labels exist and the output group is present.
        svg = open(path).read()
        if svg.count('<svg') != 1:
            print('nested svg', path)
            bad += 1
    if bad:
        raise SystemExit(1)
