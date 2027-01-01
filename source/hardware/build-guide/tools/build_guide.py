"""GLYPH build guide, in the style of a LEGO manual: HTML pages (A4
landscape) that tools/print_guide.mjs prints to PDF.
    python tools/build_guide.py      ->  out/guide.html + out/img/
Photos come from the original guide (photos/, transparent backgrounds; parts/
cut from its parts photo with split_parts.py) and the 3MF (3mf/). Marks (arrows, rings, labels) are drawn here, in the photo's
own pixel coordinates, so they stay put when a photo is cropped or scaled.
"""
import html
import os

from PIL import Image, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'out')
IMG = os.path.join(OUT, 'img')
os.makedirs(IMG, exist_ok=True)

PANEL = (255, 255, 255)   # photo cards
CALLOUT = (221, 234, 247)  # parts boxes
MAX_SIDE = 1500

_cache = {}


def flat(src, bg, pad=0.06, shadow=True, max_side=MAX_SIDE, crop=None):
    """Crops a transparent photo to its content, lays it on a flat colour
    with a soft shadow and saves a JPEG. Returns (file, w, h, x0, y0, scale)
    so marks in source pixels can be moved onto the saved image."""
    key = (src, bg, pad, shadow, max_side, crop)
    if key in _cache:
        return _cache[key]
    im = Image.open(os.path.join(ROOT, src)).convert('RGBA')
    if crop:
        box = crop
    else:
        box = im.getchannel('A').point(lambda v: 255 if v > 24 else 0).getbbox() or (0, 0, *im.size)
    x0, y0, x1, y1 = box
    p = round(max(x1 - x0, y1 - y0) * pad)
    x0, y0, x1, y1 = max(0, x0 - p), max(0, y0 - p), min(im.width, x1 + p), min(im.height, y1 + p)
    im = im.crop((x0, y0, x1, y1))
    s = min(1.0, max_side / max(im.size))
    if s < 1:
        im = im.resize((round(im.width * s), round(im.height * s)), Image.LANCZOS)
    out = Image.new('RGBA', im.size, bg + (255,))
    if shadow:
        a = im.getchannel('A').filter(ImageFilter.GaussianBlur(max(2, im.width // 90)))
        sh = Image.new('RGBA', im.size, (20, 30, 50, 0))
        sh.putalpha(a.point(lambda v: v * 0.28))
        out.alpha_composite(sh, (0, max(2, im.width // 150)))
    out.alpha_composite(im)
    stem = os.path.splitext(src.replace(os.sep, '/'))[0].replace('/', '_')
    name = stem + ('_c' if bg == CALLOUT else '') + (f'_{max_side}' if max_side != MAX_SIDE else '') + '.jpg'
    out.convert('RGB').save(os.path.join(IMG, name), quality=86, optimize=True)
    r = ('img/' + name, out.width, out.height, x0, y0, s)
    _cache[key] = r
    return r


# ---------------------------------------------------------------- marks --
ACC = '#ff5a1f'


class Marks:
    """SVG marks in source-photo coordinates."""

    def __init__(self, info):
        self.f, self.w, self.h, self.x0, self.y0, self.s = info
        self.u = max(self.w, self.h) / 100  # one 'unit' = 1% of the photo
        self.parts = []

    def p(self, x, y):
        return ((x - self.x0) * self.s, (y - self.y0) * self.s)

    def arrow(self, x1, y1, x2, y2, bend=0.0):
        (ax, ay), (bx, by) = self.p(x1, y1), self.p(x2, y2)
        u = self.u
        dx, dy = bx - ax, by - ay
        ln = (dx * dx + dy * dy) ** 0.5 or 1
        nx, ny = dx / ln, dy / ln
        # stop the shaft under the head
        hl = 4.2 * u
        sx, sy = bx - nx * hl * 0.8, by - ny * hl * 0.8
        cx, cy = (ax + sx) / 2 - ny * bend * ln, (ay + sy) / 2 + nx * bend * ln
        d = f'M{ax:.1f},{ay:.1f} Q{cx:.1f},{cy:.1f} {sx:.1f},{sy:.1f}'
        # head direction follows the curve's end
        tx, ty = sx - cx, sy - cy
        tl = (tx * tx + ty * ty) ** 0.5 or 1
        tx, ty = tx / tl, ty / tl
        hw = 2.6 * u
        pts = [(bx, by), (bx - tx * hl - ty * hw, by - ty * hl + tx * hw), (bx - tx * hl + ty * hw, by - ty * hl - tx * hw)]
        poly = ' '.join(f'{x:.1f},{y:.1f}' for x, y in pts)
        self.parts.append(
            f'<path d="{d}" fill="none" stroke="#fff" stroke-width="{2.6 * u:.1f}" stroke-linecap="round"/>'
            f'<polygon points="{poly}" fill="#fff" stroke="#fff" stroke-width="{1.1 * u:.1f}" stroke-linejoin="round"/>'
            f'<path d="{d}" fill="none" stroke="{ACC}" stroke-width="{1.5 * u:.1f}" stroke-linecap="round"/>'
            f'<polygon points="{poly}" fill="{ACC}"/>')
        return self

    def ring(self, x, y, r, dash=False):
        (cx, cy), u = self.p(x, y), self.u
        rr = r * self.s
        da = f' stroke-dasharray="{2.2 * u:.1f} {1.4 * u:.1f}"' if dash else ''
        self.parts.append(
            f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="{rr:.1f}" fill="none" stroke="#fff" stroke-width="{1.7 * u:.1f}"/>'
            f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="{rr:.1f}" fill="none" stroke="{ACC}" stroke-width="{0.9 * u:.1f}"{da}/>')
        return self

    def tag(self, x, y, text, to=None, anchor='middle', dark=False):
        """A label pill at (x, y), with a leader line to `to`."""
        (cx, cy), u = self.p(x, y), self.u
        fs = 3.1 * u
        lines = text.split('\n')
        wch = max(len(t) for t in lines) * fs * 0.56 + 2.6 * u
        hh = len(lines) * fs * 1.22 + 1.6 * u
        if anchor == 'start':
            bx = cx
        elif anchor == 'end':
            bx = cx - wch
        else:
            bx = cx - wch / 2
        by = cy - hh / 2
        # keep the whole label on the photo
        bx = min(max(bx, 0.8 * u), self.w - wch - 0.8 * u)
        by = min(max(by, 0.8 * u), self.h - hh - 0.8 * u)
        cx, cy = bx + wch / 2, by + hh / 2
        if to:
            tx, ty = self.p(*to)
            self.parts.append(
                f'<line x1="{cx:.1f}" y1="{cy:.1f}" x2="{tx:.1f}" y2="{ty:.1f}" stroke="#fff" stroke-width="{1.4 * u:.1f}" stroke-linecap="round"/>'
                f'<line x1="{cx:.1f}" y1="{cy:.1f}" x2="{tx:.1f}" y2="{ty:.1f}" stroke="#14213d" stroke-width="{0.55 * u:.1f}" stroke-linecap="round"/>'
                f'<circle cx="{tx:.1f}" cy="{ty:.1f}" r="{1.1 * u:.1f}" fill="#14213d" stroke="#fff" stroke-width="{0.5 * u:.1f}"/>')
        bgc, fgc = ('#14213d', '#fff') if dark else ('#fff', '#14213d')
        self.parts.append(
            f'<rect x="{bx:.1f}" y="{by:.1f}" width="{wch:.1f}" height="{hh:.1f}" rx="{hh / 2 if len(lines) == 1 else 1.6 * u:.1f}" '
            f'fill="{bgc}" stroke="#14213d" stroke-width="{0.45 * u:.1f}"/>')
        for i, t in enumerate(lines):
            ty = by + 0.8 * u + fs * 1.22 * (i + 0.5) + fs * 0.36
            self.parts.append(
                f'<text x="{bx + wch / 2:.1f}" y="{ty:.1f}" font-size="{fs:.1f}" text-anchor="middle" '
                f'font-weight="800" fill="{fgc}">{html.escape(t)}</text>')
        return self

    def click(self, x, y, size=1.0):
        (cx, cy), u = self.p(x, y), self.u * size
        import math
        pts = []
        for i in range(24):
            r = (7.5 if i % 2 == 0 else 5.2) * u
            a = math.pi * 2 * i / 24
            pts.append(f'{cx + r * math.cos(a):.1f},{cy + r * math.sin(a) * 0.72:.1f}')
        self.parts.append(
            f'<polygon points="{" ".join(pts)}" fill="#ffd21f" stroke="#14213d" stroke-width="{0.5 * u:.1f}" stroke-linejoin="round"/>'
            f'<text x="{cx:.1f}" y="{cy + 1.15 * u:.1f}" font-size="{3.2 * u:.1f}" text-anchor="middle" font-weight="900" '
            f'fill="#14213d" font-style="italic">CLICK!</text>')
        return self

    def push(self, x, y, angle=90, label=None):
        """A short, fat arrow ending at (x, y): press here."""
        import math
        (cx, cy), u = self.p(x, y), self.u
        a = math.radians(angle)
        dx, dy = math.cos(a), math.sin(a)
        L = 9 * u
        sx, sy = cx - dx * L, cy - dy * L
        self.parts.append(f'<g>')
        self.arrow(*self._inv(sx, sy), x, y)
        self.parts.append('</g>')
        if label:
            self.tag(*self._inv(sx - dx * 3.5 * u, sy - dy * 3.5 * u), label, dark=True)
        return self

    def cut(self, x, y1, y2):
        (cx, a), (_, b) = self.p(x, y1), self.p(x, y2)
        u = self.u
        self.parts.append(
            f'<line x1="{cx:.1f}" y1="{a:.1f}" x2="{cx:.1f}" y2="{b:.1f}" stroke="#fff" stroke-width="{1.6 * u:.1f}" stroke-linecap="round"/>'
            f'<line x1="{cx:.1f}" y1="{a:.1f}" x2="{cx:.1f}" y2="{b:.1f}" stroke="{ACC}" stroke-width="{0.8 * u:.1f}" '
            f'stroke-dasharray="{1.6 * u:.1f} {1.1 * u:.1f}" stroke-linecap="round"/>')
        return self

    def turn(self, x, y, r):
        """A curved 'screw it on' arrow around (x, y)."""
        import math
        (cx, cy), u = self.p(x, y), self.u
        rr = r * self.s
        a0, a1 = math.radians(200), math.radians(500)
        pts = []
        for i in range(25):
            a = a0 + (a1 - a0) * i / 24
            pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a) * 0.45))
        d = 'M' + ' L'.join(f'{px:.1f},{py:.1f}' for px, py in pts[:-2])
        (ex, ey), (fx, fy) = pts[-3], pts[-1]
        tx, ty = fx - ex, fy - ey
        tl = (tx * tx + ty * ty) ** 0.5 or 1
        tx, ty = tx / tl, ty / tl
        hl, hw = 3.6 * u, 2.4 * u
        poly = f'{fx + tx * hl * 0.3:.1f},{fy + ty * hl * 0.3:.1f} {ex - ty * hw:.1f},{ey + tx * hw:.1f} {ex + ty * hw:.1f},{ey - tx * hw:.1f}'
        self.parts.append(
            f'<path d="{d}" fill="none" stroke="#fff" stroke-width="{2.5 * u:.1f}" stroke-linecap="round"/>'
            f'<path d="{d}" fill="none" stroke="{ACC}" stroke-width="{1.4 * u:.1f}" stroke-linecap="round"/>'
            f'<polygon points="{poly}" fill="{ACC}" stroke="#fff" stroke-width="{0.5 * u:.1f}"/>')
        return self

    def _inv(self, px, py):
        return (px / self.s + self.x0, py / self.s + self.y0)

    def svg(self, cls=''):
        return (f'<svg class="photo {cls}" viewBox="0 0 {self.w} {self.h}" xmlns="http://www.w3.org/2000/svg">'
                f'<image href="{self.f}" width="{self.w}" height="{self.h}"/>' + ''.join(self.parts) + '</svg>')


def photo(src, marks=None, **kw):
    m = Marks(flat(src, PANEL, **kw))
    if marks:
        marks(m)
    return m


# ---------------------------------------------------------------- parts --
PARTS = {
    'lilygo': ('parts/c11.webp', 'LilyGO T3S3 E-Paper'),
    'gps': ('parts/c12.webp', 'SparkFun GNSS SAM-M8Q'),
    'imu': ('parts/c07.webp', 'Adafruit LSM6DSOX + LIS3MDL'),
    'sht': ('parts/c10.webp', 'Adafruit SHT40'),
    'buttons': ('parts/c14.webp', 'Arduino Modulino Buttons'),
    'sd': ('parts/c09.webp', 'microSD card, 8 or 16 GB'),
    'qwiic': ('parts/c02.webp', 'Qwiic cable, 50 mm'),
    'cell': ('parts/b03.webp', '18650 cell, 3400 mAh'),
    'holder': ('parts/c13.webp', '18650 holder'),
    'terminal': ('parts/c08.webp', '2-pin screw terminal'),
    'batcable': ('parts/b01.webp', 'Battery cable (LilyGO plug)'),
    'flex': ('parts/b02.webp', 'Bluetooth / Wi-Fi antenna'),
    'lora': ('parts/c15.webp', 'LoRa antenna'),
    'case': ('parts/c00.webp', 'Case'),
    'lid': ('parts/c01.webp', 'Lid'),
    'cover': ('parts/b00.webp', 'Button cover'),
}


def part_img(key, h=None):
    f, w, hh, *_ = flat(PARTS[key][0], CALLOUT, pad=0.08, shadow=True, max_side=520)
    return f'<img src="{f}" alt="{html.escape(PARTS[key][1])}">'


def asm_img(src):
    f, *_ = flat(src, CALLOUT, pad=0.05, shadow=True, max_side=700)
    return f'<img src="{f}" alt="">'


def callout(items, asm=None):
    """LEGO parts box: [(key, qty)], plus an optional thumbnail of what
    you built so far."""
    cells = []
    if asm:
        cells.append(f'<div class="pc asm">{asm_img(asm)}</div>')
    for key, q in items:
        cells.append(f'<div class="pc">{part_img(key)}<b>{q}x</b></div>')
    return '<div class="callout">' + ''.join(cells) + '</div>'


# ---------------------------------------------------------------- icons --
ICON = {
    'warn': '<svg viewBox="0 0 40 36"><path d="M20 2 L38 34 H2 Z" fill="#ffd21f" stroke="#14213d" stroke-width="2.6" stroke-linejoin="round"/>'
            '<rect x="18" y="12" width="4" height="12" rx="2" fill="#14213d"/><circle cx="20" cy="29" r="2.3" fill="#14213d"/></svg>',
    'ok': '<svg viewBox="0 0 40 40"><circle cx="20" cy="20" r="18" fill="#22a45d"/><path d="M11 21 L17.5 27.5 L29.5 14" fill="none" stroke="#fff" stroke-width="4.4" stroke-linecap="round" stroke-linejoin="round"/></svg>',
    'stop': '<svg viewBox="0 0 40 40"><circle cx="20" cy="20" r="18" fill="#e5322d"/><path d="M13 13 L27 27 M27 13 L13 27" stroke="#fff" stroke-width="4.4" stroke-linecap="round"/></svg>',
    'click': '<svg viewBox="0 0 60 40"><polygon points="30,1 35,10 46,4 44,15 58,15 48,22 57,31 44,29 44,39 35,32 30,39 25,32 16,39 16,29 3,31 12,22 2,15 16,15 14,4 25,10" fill="#ffd21f" stroke="#14213d" stroke-width="1.8" stroke-linejoin="round"/></svg>',
    'tool': '<svg viewBox="0 0 40 40"><circle cx="20" cy="20" r="18" fill="#14213d"/><path d="M12 28 L22 18 M22 18 a6 6 0 1 0 6 -6 l-3 3 l-3 -3 l3 -3 a6 6 0 0 0 -3 9" fill="none" stroke="#fff" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/></svg>',
}


def note(kind, text):
    return f'<div class="note {kind}"><i>{ICON[kind]}</i><span>{text}</span></div>'


# ---------------------------------------------------------------- pages --
pages = []
STEP_COUNT = 16
GLANCE = {}  # step -> photo of the finished step, for the overview


def page(body, cls=''):
    pages.append((cls, body))


def step(n, title, parts_html, panels, notes='', cols=None, cont=False):
    cols = cols or len(panels)
    fig = []
    for i, (m, cap, *rest) in enumerate(panels):
        sub = f'<span class="sub">{i + 1}</span>' if len(panels) > 1 else ''
        extra = rest[0] if rest else ''
        if 'done' in extra:
            GLANCE[n] = m.f
        fig.append(f'<figure class="panel {extra}">{sub}{m.svg()}<figcaption>{cap}</figcaption></figure>')
    head = (f'<header class="sh"><div class="num">{n}</div>'
            f'<div class="tt"><h2>{title}</h2>{"<p class=cont>continued</p>" if cont else ""}</div>{parts_html}</header>')
    page(head + f'<div class="panels c{cols}">' + ''.join(fig) + '</div>' + (f'<div class="notes">{notes}</div>' if notes else ''), 'step')


# 1 ---------------------------------------------------------------------
step(1, 'Trim the screw terminal', callout([('terminal', 1)]), [
    (photo('photos/p03_0.webp', lambda m: m.cut(506, 540, 645).tag(640, 470, 'Cut both legs', to=(535, 560))),
     'Cut off both metal legs, flush with the plastic.'),
    (photo('photos/p03_1.webp'), 'Like this. Nothing sticks out.', 'done'),
], note('tool', 'Flush cutters or side cutters.'))

# 2 ---------------------------------------------------------------------
step(2, 'Wire the battery holder', callout([('holder', 1), ('batcable', 1), ('terminal', 1)]), [
    (photo('photos/p04_0.webp', lambda m: m.ring(622, 545, 70)
           .tag(470, 400, 'black + black', to=(605, 520)).tag(800, 470, 'red + red', to=(640, 560))),
     'Into one side of the terminal: both <b>black</b> wires.<br>Into the other side: both <b>red</b> wires. Tighten both screws.'),
    (photo('photos/p04_1.webp', lambda m: m.ring(470, 420, 85).tag(640, 300, 'tape', to=(500, 380))),
     'Wrap the terminal in insulating tape.', 'done'),
], note('warn', '<b>Red with red, black with black.</b> Swapped wires can destroy the board.')
   + note('ok', 'Tug each wire gently: none comes out.'))

# 3 ---------------------------------------------------------------------
step(3, 'Plug the battery into the LilyGO', callout([('lilygo', 1)], asm='photos/p04_1.webp'), [
    (photo('photos/p05_0.webp', lambda m: m.arrow(150, 600, 345, 175, bend=-0.25).ring(352, 140, 45)),
     'Plug the battery cable into this socket.'),
    (photo('photos/p05_1.webp', lambda m: m.ring(420, 255, 110).tag(700, 470, 'ridge on top', to=(420, 195))),
     'The ridge in the middle of the plug faces up.'),
], note('stop', '<b>Don\'t force it.</b> If it won\'t go in, turn the plug over.'))

# 4 ---------------------------------------------------------------------
step(4, 'Join the GPS and the SHT40', callout([('gps', 1), ('sht', 1), ('qwiic', 1)]), [
    (photo('photos/p06_0.webp'), 'Plug one Qwiic cable between the two boards.'),
    (photo('photos/p06_1.webp', lambda m: m.ring(365, 455, 40).tag(330, 300, 'coin cell: top left', to=(365, 430))
           .tag(1150, 700, 'text upright\nholes at the bottom', to=(1120, 585))),
     'Turn them exactly like this.', 'done'),
], note('warn', 'GPS: the small coin cell is <b>top left</b>. SHT40: you can read the text, and the VIN · GND · SDA holes are <b>at the bottom</b>.')
   + note('stop', '<b>Don\'t force the plugs.</b> They only fit one way.'))

# 5 ---------------------------------------------------------------------
step(5, 'Connect the IMU', callout([('imu', 1), ('qwiic', 1)], asm='photos/p05_0.webp'), [
    (photo('photos/p07_0.webp'), 'Plug a Qwiic cable into the IMU and into the free socket on the LilyGO.'),
    (photo('photos/p07_1.webp', lambda m: m.ring(427, 190, 70).tag(430, 360, 'text upright\nholes at the bottom', to=(427, 225))),
     'Same rule: text upright, holes at the bottom.', 'done'),
])

# 6 ---------------------------------------------------------------------
step(6, 'Fit the Bluetooth / Wi-Fi antenna', callout([('flex', 1)], asm='photos/p07_1.webp'), [
    (photo('photos/p08_0.webp'), 'Take the small flat antenna.'),
    (photo('photos/p08_1.webp', lambda m: m.arrow(640, 120, 515, 350).ring(510, 365, 34)),
     'Press its round plug onto the tiny socket by the ESP32 module until it snaps on.', 'done'),
], note('ok', 'Pull the cable lightly: the plug stays on.'))

# 7 ---------------------------------------------------------------------
step(7, 'Put the board in the case', callout([('case', 1)], asm='photos/p08_0.webp'), [
    (photo('photos/p09_0.webp'), 'Everything you have built, and the case.'),
    (photo('photos/p10_0.webp', lambda m: m.arrow(1000, 150, 760, 330)),
     'Screen down, slide the board into its slot. Go gently at first.'),
], note('warn', '<b>This is the hardest step.</b> Take your time.'))

step(7, 'Put the board in the case', '', [
    (photo('photos/p11_0.webp', lambda m: m.push(386, 262, 90).push(785, 294, 90).click(960, 520)),
     'Press with two fingers on these two spots until you hear a <b>click</b>.'),
    (photo('photos/p11_1.webp', lambda m: m.ring(665, 445, 75).tag(880, 250, 'antenna port', to=(680, 420))),
     'The gold antenna port comes out of the hole on top.', 'done'),
], note('warn', 'It can take a firm press. Push on the board, never on the screen.'), cont=True)

# 8 ---------------------------------------------------------------------
step(8, 'Place the GPS and the SHT40', callout([], asm='photos/p06_1.webp'), [
    (photo('photos/p12_0.webp'), 'Take the GPS and SHT40 you joined in step 4.'),
    (photo('photos/p12_1.webp', lambda m: m.push(860, 330, 90, 'press').tag(300, 160, 'just set in', to=(300, 330))),
     'Drop both into their holes, cable at the bottom. Press <b>only the GPS</b> all the way down.', 'done'),
])

# 9 ---------------------------------------------------------------------
step(9, 'Connect the SHT40 to the IMU', callout([('qwiic', 1)], asm='photos/p13_0.webp'), [
    (photo('photos/p13_1.webp', lambda m: m.arrow(290, 170, 450, 312).ring(472, 335, 42)),
     'Plug a Qwiic cable into the free socket on the SHT40.'),
    (photo('photos/p14_0.webp', lambda m: m.arrow(190, 120, 362, 222).ring(390, 240, 40)),
     'Plug the other end into the IMU.'),
])

step(9, 'Connect the SHT40 to the IMU', '', [
    (photo('photos/p14_1.webp', lambda m: m.arrow(1020, 90, 470, 380)),
     'Slide the IMU into its slot, next to the SHT40.'),
    (photo('photos/p15_0.webp', lambda m: m.push(452, 452, 60).push(540, 478, 115)),
     'Press both down a little. They don\'t need to go all the way.', 'done'),
])

# 10 --------------------------------------------------------------------
step(10, 'Build the buttons', callout([('buttons', 1), ('cover', 1), ('qwiic', 1)]), [
    (photo('photos/p16_0.webp'), 'Plug a Qwiic cable into the buttons. Turn them as shown.'),
    (photo('photos/p16_1.webp', lambda m: m.ring(490, 525, 38).tag(600, 250, 'chip here', to=(495, 515))),
     'Push the TPU cover on. The chip sits at the top right: bend the cable a little so it fits.'),
    (photo('photos/p16_2.webp'), 'From the back it looks like this.', 'done'),
], note('ok', 'The cover sits flat all round, with no gap.'))

# 11 --------------------------------------------------------------------
step(11, 'Fit the buttons', callout([], asm='photos/p16_1.webp'), [
    (photo('photos/p17_1.webp', lambda m: m.arrow(540, 50, 540, 330)),
     'Cable up, slide the buttons into the slot in the side of the case.'),
    (photo('photos/p18_0.webp', lambda m: m.push(520, 200, 90)),
     'Press down until it stops. It slides in smoothly.', 'done'),
])

step(11, 'Fit the buttons', '', [
    (photo('photos/p18_1.webp', lambda m: m.ring(395, 485, 45).tag(230, 330, 'GPS socket', to=(390, 470))),
     'Plug the other end of the cable into the GPS.'),
    (photo('photos/p18_2.webp'), 'Tuck the cable in like this, clear of the lid.', 'done'),
], cont=True)

# 12 --------------------------------------------------------------------
step(12, 'Fit the battery holder', callout([], asm='photos/p04_1.webp'), [
    (photo('photos/p19_0.webp', lambda m: m.arrow(300, 230, 640, 420, bend=-0.3)),
     'Tuck the taped terminal anywhere next to the board, then turn the holder over onto it.'),
    (photo('photos/p19_1.webp', lambda m: m.ring(225, 400, 55).tag(260, 130, 'black wire: left', to=(215, 360))
           .ring(860, 400, 55).tag(820, 130, 'red wire: in the channel', to=(860, 395)).click(560, 330, 0.9)),
     'Press the holder in until it <b>clicks</b>. Black wire on the left, red wire in its channel.', 'done'),
])

# 13 --------------------------------------------------------------------
step(13, 'Insert the battery', callout([('cell', 1)]), [
    (photo('photos/p20_0.webp', lambda m: m.tag(300, 630, '+ flat contact', to=(222, 470)).tag(760, 630, '− spring', to=(760, 470))),
     'Check the + and − marks in the holder.'),
    (photo('photos/p20_2.webp', lambda m: m.push(560, 430, 105)),
     'Flat end of the cell (−) against the spring. Push it in.'),
    (photo('photos/p20_1.webp', lambda m: m.click(860, 560, 0.9)),
     'It <b>clicks</b> into place.', 'done'),
], note('warn', 'Wrong way round can damage GLYPH. Use an undamaged cell with an intact wrap.')
   + note('ok', 'Safest: screw on the antenna (step 16) before the cell goes in. A radio that sends without one can damage itself.'))

# 14 --------------------------------------------------------------------
step(14, 'Close the lid', callout([('lid', 1)]), [
    (photo('photos/p21_0.webp'), 'Take the lid.'),
    (photo('photos/p21_1.webp', lambda m: m.arrow(120, 350, 500, 350)),
     'Slide it along the rails until it closes.'),
    (photo('photos/p21_2.webp'), 'Flush all round.', 'done'),
])

# 15 --------------------------------------------------------------------
step(15, 'Insert the microSD card', callout([('sd', 1)]), [
    (photo('photos/p22_0.webp'), 'Take the microSD card.'),
    (photo('photos/p22_1.webp', lambda m: m.arrow(580, 1130, 578, 1000).ring(575, 960, 55)),
     'Slide it into the slot beside the screen.'),
    (photo('photos/p22_2.webp', lambda m: m.ring(290, 335, 45)),
     'Push until it\'s all the way in.', 'done'),
])

# 16 --------------------------------------------------------------------
step(16, 'Screw on the antenna', callout([('lora', 1)]), [
    (photo('photos/p22_3.webp'), 'Take the LoRa antenna.'),
    (photo('photos/p23_0.webp', lambda m: m.turn(676, 317, 150)),
     'Screw it onto the port on top. Finger-tight is enough.'),
    (photo('photos/p23_1.webp'), 'Done!', 'done'),
], note('warn', 'Keep the antenna on whenever GLYPH is switched on: sending without it can damage the radio.'))


# -------------------------------------------------------- front matter --
def cover():
    f, w, h, *_ = flat('3mf/device.webp', PANEL, pad=0, shadow=False, max_side=1800,
                       crop=(0, 0, 1440, 1080))
    return f'''<div class="cover-img" style="background-image:url({f})"></div>
<div class="cover-txt">
  <div class="brand">GLYPH</div>
  <h1>Build guide</h1>
  <p class="lede">An off-grid LoRa messenger with GPS and an e-ink screen.</p>
  <ul class="facts"><li><b>{STEP_COUNT}</b> steps</li><li><b>No</b> soldering</li><li><b>3</b> simple tools</li></ul>
</div>'''


def before():
    return f'''<header class="sh"><div class="num sm">!</div><div class="tt"><h2>Before you start</h2></div></header>
<div class="two">
  <div class="card">
    <h3>Tools</h3>
    <ul class="tools">
      <li>{ICON['tool']}<span><b>Small flat screwdriver</b> for the screw terminal</span></li>
      <li>{ICON['tool']}<span><b>Flush cutters</b> or side cutters</span></li>
      <li>{ICON['tool']}<span><b>Insulating tape</b></span></li>
    </ul>
    <h3>Battery safety</h3>
    <p>The 18650 cell stores a lot of energy. Use an undamaged cell with an intact wrap,
       keep red with red and black with black, and never let bare wires touch.
       Put the cell in last.</p>
    <h3>The build at a glance</h3>
    <div class="glance">{''.join(f'<div><img src="{GLANCE[k]}" alt=""><b>{k}</b></div>' for k in sorted(GLANCE))}</div>
  </div>
  <div class="card">
    <h3>What the signs mean</h3>
    <div class="legend">
      {note('warn', 'Pay attention: an easy place to go wrong.')}
      {note('stop', 'Don\'t force it. Plugs only fit one way.')}
      {note('ok', 'Check before you go on.')}
      <div class="note click"><i>{ICON['click']}</i><span>Press until you hear a click.</span></div>
      <div class="note"><i><svg viewBox="0 0 60 30"><path d="M4 15 H44" stroke="#fff" stroke-width="10" stroke-linecap="round"/><path d="M4 15 H42" stroke="{ACC}" stroke-width="6" stroke-linecap="round"/><polygon points="56,15 38,4 38,26" fill="{ACC}" stroke="#fff" stroke-width="2"/></svg></i><span>Move or push this way.</span></div>
      <div class="note"><i><svg viewBox="0 0 40 40"><circle cx="20" cy="20" r="15" fill="none" stroke="#fff" stroke-width="7"/><circle cx="20" cy="20" r="15" fill="none" stroke="{ACC}" stroke-width="4"/></svg></i><span>Look here.</span></div>
    </div>
    <p class="small">A green frame shows how it should look when the step is done.</p>
  </div>
</div>'''


def inventory():
    groups = [
        ('Electronics', [('lilygo', 1), ('gps', 1), ('imu', 1), ('sht', 1), ('buttons', 1), ('sd', 1)]),
        ('Power and cables', [('cell', 1), ('holder', 1), ('terminal', 1), ('batcable', 1), ('qwiic', 5)]),
        ('Antennas', [('lora', 1), ('flex', 1)]),
        ('Printed', [('case', 1), ('lid', 1), ('cover', 1)]),
    ]
    out = ['<header class="sh"><div class="num sm">&#9776;</div><div class="tt"><h2>Parts</h2></div></header><div class="inv">']
    for name, items in groups:
        out.append(f'<section class="grp"><h3>{name}</h3><div class="grid">')
        for k, q in items:
            out.append(f'<div class="it"><div class="ph">{part_img(k)}</div><b>{q}x</b><span>{PARTS[k][1]}</span></div>')
        out.append('</div></section>')
    out.append('</div><p class="foot-note">Often in the LilyGO box: the antennas and the battery cable. '
               'Missing one? Any 2-pin cable for its battery socket, or 2.4 GHz flex antenna with a U.FL plug, fits. '
               'Printed: PETG-CF case and lid, TPU button cover.</p>')
    return ''.join(out)


def printing():
    def plate(i, h=100):
        f, *_ = flat(f'3mf/plate_no_light_{i}.webp', PANEL, pad=0.02, shadow=True, max_side=600)
        return f'<img src="{f}" style="height:{h}px" alt="">'
    return f'''<header class="sh"><div class="num sm">&#9881;</div><div class="tt"><h2>Print the parts</h2></div></header>
<div class="print">
  <div class="flow">
    <div class="fstep start"><span class="k">1</span>{plate(5, 110)}<div><b>Print the "8.48mm tester print"</b> first.
      Check how the LilyGO's gold antenna port fits the hole on top.</div></div>
    <div class="branches">
      <div class="br"><div class="cond ok">Fits snugly</div><div class="arr">&#8595;</div>
        <div class="res">{plate(2, 150)}<b>GLYPH - 8.48mm</b></div></div>
      <div class="br"><div class="cond">Too loose</div><div class="arr">&#8595;</div>
        <div class="mid">Print the <b>8.3mm tester print</b>. Fits?</div><div class="arr">&#8595;</div>
        <div class="res">{plate(1, 150)}<b>GLYPH-8.3mm</b></div></div>
      <div class="br"><div class="cond">Too tight</div><div class="arr">&#8595;</div>
        <div class="mid">Print the <b>8.66mm tester print</b>. Fits?</div><div class="arr">&#8595;</div>
        <div class="res">{plate(3, 150)}<b>GLYPH - 8.66mm</b></div></div>
    </div>
    <div class="fstep"><span class="k">2</span>{plate(7, 64)}<div>Then print the <b>button cover</b> plate in <b>TPU</b>.</div></div>
  </div>
  <div class="card set">
    <h3>Already set in the .3mf</h3>
    <table>
      <tr><td>Printer</td><td>Bambu Lab A1, 0.4 mm nozzle</td></tr>
      <tr><td>Profile</td><td>0.20 mm Standard</td></tr>
      <tr><td>Case and lid</td><td>PETG-CF</td></tr>
      <tr><td>Button cover</td><td>TPU for AMS</td></tr>
      <tr><td>Walls · infill</td><td>4 · 15%</td></tr>
      <tr><td>Supports</td><td>On</td></tr>
    </table>
    <p class="small">Each GLYPH plate has the case and the lid. Other printers: keep these settings.</p>
  </div>
</div>'''


def finish():
    return f'''<header class="sh"><div class="num sm">&#10003;</div><div class="tt"><h2>Your GLYPH is built</h2></div></header>
<div class="two fin">
  <div class="card"><h3>Next</h3>
    <ol class="next">
      <li><b>Install the GLYPH app</b> on your Android phone, from Google Play or from
          github.com/Mqr1oo/GLYPH.</li>
      <li><b>Install the firmware:</b> plug GLYPH into the phone with a USB-C cable, then
          open the app and follow <b>Install firmware</b>. Current firmware needs no activation.</li>
      <li><b>Connect</b> over Bluetooth and give your team a name and a key.</li>
    </ol>
    <p class="small">Every GLYPH in your team needs the same team key and the same radio band.</p>
  </div>
  <div class="hero">{photo('photos/p23_1.webp').svg()}</div>
</div>'''


# ----------------------------------------------------------------- html --
# the steps were added first; the front matter goes before them
steps = pages[:]
pages.clear()
page(cover(), 'cover')
page(before())
page(inventory())
page(printing())
pages.extend(steps)
page(finish())

CSS = open(os.path.join(ROOT, 'tools', 'guide.css'), encoding='utf-8').read()
body = []
for i, (cls, b) in enumerate(pages):
    foot = '' if cls == 'cover' else f'<footer><span>GLYPH build guide</span><span class="pg">{i + 1}</span></footer>'
    body.append(f'<section class="page {cls}">{b}{foot}</section>')
doc = f'''<!doctype html><html lang="en"><head><meta charset="utf-8"><title>GLYPH build guide</title>
<link rel="preconnect" href="https://fonts.googleapis.com"><link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link href="https://fonts.googleapis.com/css2?family=Nunito:ital,wght@0,600;0,700;0,800;0,900;1,900&display=swap" rel="stylesheet">
<style>{CSS}</style></head><body>{''.join(body)}</body></html>'''
open(os.path.join(OUT, 'guide.html'), 'w', encoding='utf-8').write(doc)
print('pages', len(pages))
