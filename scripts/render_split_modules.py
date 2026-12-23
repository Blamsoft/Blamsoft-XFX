#!/usr/bin/env python3
"""Composite full-module screenshots of the three 24 HP panels."""
import math, os, io
import cairosvg
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(__file__), '..')
RES = os.path.join(ROOT, 'res')
OUT = os.environ.get('SHOT_DIR', '/opt/cursor/artifacts')
os.makedirs(OUT, exist_ok=True)
SCALE = 2
W, H = 360, 380

def svg_png(path, w, h):
    raw = cairosvg.svg2png(url=path, output_width=int(w * SCALE), output_height=int(h * SCALE))
    return Image.open(io.BytesIO(raw)).convert('RGBA')

def paste_center(dst, src, cx, cy):
    x = int(cx * SCALE - src.size[0] / 2)
    y = int(cy * SCALE - src.size[1] / 2)
    dst.alpha_composite(src, (x, y))

def rotate_knob(img, turns):
    # turns 0..1 maps to -135..+135 degrees, matching the XFX knob.
    angle = -135 + 270 * turns
    return img.rotate(-angle, resample=Image.BICUBIC, expand=False)

def font(size):
    for path in (
        '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',
        os.path.join(RES, 'fonts', 'Barlow-ExtraBold.ttf'),
    ):
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()

def seg_font(size):
    path = os.path.join(RES, 'Segment14.ttf')
    if os.path.exists(path):
        return ImageFont.truetype(path, size)
    return font(size)

def jack_xs(n):
    margin = 28.0
    return [margin + i * (W - 2 * margin) / (n - 1) for i in range(n)]

def knob_xs(n):
    if n == 5:
        return [40.0, 110.0, 180.0, 250.0, 320.0]
    return [54.0, 138.0, 222.0, 306.0]

def lower_xs(labels, outs):
    out_n = len(outs)
    out_pitch = 36.0
    out_right = W - 28.0
    out_xs = [out_right - (out_n - 1 - i) * out_pitch for i in range(out_n)]
    left = [lab for lab in labels if lab not in outs]
    left_left = 28.0
    if left == ['CLR ALL', 'CLK', 'SPEED', 'IN L', 'IN R']:
        left_xs = [40.0, 40.0 + (185.0 - 40.0) / 3.0, 40.0 + 2.0 * (185.0 - 40.0) / 3.0, 185.0, 221.0]
    elif left == ['IN L', 'IN R']:
        left_xs = [38.0, 78.0]
    else:
        left_right = out_xs[0] - 42.0
        left_xs = [left_left + i * (left_right - left_left) / max(1, len(left) - 1) for i in range(len(left))]
    xs, li = [], 0
    for lab in labels:
        if lab in outs:
            xs.append(out_xs[outs.index(lab)])
        else:
            xs.append(left_xs[li]); li += 1
    return xs

def wave(draw, x, y, w, h, seed, color):
    mid = y + h * 0.55
    pts_top, pts_bot = [], []
    for i in range(97):
        t = i / 96
        env = 0.25 + 0.7 * abs(math.sin(t * math.pi * (2.2 + seed)))
        env *= 0.55 + 0.45 * abs(math.sin(t * 17 + seed))
        px = x + t * w
        pts_top.append((px, mid - env * h * 0.38))
        pts_bot.append((px, mid + env * h * 0.38))
    draw.polygon(pts_top + pts_bot[::-1], fill=color)

def lcd_glyph_width(ch, font_px):
    w = 5.4
    if ch == ' ':
        w = 3.4
    elif ch in '/-I1.':
        w = 3.8
    elif ch == '2':
        w = 5.2
    return w * (font_px / 9.0)

def lcd_label_width(text, font_px):
    return sum(lcd_glyph_width(ch, font_px) for ch in text) * 1.15

def lcd_layout(names):
    # Same proportional layout as LcdStrip: widest label, 4 px text pad, font shrinks only if needed.
    x0, bw = 14.0, 332.0
    strip_pad, gap, text_pad = 2.0, 3.0, 4.0
    n = len(names)
    avail = bw - 2 * strip_pad - (n - 1) * gap
    font_px = 9.0
    widths = []
    for _ in range(6):
        widths = [lcd_label_width(name, font_px) + 2 * text_pad for name in names]
        if sum(widths) <= avail or font_px <= 7.0:
            break
        font_px -= 0.5
    need = sum(widths)
    extra = max(0.0, avail - need)
    xs, ws = [], []
    x = x0 + strip_pad
    for w in widths:
        grown = w + (extra * (w / need) if need > 1 else 0.0)
        xs.append(x)
        ws.append(grown)
        x += grown + gap
    return xs, ws, font_px

def lcd(draw, names, lit):
    y0 = 218
    xs, ws, font_px = lcd_layout(names)
    f = seg_font(max(1, int(round(font_px * SCALE))))
    for i, name in enumerate(names):
        x, cw = xs[i], ws[i]
        col = (255, 206, 58) if i in lit else (198, 198, 198)
        if name == 'PLAY' and i in lit:
            col = (60, 200, 106)
        box = [x * SCALE, (y0 + 4) * SCALE, (x + cw) * SCALE, (y0 + 22) * SCALE]
        draw.rounded_rectangle(box, radius=4 * SCALE, outline=col, width=max(1, SCALE))
        draw.text(((x + cw / 2) * SCALE, (y0 + 13) * SCALE), name, fill=col, font=f, anchor='mm')
        # Fail the render if the drawn label meets the cell border.
        tb = draw.textbbox(((x + cw / 2) * SCALE, (y0 + 13) * SCALE), name, font=f, anchor='mm')
        if tb[0] < box[0] + 3 * SCALE or tb[2] > box[2] - 3 * SCALE:
            raise SystemExit('LCD label %r overflows its cell (text %.1f..%.1f cell %.1f..%.1f)' % (
                name, tb[0], tb[2], box[0], box[2]))

def screws(draw):
    for cx, cy in ((15, 15), (W - 15, 15), (15, H - 15), (W - 15, H - 15)):
        r = 7
        draw.ellipse([(cx - r) * SCALE, (cy - r) * SCALE, (cx + r) * SCALE, (cy + r) * SCALE], fill=(176, 176, 176), outline=(90, 90, 90))
        draw.line([(cx - 4) * SCALE, cy * SCALE, (cx + 4) * SCALE, cy * SCALE], fill=(70, 70, 70), width=SCALE)
        draw.line([cx * SCALE, (cy - 4) * SCALE, cx * SCALE, (cy + 4) * SCALE], fill=(70, 70, 70), width=SCALE)

MODULES = {
    'xfx-sampler': {
        'panel': 'XFXSamplerPanel.svg',
        'rows': [4, 4],
        'turns': [0.5, 0.0, 1.0, 0.8, 0.13, 0.4, 0.0, 0.2],
        'lcd': ['PLAY', 'REC', 'REV', 'ONE-SHOT', 'SLOT A', 'LOAD', 'CLEAR'],
        'lit': {0, 3, 4},
        'upper': 8,
        'lower': ['IN L', 'IN R', 'OUT L', 'OUT R', 'EOC'],
        'outs': ['OUT L', 'OUT R', 'EOC'],
        'kind': 'sampler',
    },
    'xfx-looper': {
        'panel': 'XFXLooperPanel.svg',
        'rows': [4, 4],
        'turns': [0.5, 0.7, 0.0, 1.0, 0.45, 0.6, 0.85, 0.7],
        'lcd': ['PLAY', 'REC/DUB', 'A/B SWAP', 'REV', '2X', '/2', 'UNDO', 'CLEAR', 'SYNC'],
        'lit': {0, 8},
        'upper': 8,
        'lower': ['CLR ALL', 'CLK', 'SPEED', 'IN L', 'IN R', 'OUT L', 'OUT R', 'EOC'],
        'outs': ['OUT L', 'OUT R', 'EOC'],
        'kind': 'looper',
    },
    'xfx-granular': {
        'panel': 'XFXGranularPanel.svg',
        'rows': [5, 4],
        'turns': [0.35, 0.55, 0.4, 0.6, 0.25, 0.5, 0.2, 0.45, 0.7],
        'lcd': ['FREEZE', 'PLAY', 'REC', 'REV', 'HANN', 'SLOT A', 'LOAD', 'CLEAR'],
        'lit': {0, 1, 4, 5},
        'upper': 8,
        'lower': ['VEL', 'REC', 'IN L', 'IN R', 'OUT L', 'OUT R'],
        'outs': ['OUT L', 'OUT R'],
        'kind': 'granular',
    },
}

def render(name, spec):
    panel = svg_png(os.path.join(RES, spec['panel']), W, H)
    img = Image.new('RGBA', (W * SCALE, H * SCALE), (32, 32, 32, 255))
    img.alpha_composite(panel)
    draw = ImageDraw.Draw(img)
    knob = svg_png(os.path.join(RES, 'XFXSamplerKnob.svg'), 25.78, 25.78)
    port = svg_png(os.path.join(RES, 'XFXSamplerPort.svg'), 24.43, 21.16)
    # display art
    dx, dy, dw, dh = 16, 50, 328, 70
    if spec['kind'] == 'looper':
        wave(draw, (dx + 14) * SCALE, (dy + 14) * SCALE, (dw - 20) * SCALE, 24 * SCALE, 1.0, (167, 139, 250, 120))
        wave(draw, (dx + 14) * SCALE, (dy + 40) * SCALE, (dw - 20) * SCALE, 24 * SCALE, 2.2, (167, 139, 250, 70))
    else:
        wave(draw, (dx + 6) * SCALE, (dy + 14) * SCALE, (dw - 12) * SCALE, (dh - 18) * SCALE, 1.4, (167, 139, 250, 130))
    if spec['kind'] == 'sampler':
        for s in range(8):
            x = dx + 8 + s * (dw - 16) / 8
            draw.line([(x * SCALE, (dy + 16) * SCALE), (x * SCALE, (dy + dh - 4) * SCALE)], fill=(244, 244, 230, 140), width=SCALE)
        draw.line([((dx + 8 + 3.2 * (dw - 16) / 8) * SCALE, (dy + 14) * SCALE), ((dx + 8 + 3.2 * (dw - 16) / 8) * SCALE, (dy + dh - 3) * SCALE)], fill=(244, 244, 230), width=SCALE)
    if spec['kind'] == 'granular':
        for i, (gx, gy, r) in enumerate(((140, 86, 4), (158, 78, 6), (172, 90, 3), (188, 82, 5), (200, 94, 4))):
            draw.ellipse([(gx - r) * SCALE, (gy - r) * SCALE, (gx + r) * SCALE, (gy + r) * SCALE], fill=(196, 181, 253, 210))
        draw.line([(168 * SCALE, (dy + 12) * SCALE), (168 * SCALE, (dy + dh - 3) * SCALE)], fill=(244, 244, 230), width=SCALE)
    # knobs
    ti = 0
    for row, n in enumerate(spec['rows']):
        cy = 138 if row == 0 else 184
        for i, cx in enumerate(knob_xs(n)):
            paste_center(img, rotate_knob(knob, spec['turns'][ti]), cx, cy)
            ti += 1
    lcd(draw, spec['lcd'], spec['lit'])
    for i, x in enumerate(jack_xs(spec['upper'])):
        paste_center(img, port, x, 278.5)
    for x in lower_xs(spec['lower'], spec['outs']):
        paste_center(img, port, x, 325.0)
    screws(draw)
    path = os.path.join(OUT, name + '.png')
    img.save(path)
    print(path, img.size)
    return img

if __name__ == '__main__':
    shots = [render(name, spec) for name, spec in MODULES.items()]
    gap = 16 * SCALE
    side = Image.new('RGBA', (sum(s.size[0] for s in shots) + gap * 4, shots[0].size[1] + gap * 2), (16, 16, 16, 255))
    x = gap
    for s in shots:
        side.alpha_composite(s, (x, gap))
        x += s.size[0] + gap
    path = os.path.join(OUT, 'xfx-three-modules-side-by-side.png')
    side.save(path)
    print(path, side.size)
