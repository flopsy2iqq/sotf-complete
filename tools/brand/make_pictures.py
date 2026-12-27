"""Makes the pictures of the README and the page headers from films of the game.

The films are taken with the autopilot (docs/AUTOPILOT.md, "A film in 4K") and
are not part of the repository: 3840 x 2160, one file per take, and for every
comparison a second take of the same flight without the mod, NAME_stock.

  docs/media/hero.jpg            2400 x 1000, the head of the README
  docs/media/compare-*.webp      1040 x 585, animated: a line runs across the
                                 picture, without the mod on one side of it and
                                 with it on the other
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

# name: take, seconds of the flight, words under the names of the two sides
COMPARE = {
    'dawn': ('k_dawn', 1.0),
    'storm': ('w_lake', 0.4),
    'forest': ('k_forest', 1.0),
    'stars': ('n_stars', 0.4),
    'snow': ('s_lake', 0.4),
}
# name: take, second, part of the picture (left, top, width as shares), lift of the dark parts
CARDS = {
    'mist': ('k_peak', 4.0, (0, 0, 1), 1),
    'light': ('k_forest', 5.5, (0.05, 0, 0.9), 1.1),
    'storm': ('w_cabin', 3.5, (0, 0, 1), 1.1),
    'inside': ('w_inside', 6.0, (0, 0.02, 0.95), 1.3),
    'night': ('n_cabin', 3.0, (0.1, 0.02, 0.88), 1.55),
    'snow': ('s_cabin', 3.0, (0, 0, 1), 1.1),
    'building': ('b_outline', 1.0, (0, 0, 1), 1),
    'reason': ('b_reason', 1.0, (0, 0, 1), 1),
    'handful': ('b_handful', 1.0, (0, 0, 1), 1),
}
WIDE = {'pines': ('k_pines', 6.0, 0.18, 1), 'night': ('n_front', 3.0, 0.12, 1.5), 'gorge': ('w_gorge', 2.0, 0.1, 1)}


def font(size, weight='SemiBold'):
    f = ImageFont.truetype(FONT, int(size))
    f.set_variation_by_name(weight)
    return f


class Films:
    def __init__(self, ffmpeg, folder):
        self.ffmpeg, self.folder = ffmpeg, folder

    def path(self, take):
        for ending in ('.mkv', '.mp4'):
            p = os.path.join(self.folder, take + ending)
            if os.path.exists(p):
                return p
        return None

    def frames(self, take, start, count, fps, width, height):
        """RGB arrays, scaled in one go from the film."""
        out = subprocess.run([self.ffmpeg, '-v', 'error', '-ss', str(start), '-i', self.path(take), '-vf',
                              f'fps={fps},scale={width}:{height}:flags=lanczos', '-frames:v', str(count), '-f',
                              'rawvideo', '-pix_fmt', 'rgb24', '-'], stdout=subprocess.PIPE, check=True).stdout
        return np.frombuffer(out, np.uint8).reshape(-1, height, width, 3)

    def still(self, take, second):
        out = subprocess.run([self.ffmpeg, '-v', 'error', '-ss', str(second), '-i', self.path(take), '-frames:v', '1',
                              '-f', 'image2pipe', '-c:v', 'png', '-'], stdout=subprocess.PIPE, check=True).stdout
        return Image.open(io.BytesIO(out)).convert('RGB')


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
    take, start = COMPARE[name]
    fps, width, height = 20, 1040, 585
    hold, run = 24, 26  # pictures
    count = 2 * (hold + run)
    speed = 0.8  # of the flight, so that it lasts
    moving = [int(i * speed) for i in range(count // 2)]
    moving += moving[::-1]  # there and back, for a loop without a jump
    need = max(moving) + 1
    with_mod = films.frames(take, start, need, fps, width, height)
    without = films.frames(take + '_stock', start, need, fps, width, height)
    lift = 1.6 if name == 'stars' else 1
    smooth = lambda k: k * k * (3 - 2 * k)
    pictures = []
    for i in range(count):
        if i < hold: line = 0.06
        elif i < hold + run: line = 0.06 + 0.88 * smooth((i - hold + 1) / run)
        elif i < 2 * hold + run: line = 0.94
        else: line = 0.94 - 0.88 * smooth((i - 2 * hold - run + 1) / run)
        x = round(width * line)
        k = min(moving[i], len(with_mod) - 1, len(without) - 1)
        a = without[k].copy()
        a[:, :x] = with_mod[k][:, :x]
        image = lifted(Image.fromarray(a), lift)
        d = ImageDraw.Draw(image)
        d.rectangle((x - 1, 0, x + 1, height), fill=LAMP)
        d.ellipse((x - 17, height / 2 - 17, x + 17, height / 2 + 17), fill=NIGHT, outline=LAMP, width=3)
        for side in (-1, 1):
            tip = x + side * 11
            d.polygon([(tip, height / 2), (tip - side * 6, height / 2 - 5), (tip - side * 6, height / 2 + 5)], fill=LAMP)
        if x > 260: words(image, 34, height - 34, 'WITH THE MOD', 25, LAMP, 'Bold', 2, 0.9, 0)
        if width - x > 210: words(image, width - 34, height - 34, 'WITHOUT', 25, MOON, 'Bold', 2, 0.9, 1)
        pictures.append(image)
    path = os.path.join(ROOT, 'docs', 'media', f'compare-{name}.webp')
    pictures[0].save(path, save_all=True, append_images=pictures[1:], duration=1000 // fps, loop=0, quality=56, method=6,
                     minimize_size=False)
    print(f'media/compare-{name}.webp: {count} pictures, {os.path.getsize(path) // 1024} KB')


def main():
    films = Films(sys.argv[1], sys.argv[2])
    only = sys.argv[3] if len(sys.argv) > 3 else None
    wanted = lambda name, *takes: (only is None or only == name) and all(films.path(t) for t in takes)
    if wanted('hero', 'k_pines'): save(head(films, 2400, 1000, 'k_pines', 6.0, 0.02, 1.0), 'media/hero.jpg', 90)
    if wanted('social', 'k_pines'): save(head(films, 1280, 640, 'k_pines', 6.0, 0.05, 0.6), 'logo/social-preview.png')
    if wanted('nexus', 'k_pines'): save(head(films, 1300, 372, 'k_pines', 6.0, 0.2, 0.42), 'logo/nexus-header.png')
    for name, (take, _) in COMPARE.items():
        if wanted('compare-' + name, take, take + '_stock'): compare(films, name)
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
