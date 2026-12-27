"""Draws the sotf-complete logo and writes every image made from it.

The mark: a lit cabin in the storm. Rain falls from the left and stops at the
roof line; the cabin is one piece of lamp light with a door to walk through.
Every slanted edge has the slope of the sotf-dlssg pine (1 across, 2 down), and
every gap is 28 units across, between the drops and between rain and roof. The
geometry lives in MARK only, as hand-written SVG paths in a 512 x 512 box, and
every output is drawn from it:

  docs/logo/sotf-complete-mark.svg       the mark as paths, transparent
  docs/logo/sotf-complete-mark-512.png   512 x 512, transparent
  docs/logo/sotf-complete-banner.png     1280 x 320, dark, for the README header
  docs/logo/social-preview.png           1280 x 640, dark, GitHub's social preview
  docs/logo/nexus-header.png             1300 x 372, dark, the Nexus Mods page header

and the overlays for the trailer, 1920 x 1080 with transparency, to be laid
over footage:

  docs/media/kit/title-card.png          the opening card
  docs/media/kit/closing-card.png        the closing card: name, address, open source
  docs/media/kit/caption-plate.png       the empty caption plate
  docs/media/kit/caption-example.png     the same style with a text
  docs/media/kit/before-after.png        a divider in the middle, x = 960

Shapes are drawn at 4x their size and scaled down, so the slanted edges are
smooth. The text is Bahnschrift (a Windows font) rasterised into the PNGs; the
SVG has no text. The output is the same on every run.

Run from anywhere:
  python tools/brand/make_logo.py [folder to write docs/ into]
  python tools/brand/make_logo.py --caption "Text of the caption" file.png
"""

import math
import os
import random
import re
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
FONT = os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', 'bahnschrift.ttf')
SS = 4  # supersampling factor

LAMP = '#FFC233'       # the cabin, lamp light
RAIN = '#6C9DBE'       # the near rain
RAIN_FAR = '#3B607A'   # the far rain
NIGHT = '#090E14'      # background
MOON = '#EBF1F5'       # wordmark
MIST = '#9DAEBB'       # tagline
GLOW = '#14202B'       # the moon behind the mark
RIDGE = '#0F1821'      # far row of the forest
FRONT = '#05080C'      # near row of the forest

WORDMARK = 'sotf-complete'
LINE = 'An overhaul mod for Sons Of The Forest'
ADDRESS = 'github.com/flopsy2iqq/sotf-complete'
OPEN = 'Open source, GPL-3.0'
UNOFFICIAL = 'Unofficial fan-made mod, not affiliated with Endnight Games'

# Back to front. The ink spans x 54..459 and y 40..470.
MARK = (
    (RAIN_FAR, 'M182 72L198 40L230 104L214 136Z M118 184L134 152L170 224L154 256Z M54 296L70 264L110 344L94 376Z'),
    (RAIN, 'M126 80L142 48L200 164L184 196Z M62 192L78 160L140 284L124 316Z'),
    (LAMP, 'M267 86L363 278V206H407V366L459 470H301V350H233V470H75Z'),
)
INK_LEFT, INK_TOP, INK_RIGHT, INK_BOTTOM = 54, 40, 459, 470


# --- geometry ---------------------------------------------------------------

def polygons(path):
    """The closed polygons of an SVG path that uses only M, L, H, V and Z."""
    result, points, x, y = [], [], 0.0, 0.0
    for command, args in re.findall(r'([MLHVZ])([^MLHVZ]*)', path):
        values = [float(v) for v in args.split()]
        if command == 'Z':
            result.append(points)
            points = []
            continue
        if command == 'H':
            x = values[0]
        elif command == 'V':
            y = values[0]
        else:
            x, y = values
        points.append((x, y))
    return result


def rgb(colour):
    return tuple(int(colour[i:i + 2], 16) for i in (1, 3, 5))


def smooth(low, high, value):
    t = np.clip((value - low) / float(high - low), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


# --- a picture made of layers -----------------------------------------------

class Picture:
    """Premultiplied RGBA in floats, 0..1. Layers go on top of each other; each
    is a flat colour with a coverage between 0 and 1 for every pixel."""

    def __init__(self, width, height, background=None):
        self.width, self.height = width, height
        self.rgba = np.zeros((height, width, 4), np.float64)
        self.y, self.x = np.mgrid[0:height, 0:width] + 0.5
        if background:
            self.fill(background, np.ones((height, width)))

    def fill(self, colour, coverage):
        top = np.array(rgb(colour) + (255,)) / 255.0
        cover = coverage[..., None]
        self.rgba = self.rgba * (1.0 - cover) + top * cover

    def shape(self, colour, draw, coverage=1.0):
        """draw(d) paints white on black with pixel coordinates times SS."""
        mask = Image.new('L', (self.width * SS, self.height * SS), 0)
        draw(ImageDraw.Draw(mask))
        mask = mask.resize((self.width, self.height), Image.LANCZOS)
        self.fill(colour, np.asarray(mask, np.float64) / 255.0 * coverage)

    def polygon(self, colour, points, coverage=1.0):
        self.shape(colour, lambda d: d.polygon([(x * SS, y * SS) for x, y in points], fill=255), coverage)

    def disc(self, colour, x, y, r):
        self.shape(colour, lambda d: d.ellipse([v * SS for v in (x - r, y - r, x + r, y + r)], fill=255))

    def text(self, colour, x, y, text, size, weight=b'Bold', align=0.0):
        """Sets the ink of the text from x (or centred on it with align 0.5, or
        ending there with 1) and the baseline on y."""
        left, width = ink(text, size, weight)
        f = font(size * SS, weight)
        self.shape(colour, lambda d: d.text((x * SS - left * SS - width * SS * align, y * SS), text, font=f,
                                            fill=255, anchor='ls'))

    def mark(self, left, top, scale):
        """The mark with the top left corner of its ink at (left, top)."""
        for colour, path in MARK:
            for points in polygons(path):
                self.polygon(colour, [(left + (x - INK_LEFT) * scale, top + (y - INK_TOP) * scale)
                                      for x, y in points])

    def image(self):
        alpha = self.rgba[..., 3:]
        straight = np.where(alpha > 0.0, self.rgba[..., :3] / np.maximum(alpha, 1e-9), 0.0)
        pixels = np.round(np.concatenate([straight, alpha], axis=2) * 255.0).astype(np.uint8)
        pixels[pixels[..., 3] == 0] = 0
        if pixels[..., 3].min() == 255:
            return Image.fromarray(pixels[..., :3])
        return Image.fromarray(pixels)


def font(size, weight):
    f = ImageFont.truetype(FONT, int(round(size)))
    f.set_variation_by_name(weight)
    return f


def ink(text, size, weight):
    """Left bearing and width of the text's ink, in pixels of the finished image."""
    box = font(size * SS, weight).getbbox(text, anchor='ls')
    return box[0] / float(SS), (box[2] - box[0]) / float(SS)


# --- the night around the mark ----------------------------------------------

def pine(d, x, base, height, tiers):
    """A background pine with the slope of the mark, its tip at x."""
    step = height / (tiers + 0.35)
    width = 0.0
    y = base - height
    left = []
    for i in range(tiers):
        h = step * (0.8 + 0.4 * (i + 1) / tiers)
        left.append((width, y))
        width += h * 0.42
        y += h
        left.append((width, y))
        width *= 0.5
    left += [(height * 0.02, y), (height * 0.02, base)]
    d.polygon([(x - w, py) for w, py in left] + [(x + w, py) for w, py in reversed(left)], fill=255)


def forest(picture, middle, door):
    """Two rows of pines along the lower edge, tall at the sides and low in the
    middle (the share of the height given), so that the text stands clear. No
    tree reaches into the cabin's door (left, right and threshold in pixels)."""
    rng = random.Random(1326470)
    width, height = picture.width * SS, picture.height * SS
    for colour, tall, low in ((RIDGE, 0.60, middle), (FRONT, 0.42, middle * 0.5)):
        trees = []
        x = -0.05 * height
        while x < width + 0.05 * height:
            side = abs(2.0 * x / width - 1.0) ** 2.4
            h = height * (low + (tall - low) * side) * rng.uniform(0.80, 1.08)
            if (door[0] - 12) * SS < x < (door[1] + 12) * SS:
                h = min(h, height * 1.02 - (door[2] + 6) * SS)
            trees.append((x, h))
            x += height * 0.075 * rng.uniform(0.75, 1.35) * (0.55 + 0.9 * side)

        def row(d, trees=trees):
            for tip, h in trees:
                pine(d, tip, height * 1.02, h, 5 if h > height * 0.3 else 4)
        picture.shape(colour, row)


RAIN_CELL = 30


def rain(picture, end, moon):
    """Faint rain over the sky. It thins out towards x = end and does not fall
    inside the moon, so the storm is on the left and the right is calm."""
    rng = random.Random(42)
    height = picture.height
    cx, cy, radius = moon
    streaks = []
    cells = [(x, y) for x in range(-height // 2, int(end), RAIN_CELL) for y in range(-60, height, RAIN_CELL)]
    for x, y in cells:  # one streak in each, so that they never clump
        x, y = x + rng.uniform(0.0, RAIN_CELL), y + rng.uniform(0.0, RAIN_CELL)
        length, thick = rng.uniform(22.0, 64.0), rng.uniform(1.6, 3.0)
        nearest = min(math.hypot(x + t * length / 2.0 - cx, y + t * length - cy) for t in (0.0, 0.5, 1.0))
        if nearest > radius + 16.0:
            streaks.append((x, y, length, thick))

    def draw(d):
        for x, y, length, thick in streaks:
            corners = ((x, y), (x + thick, y), (x + thick + length * 0.5, y + length), (x + length * 0.5, y + length))
            d.polygon([(px * SS, py * SS) for px, py in corners], fill=255)
    picture.shape(RAIN_FAR, draw, 0.60 * (1.0 - smooth(0.0, end, picture.x)))


def scene(width, height, left, top, scale, middle, rain_end):
    """The background for a mark whose ink begins at (left, top): night, the
    moon behind the mark, lamp light around the cabin, rain on the left and the
    forest in front."""
    picture = Picture(width, height, NIGHT)
    mark_width, mark_height = (INK_RIGHT - INK_LEFT) * scale, (INK_BOTTOM - INK_TOP) * scale
    x, y, r = moon = (left + mark_width / 2.0, top + mark_height * 0.52, mark_height * 0.68)
    picture.disc(GLOW, x, y, r)
    rain(picture, rain_end, moon)
    distance = np.hypot(picture.x - x, picture.y - (y + 0.45 * r)) / (1.25 * r)
    picture.fill(LAMP, 0.085 * (1.0 - smooth(0.0, 1.0, distance)))
    forest(picture, middle, (left + (233 - INK_LEFT) * scale, left + (301 - INK_LEFT) * scale, top + mark_height))
    return picture


# --- the finished pictures --------------------------------------------------

def lockup(width, height, mark_height, word_size, line_size, line_gap, mark_gap):
    """The mark on the left, the wordmark over the tagline on the right; the
    group is centred and the cabin stands on the tagline's baseline."""
    scale = mark_height / float(INK_BOTTOM - INK_TOP)
    mark_w = (INK_RIGHT - INK_LEFT) * scale
    text_w = max(ink(WORDMARK, word_size, b'Bold')[1], ink(LINE, line_size, b'Regular')[1])
    left = (width - mark_w - mark_gap - text_w) / 2.0
    top = (height - mark_height) / 2.0 - 0.015 * height
    baseline = top + mark_height
    picture = scene(width, height, left, top, scale, 0.17, left + mark_w * 1.1)
    picture.mark(left, top, scale)
    x = left + mark_w + mark_gap
    picture.text(MIST, x, baseline, LINE, line_size, b'Regular')
    picture.text(MOON, x, baseline - line_size - line_gap, WORDMARK, word_size)
    return picture.image()


def poster(width, height, top, mark_height, word_size, line_size, mark_gap, line_gap):
    """The mark over the wordmark over the tagline, all centred."""
    scale = mark_height / float(INK_BOTTOM - INK_TOP)
    mark_w = (INK_RIGHT - INK_LEFT) * scale
    middle = width / 2.0
    picture = scene(width, height, middle - mark_w / 2.0, top, scale, 0.20, 0.42 * width)
    picture.mark(middle - mark_w / 2.0, top, scale)
    y = top + mark_height + mark_gap + word_size * 0.72
    picture.text(MOON, middle, y, WORDMARK, word_size, align=0.5)
    picture.text(MIST, middle, y + line_gap + line_size, LINE, line_size, b'Regular', align=0.5)
    return picture.image()


def transparent_mark(size):
    picture = Picture(size, size)
    k = size / 512.0
    picture.mark(INK_LEFT * k, INK_TOP * k, k)
    return picture.image()


def svg():
    lines = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="512" height="512">',
             '  <title>sotf-complete</title>']
    lines += ['  <path fill="%s" d="%s"/>' % shape for shape in MARK]
    return '\n'.join(lines + ['</svg>', ''])


# --- overlays for the trailer -----------------------------------------------

FRAME = (1920, 1080)
MARGIN = 96  # distance of text from the edges, inside the title-safe area


def shade(picture, x, y, rx, ry, strength):
    """A soft dark pool behind the text."""
    distance = np.hypot((picture.x - x) / rx, (picture.y - y) / ry)
    picture.fill(NIGHT, strength * (1.0 - smooth(0.3, 1.0, distance)))


def card(mark_height, word_size, lines, small=None):
    """The mark over the wordmark over the lines given as (colour, size,
    weight, text, space above), centred. The whole frame is dimmed, so that the
    text reads over bright footage too."""
    picture = Picture(*FRAME)
    middle = FRAME[0] / 2.0
    cap = word_size * 0.72
    total = mark_height + 72 + cap + sum(space + size * 0.72 for _, size, _, _, space in lines)
    y = (FRAME[1] - total) / 2.0
    picture.fill(NIGHT, np.full((FRAME[1], FRAME[0]), 0.62))
    shade(picture, middle, FRAME[1] / 2.0, 1300, 860, 0.80)
    scale = mark_height / float(INK_BOTTOM - INK_TOP)
    picture.mark(middle - (INK_RIGHT - INK_LEFT) * scale / 2.0, y, scale)
    y += mark_height + 72 + cap
    picture.text(MOON, middle, y, WORDMARK, word_size, align=0.5)
    for colour, size, weight, text, space in lines:
        y += space + size * 0.72
        picture.text(colour, middle, y, text, size, weight, align=0.5)
    if small:
        picture.text(MIST, middle, FRAME[1] - 64, small, 28, b'Regular', align=0.5)
    return picture.image()


def title_card():
    return card(330, 190, ((MIST, 56, b'Regular', LINE, 66),))


def closing_card():
    return card(250, 150, ((LAMP, 64, b'SemiBold', ADDRESS, 64), (MIST, 48, b'Regular', OPEN, 40)), UNOFFICIAL)


PLATE_HEIGHT, PLATE_BOTTOM, CAPTION_SIZE, PLATE_PAD = 132, FRAME[1] - MARGIN, 72, 44


def slab(x, y, width, height):
    """A parallelogram with the slope of the rain; x is its lower left corner."""
    return ((x - height / 2.0, y), (x - height / 2.0 + width, y), (x + width, y + height), (x, y + height))


def caption(text=None, plate_width=1180):
    """The lower-third plate: two slabs of rain, one of lamp light, then the
    dark plate with the text."""
    picture = Picture(*FRAME)
    top = PLATE_BOTTOM - PLATE_HEIGHT
    x = MARGIN + PLATE_HEIGHT / 2.0
    for colour, width in ((RAIN_FAR, 12), (RAIN, 18), (LAMP, 30)):
        picture.polygon(colour, slab(x, top, width, PLATE_HEIGHT))
        x += width + 14
    if text:
        plate_width = ink(text, CAPTION_SIZE, b'SemiBold')[1] + 2 * PLATE_PAD + PLATE_HEIGHT / 2.0
        if x + plate_width > FRAME[0] - MARGIN:
            raise SystemExit('The caption is too long for one line: ' + text)
    picture.polygon(NIGHT, slab(x, top, plate_width, PLATE_HEIGHT), 0.86)
    if text:
        baseline = top + PLATE_HEIGHT / 2.0 + CAPTION_SIZE * 0.36
        picture.text(MOON, x + PLATE_PAD, baseline, text, CAPTION_SIZE, b'SemiBold')
    return picture.image()


def before_after():
    """A line down the middle with a label on each side; the footage is cut at
    x = 960, so no mask is needed."""
    picture = Picture(*FRAME)
    middle, height, size = FRAME[0] / 2.0, 96, 54
    line = 6
    picture.fill(NIGHT, 0.45 * (1.0 - smooth(line / 2.0, 22.0, np.abs(picture.x - middle))))
    picture.fill(MOON, (np.abs(picture.x - middle) < line / 2.0).astype(np.float64))
    top = MARGIN
    baseline = top + height / 2.0 + size * 0.36
    for side, text, plate, colour in ((-1, 'Before', NIGHT, MOON), (1, 'After', LAMP, NIGHT)):
        width = ink(text, size, b'SemiBold')[1]
        near, far = middle + side * line / 2.0, middle + side * (line / 2.0 + 40 + width + 44)
        # The outer end leans with the rain on both sides.
        lean = height / 4.0
        picture.polygon(plate, ((near, top), (far - lean, top), (far + lean, top + height), (near, top + height)),
                        0.86 if plate == NIGHT else 1.0)
        picture.text(colour, middle + side * (line / 2.0 + 36), baseline, text, size, b'SemiBold',
                     align=0.0 if side > 0 else 1.0)
    return picture.image()


# --- output -----------------------------------------------------------------

def save(img, folder, name):
    path = os.path.join(folder, name)
    img.save(path, optimize=True)
    print('wrote %s %dx%d %.0f KB' % (name, img.width, img.height, os.path.getsize(path) / 1024.0))


def main():
    if len(sys.argv) == 4 and sys.argv[1] == '--caption':
        save(caption(sys.argv[2]), *os.path.split(os.path.abspath(sys.argv[3])))
        return
    root = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else ROOT
    logo, kit = os.path.join(root, 'docs', 'logo'), os.path.join(root, 'docs', 'media', 'kit')
    os.makedirs(logo, exist_ok=True)
    os.makedirs(kit, exist_ok=True)
    with open(os.path.join(logo, 'sotf-complete-mark.svg'), 'w', encoding='utf-8', newline='\n') as f:
        f.write(svg())
    print('wrote sotf-complete-mark.svg')
    save(transparent_mark(512), logo, 'sotf-complete-mark-512.png')
    save(lockup(1280, 320, 184, 112, 35, 24, 68), logo, 'sotf-complete-banner.png')
    save(poster(1280, 640, 76, 214, 132, 40, 66, 32), logo, 'social-preview.png')
    save(lockup(1300, 372, 184, 112, 35, 24, 68), logo, 'nexus-header.png')
    save(title_card(), kit, 'title-card.png')
    save(closing_card(), kit, 'closing-card.png')
    save(caption(), kit, 'caption-plate.png')
    save(caption('Step inside and the storm goes quiet'), kit, 'caption-example.png')
    save(before_after(), kit, 'before-after.png')


if __name__ == '__main__':
    main()
