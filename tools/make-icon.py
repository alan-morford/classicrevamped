#!/usr/bin/env python3
"""Draw Classic Revamped's launcher icon: a handheld showing a Palm OS 5
style home screen in miniature, with a stylus. Drawn at 8x, then scaled
down, so its edges are smooth.

    python3 tools/make-icon.py assets/icon.png [size]
"""
import sys
from PIL import Image, ImageDraw, ImageFilter

S = 8                      # drawing scale
N = 64                     # design grid: one unit is one pixel of a 64px icon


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


def draw(size_out):
    W = u(N)
    img = Image.new("RGBA", (W, W), (0, 0, 0, 0))

    # the handheld: body, a little left of centre so the stylus fits
    body = box(9, 3, 47, 61)
    shadow = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle(box(10, 4.5, 48.5, 62.5), radius=u(7), fill=(0, 0, 0, 110))
    img.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(u(1.2))))

    metal = vgradient(W, W, (122, 130, 146, 255), (46, 50, 60, 255))
    img.paste(metal, (0, 0), rounded_mask((W, W), body, u(7)))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle(body, radius=u(7), outline=(24, 26, 32, 255), width=u(0.7))
    # a highlight along the top edge
    d.rounded_rectangle(box(10, 4, 46, 60), radius=u(6.3), outline=(190, 196, 210, 120), width=u(0.5))

    # the screen's bezel and glass
    d.rounded_rectangle(box(12.5, 7, 43.5, 41), radius=u(2), fill=(20, 22, 28, 255))
    sx0, sy0, sx1, sy1 = 14, 8.5, 42, 39.5
    d.rectangle(box(sx0, sy0, sx1, sy1), fill=(250, 250, 252, 255))

    # Palm OS 5 home screen: the title tab, its rule, and a grid of apps
    d.rectangle(box(sx0, sy0, sx1, sy0 + 3.2), fill=(250, 250, 252, 255))
    d.rounded_rectangle(box(sx0, sy0, sx0 + 10, sy0 + 3.4), radius=u(1.2), fill=(26, 40, 140, 255))
    d.rectangle(box(sx0, sy0 + 1.5, sx0 + 2, sy0 + 3.4), fill=(26, 40, 140, 255))
    d.line([(u(sx0), u(sy0 + 3.4)), (u(sx1), u(sy0 + 3.4))], fill=(26, 40, 140, 255), width=u(0.6))
    d.rectangle(box(sx0 + 1.5, sy0 + 1.2, sx0 + 7, sy0 + 2.1), fill=(235, 238, 255, 255))   # its clock
    d.polygon([(u(sx1 - 9.5), u(sy0 + 1.2)), (u(sx1 - 7.7), u(sy0 + 1.2)), (u(sx1 - 8.6), u(sy0 + 2.4))],
              fill=(30, 30, 30, 255))                                                  # category menu
    d.rectangle(box(sx1 - 7, sy0 + 1.3, sx1 - 2.5, sy0 + 2.2), fill=(60, 60, 60, 255))

    colours = [(52, 110, 220), (232, 160, 40), (60, 170, 90),
               (210, 60, 60), (130, 80, 200), (40, 170, 190),
               (240, 200, 50), (90, 120, 150), (220, 100, 160)]
    cw, ch = (sx1 - sx0) / 3, (sy1 - sy0 - 4.2) / 3
    for i, c in enumerate(colours):
        cx = sx0 + cw * (i % 3) + cw / 2
        cy = sy0 + 4.4 + ch * (i // 3)
        # an icon on its oval, as Palm OS 5 drew them
        d.ellipse(box(cx - 3.3, cy + 3.3, cx + 3.3, cy + 5.3), fill=(150, 175, 210, 255))
        d.rounded_rectangle(box(cx - 2.4, cy + 0.5, cx + 2.4, cy + 4.6), radius=u(0.8),
                            fill=c + (255,), outline=tuple(int(v * 0.6) for v in c) + (255,), width=u(0.3))
        d.rectangle(box(cx - 2.8, cy + 6.1, cx + 2.8, cy + 6.9), fill=(70, 70, 80, 255))   # its name

    # the buttons: two each side of the 5-way
    for x in (17, 24.5, 35, 42.5):
        cy = 51.5 if x in (17, 42.5) else 52.5
        d.ellipse(box(x - 2.6, cy - 2.6, x + 2.6, cy + 2.6), fill=(30, 33, 40, 255))
        d.ellipse(box(x - 2.0, cy - 2.2, x + 2.0, cy + 1.8), fill=(92, 100, 116, 255))
    d.ellipse(box(25.5, 45.5, 34.5, 54.5), fill=(26, 28, 34, 255))
    d.ellipse(box(26.3, 46.2, 33.7, 53.6), fill=(150, 158, 176, 255))
    d.ellipse(box(28.2, 48.1, 31.8, 51.7), fill=(84, 92, 108, 255))

    # the stylus, tapping an app
    st = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    sd = ImageDraw.Draw(st)
    x0, y0, x1, y1 = 60, 9, 37.5, 33.5        # cap end to tip, on an app
    sd.line([(u(x0 + 0.8), u(y0 + 1.2)), (u(x1 + 0.8), u(y1 + 1.2))], fill=(0, 0, 0, 120), width=u(3.4))
    st = st.filter(ImageFilter.GaussianBlur(u(0.8)))
    sd = ImageDraw.Draw(st)
    sd.line([(u(x0), u(y0)), (u(x1), u(y1))], fill=(40, 44, 52, 255), width=u(3.6))
    sd.line([(u(x0), u(y0)), (u(x1), u(y1))], fill=(200, 205, 216, 255), width=u(2.4))
    sd.line([(u(x0 - 0.5), u(y0)), (u(x1 - 0.5), u(y1))], fill=(245, 247, 250, 255), width=u(0.7))
    # its cap, and the tapered tip
    t = 0.12
    cx, cy = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t
    sd.line([(u(x0), u(y0)), (u(cx), u(cy))], fill=(36, 40, 140, 255), width=u(3.0))
    tx, ty = x1 + (x0 - x1) * 0.08, y1 + (y0 - y1) * 0.08
    sd.polygon([(u(tx - 1.1), u(ty - 0.4)), (u(tx + 1.1), u(ty + 0.5)), (u(x1 - 0.6), u(y1 + 1.5))],
               fill=(60, 64, 74, 255))
    img.alpha_composite(st)

    return img.resize((size_out, size_out), Image.LANCZOS)


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "assets/icon.png"
    size = int(sys.argv[2]) if len(sys.argv) > 2 else 64
    draw(size).save(out)
