#!/usr/bin/env python3
"""Draws the app icon: the pulse line from the launcher mockup
(the design canvas's App Glance board, a 44 px box at 2x), centred in
every icon (D-117).

    python3 tools/make_icons.py

Writes
  resources/images/menu_icon.png   25x25, black line on transparent: the watch
                                   launcher, the App Glance, and the icon the
                                   Pebble phone app shows for a sideloaded app
  design/icons/icon-80.png         app store small icon
  design/icons/icon-144.png        app store large icon (and the phone, later)
  design/icons/icon.svg            the same drawing as a vector

The store icons are full squares: the store and the phone app round the
corners to their own radius (D-117).
"""
import os

from PIL import Image, ImageDraw

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
PATH = [(4, 30), (12, 30), (17, 14), (24, 36), (29, 22), (40, 22)]  # 44x44 box
# The same line drawn for 25x25 pixels: the flat parts sit on pixel rows, so the 2 px
# line stays sharp (the scaled path blurs over three rows).
MENU_PATH = [(2, 17), (7, 17), (10, 7), (14, 20), (17, 12), (23, 12)]
ACCENT = (0x00, 0xAA, 0x55)  # GColorJaegerGreen, the watch's accent
SS = 16  # supersampling


def centred(pts, size, whole=False):
    """The points moved so that their bounding box is centred in a size x size box. The
    line's flat ends sit at the left and right, its round joins at the top and bottom, so
    the stroke adds the same margin on opposite sides and the ink is centred too. With
    whole, the move is in whole pixels, so a line drawn on pixel rows stays on them."""
    xs, ys = [x for x, _ in pts], [y for _, y in pts]
    dx = size / 2 - (min(xs) + max(xs)) / 2
    dy = size / 2 - (min(ys) + max(ys)) / 2
    if whole:
        dx, dy = round(dx), round(dy)
    return [(x + dx, y + dy) for x, y in pts]


def draw(size, pts, width):
    """A black polyline (pixel coordinates) in a size x size RGBA image, antialiased."""
    big = Image.new('RGBA', (size * SS, size * SS), (0, 0, 0, 0))
    ImageDraw.Draw(big).line([(x * SS, y * SS) for x, y in pts], fill=(0, 0, 0, 255),
                             width=round(width * SS), joint='curve')
    return big.resize((size, size), Image.LANCZOS)


def line(size, inset, width):
    """The mockup's pulse line, its 44 box scaled into size - 2 * inset."""
    s = (size - 2 * inset) / 44.0
    return draw(size, [(inset + x * s, inset + y * s) for x, y in centred(PATH, 44)], width)


def pebble_alpha(img):
    """Pebble colour bitmaps have 2-bit alpha: 0, 85, 170 or 255."""
    px = img.load()
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = px[x, y]
            q = min(3, (a + 42) // 85) * 85
            px[x, y] = (0, 0, 0, q) if q else (0, 0, 0, 0)
    return img


def store_icon(size):
    """The black line on a full square of the accent, as the launcher shows the selected app.
    No corners of its own: whoever shows it rounds it (D-117)."""
    img = Image.new('RGBA', (size, size), ACCENT + (255,))
    img.alpha_composite(line(size, round(size * 0.14), size * 0.075))
    return img


def svg():
    pts = ' '.join('%g %g' % p for p in centred(PATH, 44))
    return ('<svg xmlns="http://www.w3.org/2000/svg" width="144" height="144" viewBox="0 0 44 44">\n'
            '  <rect width="44" height="44" fill="#00AA55"/>\n'
            '  <g transform="translate(6.16 6.16) scale(0.72)">\n'
            '    <polyline points="%s" fill="none" stroke="#000000" stroke-width="4.58" '
            'stroke-linejoin="round"/>\n'
            '  </g>\n'
            '</svg>\n' % pts)


def main():
    images = os.path.join(ROOT, 'resources', 'images')
    icons = os.path.join(ROOT, 'design', 'icons')
    os.makedirs(images, exist_ok=True)
    os.makedirs(icons, exist_ok=True)
    # 25x25 is the SDK's maximum; a 2 px line reads at arm's length like the system icons.
    pebble_alpha(draw(25, centred(MENU_PATH, 25, whole=True), 2)).save(
        os.path.join(images, 'menu_icon.png'))
    for size in (80, 144):
        store_icon(size).save(os.path.join(icons, 'icon-%d.png' % size))
    with open(os.path.join(icons, 'icon.svg'), 'w') as f:
        f.write(svg())


if __name__ == '__main__':
    main()
