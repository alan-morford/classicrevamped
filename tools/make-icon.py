#!/usr/bin/env python3
"""Draw Classic Revamped's launcher icon: a handheld whose screen shows
Classic's own icon, with one round button below it. Drawn at 8x, then
scaled down, so its edges are smooth.

    python3 tools/make-icon.py assets/icon.png [size] [screen.png]

screen.png is Classic's icon; by default the classic-engine checkout's.
"""
import os
import sys
from PIL import Image, ImageDraw, ImageFilter

S = 8                      # drawing scale
N = 64                     # design grid: one unit is one pixel of a 64px icon
HERE = os.path.dirname(os.path.abspath(__file__))
SCREEN = os.path.join(HERE, "..", "third_party", "classic-engine", "icon.png")


def u(v):
    return int(round(v * S))


def box(x0, y0, x1, y1):
    return [u(x0), u(y0), u(x1), u(y1)]


def vgradient(w, h, top, bottom):
    g = Image.new("RGBA", (w, h))
    d = ImageDraw.Draw(g)
    for y in range(h):
        t = y / max(1, h - 1)
        d.line([(0, y), (w, y)], fill=tuple(int(a + (b - a) * t) for a, b in zip(top, bottom)))
    return g


def rounded_mask(size, rect, radius):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).rounded_rectangle(rect, radius=radius, fill=255)
    return m


def draw(size_out, screen_png):
    W = u(N)
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))

    # the handheld, centred, and its shadow
    body = box(12, 2.5, 52, 61)
    shadow = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle(box(12.8, 4, 52.8, 62.5), radius=u(7), fill=(0, 0, 0, 110))
    img.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(u(1.2))))

    metal = vgradient(W, W, (122, 130, 146, 255), (46, 50, 60, 255))
    img.paste(metal, (0, 0), rounded_mask((W, W), body, u(7)))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle(body, radius=u(7), outline=(24, 26, 32, 255), width=u(0.7))
    d.rounded_rectangle(box(13, 3.5, 51, 60), radius=u(6.3), outline=(190, 196, 210, 120), width=u(0.5))

    # the screen: its bezel, then Classic's icon filling the glass
    d.rounded_rectangle(box(15, 6, 49, 40), radius=u(2), fill=(20, 22, 28, 255))
    sx0, sy0, sx1, sy1 = 16.5, 7.5, 47.5, 38.5
    glass = Image.new("RGBA", (u(sx1) - u(sx0), u(sy1) - u(sy0)), (28, 28, 32, 255))
    icon = Image.open(screen_png).convert("RGBA").resize(glass.size, Image.LANCZOS)
    glass.alpha_composite(icon)
    img.paste(glass, (u(sx0), u(sy0)))

    # one round button, centred below the screen
    cx, cy = 32, 50.5
    d.ellipse(box(cx - 6, cy - 6, cx + 6, cy + 6), fill=(26, 28, 34, 255))
    button = vgradient(u(10.4), u(10.4), (172, 180, 196, 255), (92, 100, 116, 255))
    mask = Image.new("L", button.size, 0)
    ImageDraw.Draw(mask).ellipse([0, 0, button.size[0] - 1, button.size[1] - 1], fill=255)
    img.paste(button, (u(cx - 5.2), u(cy - 5.2)), mask)
    d.ellipse(box(cx - 1.6, cy - 1.6, cx + 1.6, cy + 1.6), fill=(255, 255, 255, 255))   # its dot

    return img.resize((size_out, size_out), Image.LANCZOS)


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "assets/icon.png"
    size = int(sys.argv[2]) if len(sys.argv) > 2 else 64
    screen = sys.argv[3] if len(sys.argv) > 3 else SCREEN
    draw(size, screen).save(out)
