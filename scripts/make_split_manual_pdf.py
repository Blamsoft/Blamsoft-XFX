#!/usr/bin/env python3
"""Build the illustrated three-module manual PDF in the Blamsoft manual style."""
import os
import re
from fpdf import FPDF

ROOT = os.path.join(os.path.dirname(__file__), '..')
DOCS = os.path.join(ROOT, 'docs')
SRC = os.path.join(DOCS, 'XFX-Sampler-manual.md')
OUT = os.path.join(DOCS, 'XFX-Sampler-manual.pdf')
LOGO = os.path.join(DOCS, 'images', 'xfx-sampler', 'blamsoft-logo.png')

INK = (32, 32, 36)
MUTED = (90, 90, 98)
RULE = (180, 180, 186)
ACCENT = (120, 96, 196)


def clean(text):
    return (text.replace('`', '')
                .replace('**', '')
                .replace('\u2014', '-')
                .replace('\u2013', '-')
                .replace('\u2019', "'")
                .replace('\u201c', '"')
                .replace('\u201d', '"')
                .replace('\u00d7', 'x')
                .replace('\u2212', '-'))


class ManualPDF(FPDF):
    def header(self):
        if self.page_no() == 1:
            return
        self.set_font('Helvetica', '', 8)
        self.set_text_color(*MUTED)
        self.set_xy(18, 10)
        self.cell(0, 5, 'User Manual    XFX Sampler, Looper, and Granular    VCV Rack 2    2.0.7-beta7')
        self.set_draw_color(*RULE)
        self.line(18, 16, 194, 16)
        self.set_y(20)

    def footer(self):
        if self.page_no() == 1:
            return
        self.set_y(-14)
        self.set_draw_color(*RULE)
        self.line(18, self.get_y(), 194, self.get_y())
        self.set_font('Helvetica', '', 8)
        self.set_text_color(*MUTED)
        self.cell(0, 8, '(c) 2026 Blamsoft, Inc. All rights reserved.', align='L')
        self.set_x(18)
        self.cell(0, 8, str(self.page_no()), align='R')


def write(pdf, text, size=10, style='', h=5, color=INK):
    pdf.set_x(pdf.l_margin)
    pdf.set_font('Helvetica', style, size)
    pdf.set_text_color(*color)
    pdf.multi_cell(pdf.epw, h, text)


def add_image(pdf, rel, alt):
    path = os.path.join(DOCS, rel)
    if not os.path.exists(path):
        raise SystemExit('missing image ' + path)
    # Keep panel shots readable without forcing a page break for every crop.
    max_w = pdf.epw
    from PIL import Image
    with Image.open(path) as im:
        aspect = im.size[1] / float(im.size[0])
    draw_w = 118 if rel.endswith('full-panel.png') else max_w
    draw_h = draw_w * aspect
    if draw_h > 118:
        draw_h = 118
        draw_w = draw_h / aspect
    pdf.ln(1)
    if pdf.get_y() + draw_h + 8 > pdf.h - 20:
        pdf.add_page()
    x = pdf.l_margin + (pdf.epw - draw_w) / 2
    y = pdf.get_y()
    pdf.image(path, x=x, y=y, w=draw_w, h=draw_h)
    pdf.set_y(y + draw_h + 1)
    if alt:
        pdf.set_font('Helvetica', '', 8)
        pdf.set_text_color(*MUTED)
        pdf.set_x(pdf.l_margin)
        pdf.multi_cell(pdf.epw, 4, alt, align='C')
    pdf.ln(1)


def main():
    pdf = ManualPDF(format='Letter')
    pdf.set_auto_page_break(auto=True, margin=18)
    pdf.set_margins(18, 20, 18)

    pdf.add_page()
    pdf.set_auto_page_break(auto=False)
    if os.path.exists(LOGO):
        pdf.image(LOGO, x=58, y=28, w=96)
    pdf.set_y(68)
    write(pdf, 'User Manual', 12, '', 7, MUTED)
    write(pdf, 'XFX Sampler, XFX Looper, and XFX Granular', 16, 'B', 8)
    write(pdf, 'VCV Rack 2    2.0.7-beta7', 11, '', 6, MUTED)
    pdf.image(os.path.join(DOCS, 'images/xfx-sampler/full-panel.png'), x=16, y=108, w=56)
    pdf.image(os.path.join(DOCS, 'images/xfx-looper/full-panel.png'), x=77, y=108, w=56)
    pdf.image(os.path.join(DOCS, 'images/xfx-granular/full-panel.png'), x=138, y=108, w=56)
    pdf.set_xy(18, 250)
    write(pdf, '(c) 2026 Blamsoft, Inc. All rights reserved.', 9, '', 5, MUTED)
    pdf.set_auto_page_break(auto=True, margin=18)

    pdf.add_page()
    src = open(SRC, encoding='utf-8').read().splitlines()
    image_re = re.compile(r'!\[(.*?)\]\((.*?)\)')
    skip_title = True
    for raw in src:
        line = raw.rstrip()
        match = image_re.fullmatch(line)
        if match:
            add_image(pdf, match.group(2), match.group(1))
            continue
        if line.startswith('|'):
            cells = [clean(c.strip()) for c in line.strip('|').split('|')]
            if all(set(c) <= set('-: ') for c in cells):
                continue
            write(pdf, ' | '.join(cells), 8, '', 4.2)
            continue
        if not line:
            pdf.ln(1.6)
            continue
        if line.startswith('# '):
            if skip_title:
                skip_title = False
                write(pdf, clean(line[2:]), 16, 'B', 8)
                pdf.ln(1)
            continue
        if line.startswith('## '):
            pdf.ln(2)
            write(pdf, clean(line[3:]), 13, 'B', 7, ACCENT)
            pdf.ln(1)
            continue
        if line.startswith('### '):
            pdf.ln(1)
            write(pdf, clean(line[4:]), 11, 'B', 6)
            pdf.ln(0.4)
            continue
        if line.startswith('- '):
            write(pdf, '- ' + clean(line[2:]))
            continue
        # Drop markdown links down to their label.
        text = re.sub(r'\[(.*?)\]\((.*?)\)', r'\1', line)
        write(pdf, clean(text))

    pdf.output(OUT)
    print(OUT, 'pages', pdf.page_no())


if __name__ == '__main__':
    main()
