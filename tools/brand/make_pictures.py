"""Makes the pictures of the README and the page headers from films of the game.

The films are taken with the autopilot (docs/AUTOPILOT.md, "A film in 4K") and
are not part of the repository: 3840 x 2160, one file per take, and for every
comparison a second take of the same flight without the mod, NAME_stock. A
picture of the autopilot (screenshot NAME 2) will do as well.

  docs/media/hero.jpg            2400 x 1000, the head of the README
  docs/media/compare-*.webp      1280 x 720, animated: a line runs across one
                                 moment, with the mod on one side of it and
                                 without it on the other
  docs/media/page/*.webp         both sides of every comparison for docs/index.html
  docs/media/trailer.webp        960 x 540, animated: the picture that leads to the trailer
  docs/media/card-*.jpg          960 x 540, one for each part of the mod
  docs/media/wide-*.jpg          2400 x 800
  docs/logo/social-preview.png   1280 x 640, GitHub's social preview
  docs/logo/nexus-header.png     1300 x 372, the Nexus Mods page header

  python tools/brand/make_pictures.py <ffmpeg.exe> <folder with the takes> [name of one picture]
"""
import io
import os
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
FONT = os.path.join(os.environ.get('WINDIR', r'C:\Windows'), 'Fonts', 'bahnschrift.ttf')
LAMP, MOON, MIST, NIGHT = (255, 194, 51), (235, 241, 245), (196, 208, 217), (9, 14, 20)

# name: take, second
COMPARE = {
    'dawn': ('k_dawn', 4.0),
    'storm': ('w_lake', 2.0),
    'forest': ('k_forest', 3.0),
    'stars': ('n_stars', 2.5),
    'snow': ('s_lake', 2.5),
    'water': ('x_water', 0),
}
# name: take, second, part of the picture (left, top, width as shares), lift of the dark parts
CARDS = {
    'mist': ('k_peak', 4.0, (0, 0, 1), 1),
    'light': ('k_forest', 5.5, (0.05, 0, 0.9), 1.1),
    'storm': ('w_cabin', 3.5, (0, 0, 1), 1.1),
    'inside': ('w_inside', 6.0, (0, 0.02, 0.95), 1.3),
    'night': ('n_cabin', 3.0, (0.1, 0.02, 0.88), 1.3),
    'snow': ('s_cabin', 3.0, (0, 0, 1), 1.1),
    'building': ('b_outline', 1.2, (0.14, 0.24, 0.72), 1.05),
    'reason': ('b_reason', 2.0, (0.13, 0.02, 0.74), 1.05),
    'handful': ('b_handful', 0.5, (0.16, 0.2, 0.72), 1.05),
    'mark': ('m_menu', 3.0, (0.18, 0.18, 0.82), 1.15),
}
# take, second, lift: the scenes of the moving picture that leads to the trailer
REEL = [('k_peak', 1.0, 1), ('k_forest', 5.0, 1), ('w_gorge', 1.0, 1), ('w_inside', 3.0, 1.15), ('n_front', 1.0, 1.25),
        ('n_stars', 2.2, 1.35), ('s_lake', 2.0, 1), ('k_gorge', 2.0, 1)]
WIDE = {'pines': ('k_pines', 6.0, 0.18, 1), 'night': ('n_front', 3.0, 0.12, 1.25), 'gorge': ('w_gorge', 2.0, 0.1, 1)}


def font(size, weight='SemiBold'):
    f = ImageFont.truetype(FONT, int(size))
    f.set_variation_by_name(weight)
    return f


class Films:
    def __init__(self, ffmpeg, folder):
        self.ffmpeg, self.folder = ffmpeg, folder

    def path(self, take):
        for ending in ('.mkv', '.mp4', '.png'):
            p = os.path.join(self.folder, take + ending)
            if os.path.exists(p):
                return p
        return None

    def still(self, take, second):
        out = subprocess.run([self.ffmpeg, '-v', 'error', '-ss', str(second), '-i', self.path(take), '-frames:v', '1',
                              '-f', 'image2pipe', '-c:v', 'png', '-'], stdout=subprocess.PIPE, check=True).stdout
        return Image.open(io.BytesIO(out)).convert('RGB')

    def run(self, take, second, count, rate, size):
        """A few pictures in a row, RATE of them for each second of the film."""
        raw = subprocess.run([self.ffmpeg, '-v', 'error', '-ss', str(second), '-i', self.path(take), '-frames:v', str(count),
                              '-vf', f'fps={rate},scale={size[0]}:{size[1]}:flags=lanczos', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-'],
                             stdout=subprocess.PIPE, check=True).stdout
        shape = (-1, size[1], size[0], 3)
        return [Image.fromarray(a) for a in np.frombuffer(raw, np.uint8).reshape(shape)]


def lifted(image, lift):
    """Screens show dark pictures darker than a monitor in a dark room does."""
    if lift == 1:
        return image
    table = [round(255 * (v / 255) ** (1 / lift)) for v in range(256)]
    return image.point(table * 3)


def shade(image, strength, top=0.0, bottom=1.0, curve=1.6):
    """Darkens towards the bottom, for words."""
    w, h = image.size
    y = np.clip((np.arange(h) / h - top) / max(bottom - top, 1e-6), 0, 1) ** curve * strength
    a = np.asarray(image, np.float32)
    k = y[:, None, None]
    return Image.fromarray(np.clip(a * (1 - k) + np.array(NIGHT) * k, 0, 255).astype(np.uint8))


def words(image, x, y, text, size, colour=MOON, weight='SemiBold', track=0.0, shadow=0.8, align=0.5):
    """One line; x is its middle with align 0.5, y its baseline."""
    f = font(size, weight)
    width = sum(f.getlength(c) + track for c in text) - track
    mask = Image.new('L', image.size)
    d = ImageDraw.Draw(mask)
    at = x - width * align
    for c in text:
        d.text((at, y), c, font=f, fill=255, anchor='ls')
        at += f.getlength(c) + track
    if shadow:
        soft = mask.filter(ImageFilter.GaussianBlur(size * 0.28)).point(lambda v: min(255, int(v * 1.7 * shadow)))
        image.paste(NIGHT, mask=soft)
    image.paste(colour, mask=mask)
    return width


def mark(image, x, y, height):
    """The logo, its middle at x and its top at y."""
    logo = Image.open(os.path.join(ROOT, 'docs', 'logo', 'sotf-complete-mark-512.png')).convert('RGBA')
    logo = logo.crop(logo.getbbox())
    logo = logo.resize((round(logo.width * height / logo.height), round(height)), Image.LANCZOS)
    glow = Image.new('L', image.size)
    glow.paste(logo.getchannel('A'), (round(x - logo.width / 2), round(y)))
    image.paste(NIGHT, mask=glow.filter(ImageFilter.GaussianBlur(height * 0.12)).point(lambda v: int(v * 0.7)))
    image.paste(logo, (round(x - logo.width / 2), round(y)), logo)


def part(image, left, top, width, ratio):
    w = image.width * width
    x, y = image.width * left, image.height * top
    h = min(w / ratio, image.height - y)
    return image.crop((round(x), round(y), round(x + w), round(y + h)))


def save(image, name, quality=88):
    path = os.path.join(ROOT, 'docs', name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    image.save(path, **({'quality': quality, 'progressive': True, 'optimize': True} if name.endswith('.jpg') else
                        {'optimize': True}))
    print(f'{name}: {image.width} x {image.height}, {os.path.getsize(path) // 1024} KB')


def head(films, width, height, take, second, top, s):
    """A frame with the logo and the name on it."""
    image = part(films.still(take, second), 0, top, 1, width / height).resize((width, height), Image.LANCZOS)
    image = shade(image, 0.38, 0.0, 1.0, 1.1)
    middle = width / 2
    mark(image, middle, height * 0.17, 205 * s)
    words(image, middle, height * 0.17 + 372 * s, 'SOTF-COMPLETE', 176 * s, track=16 * s, weight='Bold')
    words(image, middle, height * 0.17 + 470 * s, 'An overhaul for Sons Of The Forest', 62 * s, MIST, 'Regular', 2 * s)
    return image


def compare(films, name):
    """One moment of both films; only the line moves, so the file stays small."""
    take, second = COMPARE[name]
    width, height = 1280, 720
    hold, run = 10, 24  # pictures, 50 ms each
    lift = 1.4 if name == 'stars' else 1
    sides = [lifted(films.still(t, second).resize((width, height), Image.LANCZOS), lift) for t in (take, take + '_stock')]
    words(sides[0], 40, height - 40, 'WITH THE MOD', 30, LAMP, 'Bold', 2, 0.9, 0)
    words(sides[1], width - 40, height - 40, 'WITHOUT', 30, MOON, 'Bold', 2, 0.9, 1)
    pictures, times = [], []
    for i in range(run + 1):
        k = i / run
        x = round(width * (0.05 + 0.9 * k * k * (3 - 2 * k)))
        image = sides[1].copy()
        image.paste(sides[0].crop((0, 0, x, height)), (0, 0))
        d = ImageDraw.Draw(image)
        d.rectangle((x - 1, 0, x + 1, height), fill=LAMP)
        d.ellipse((x - 20, height / 2 - 20, x + 20, height / 2 + 20), fill=NIGHT, outline=LAMP, width=3)
        for side in (-1, 1):
            tip = x + side * 13
            d.polygon([(tip, height / 2), (tip - side * 7, height / 2 - 6), (tip - side * 7, height / 2 + 6)], fill=LAMP)
        pictures.append(image)
        times.append(50 * hold * 2 if i in (0, run) else 50)
    pictures += pictures[-2:0:-1]  # and back
    times += times[-2:0:-1]
    path = os.path.join(ROOT, 'docs', 'media', f'compare-{name}.webp')
    pictures[0].save(path, save_all=True, append_images=pictures[1:], duration=times, loop=0, quality=76, method=3)
    print(f'media/compare-{name}.webp: {len(pictures)} pictures, {os.path.getsize(path) // 1024} KB')


def sides(films, name):
    """Both halves of a comparison for docs/index.html, where the reader moves the line."""
    take, second = COMPARE[name]
    for side, film in (('with', take), ('without', take + '_stock')):
        still = lifted(films.still(film, second), 1.4 if name == 'stars' else 1)
        for width in (2400, 1200):
            path = os.path.join(ROOT, 'docs', 'media', 'page', f'{name}-{side}-{width}.webp')
            os.makedirs(os.path.dirname(path), exist_ok=True)
            still.resize((width, width * 9 // 16), Image.LANCZOS).save(path, quality=80, method=6)
            print(f'media/page/{os.path.basename(path)}: {os.path.getsize(path) // 1024} KB')


def play(films):
    """A few seconds of the trailer's scenes with a button in the middle, for the head of the README."""
    size, rate, count = (960, 540), 12, 14
    big, r = 4, 52
    button = Image.new('RGBA', (2 * r * big, 2 * r * big))
    draw = ImageDraw.Draw(button)
    draw.ellipse((0, 0, 2 * r * big - 1, 2 * r * big - 1), fill=(10, 17, 25, 225), outline=LAMP, width=4 * big)
    c, a = r * big, r * big * 0.42
    draw.polygon([(c - a * 0.72, c - a), (c - a * 0.72, c + a), (c + a * 1.1, c)], fill=LAMP)
    button = button.resize((2 * r, 2 * r), Image.LANCZOS)
    pictures = []
    for take, second, lift in REEL:
        for image in films.run(take, second, count, rate, size):
            image = lifted(image, lift).convert('RGBA')
            image.alpha_composite(button, (size[0] // 2 - r, size[1] // 2 - r))
            pictures.append(image.convert('RGB'))
    path = os.path.join(ROOT, 'docs', 'media', 'trailer.webp')
    pictures[0].save(path, save_all=True, append_images=pictures[1:], duration=1000 // rate, loop=0, quality=62, method=4)
    print(f'media/trailer.webp: {len(pictures)} pictures, {os.path.getsize(path) // 1024} KB')


def main():
    films = Films(sys.argv[1], sys.argv[2])
    only = sys.argv[3] if len(sys.argv) > 3 else None
    wanted = lambda name, *takes: (only is None or only == name) and all(films.path(t) for t in takes)
    if wanted('hero', 'k_pines'): save(head(films, 2400, 1000, 'k_pines', 6.0, 0.02, 1.0), 'media/hero.jpg', 90)
    if wanted('social', 'k_pines'): save(head(films, 1280, 640, 'k_pines', 6.0, 0.05, 0.6), 'logo/social-preview.png')
    if wanted('nexus', 'k_pines'): save(head(films, 1300, 372, 'k_pines', 6.0, 0.2, 0.42), 'logo/nexus-header.png')
    if wanted('trailer', *[take for take, _, _ in REEL]): play(films)
    for name, (take, _) in COMPARE.items():
        if wanted('compare-' + name, take, take + '_stock'): compare(films, name)
        if wanted('page-' + name, take, take + '_stock'): sides(films, name)
    for name, (take, second, (left, top, width), lift) in CARDS.items():
        if wanted('card-' + name, take):
            image = part(films.still(take, second), left, top, width, 16 / 9).resize((960, 540), Image.LANCZOS)
            save(lifted(image, lift), f'media/card-{name}.jpg', 86)
    for name, (take, second, top, lift) in WIDE.items():
        if wanted('wide-' + name, take):
            image = part(films.still(take, second), 0, top, 1, 3).resize((2400, 800), Image.LANCZOS)
            save(lifted(image, lift), f'media/wide-{name}.jpg', 87)


if __name__ == '__main__':
    main()
